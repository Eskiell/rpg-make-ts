#include "worldwire.h"
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QLockFile>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>

namespace rpg {
namespace wire {
QByteArray digest(const QByteArray &data) {
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}
bool writeFile(const QString &path, const QByteArray &data) {
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) &&
           file.write(data) == data.size() && file.commit();
}
} // namespace wire

QString worldDirectory(const Project &project) {
    return QDir(wire::storageRoot()).filePath("Worlds/" + project.worldId);
}

QString projectFingerprint(const Project &project) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(project.worldId.toUtf8());
    hash.addData(wire::encode(runtimeData(project)));
    for (const auto &section : project.scripts)
        if (section.enabled)
            hash.addData(wire::encode({{"section", section.name}, {"source", section.source}}));
    auto addImage = [&](const QImage &input) {
        const auto image = input.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        hash.addData(QByteArray::number(image.sizeInBytes()) + ":");
        if (!image.isNull())
            hash.addData(
                QByteArrayView(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()));
    };
    for (const auto &sheet : project.sheets)
        addImage(sheet.image);
    for (const auto &map : project.maps)
        addImage(map.effects.fogTexture);
    return QString::fromLatin1(hash.result().toHex());
}

bool validPlayerName(const QString &name) {
    static const QRegularExpression pattern(R"(^[\p{L}\p{Nd}_-]{1,16}\z)");
    return pattern.match(name).hasMatch();
}

namespace {
QString characterKey(const OnlineOptions &options, const QString &worldId) {
    const auto root =
        options.profileDir.isEmpty() ? QDir(wire::storageRoot()).filePath("Profiles") : options.profileDir;
    if (!QDir().mkpath(root))
        return {};
    auto host = options.host.trimmed().toLower();
    if (host == "localhost" || host == "::1")
        host = "127.0.0.1";
    const auto profile = wire::encode(
        {{"world", worldId}, {"host", host}, {"port", options.port}, {"name", options.name.toCaseFolded()}});
    const auto path = QDir(root).filePath(QString::fromLatin1(wire::digest(profile)) + ".key");
    QLockFile lock(path + ".lock");
    if (!lock.tryLock(1000))
        return {};
    QFile file(path);
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly) || file.size() != 64)
            return {};
        return QString::fromLatin1(file.readAll());
    }
    QByteArray key;
    for (int i = 0; i < 8; ++i)
        key += QByteArray::number(QRandomGenerator::system()->generate(), 16).rightJustified(8, '0');
    return wire::writeFile(path, key) ? QString::fromLatin1(key) : QString{};
}
} // namespace

struct WorldClient::Impl {
    WorldClient &client;
    const Project &project;
    QTcpSocket socket;
    QTimer heartbeat;
    QElapsedTimer lastMessage;
    OnlineOptions options;
    QStringList previousHeld;
    bool accepted = false, done = false, started = false;
    explicit Impl(WorldClient &owner, const Project &p) : client(owner), project(p) {
        socket.setReadBufferSize(wire::MaxFrame + 1);
        QObject::connect(&socket, &QTcpSocket::connected, &client,
                         [this] { socket.setSocketOption(QAbstractSocket::LowDelayOption, 1); });
        QObject::connect(&socket, &QTcpSocket::readyRead, &client, [this] { readMessages(); });
        QObject::connect(&socket, &QTcpSocket::errorOccurred, &client,
                         [this](QAbstractSocket::SocketError error) {
                             if (error != QAbstractSocket::RemoteHostClosedError)
                                 finish(socket.errorString());
                         });
        QObject::connect(&socket, &QTcpSocket::disconnected, &client,
                         [this] { finish("Connection to the world closed."); });
        QObject::connect(&heartbeat, &QTimer::timeout, &client, [this] {
            if (lastMessage.elapsed() > wire::Timeout)
                finish("The world server stopped responding.");
            else if (accepted)
                send({{"type", "ping"}});
        });
    }
    void finish(const QString &reason) {
        if (done)
            return;
        done = true;
        accepted = false;
        heartbeat.stop();
        socket.disconnectFromHost();
        emit client.ended(reason);
    }
    void send(const QJsonObject &object) {
        if (done)
            return;
        const auto data = wire::encode(object);
        if (data.size() > wire::MaxCommand || socket.bytesToWrite() > 65536 ||
            socket.write(data) != data.size())
            finish("Cannot send input to the world.");
    }
    void readMessages() {
        while (!done && socket.canReadLine()) {
            auto data = socket.readLine(wire::MaxFrame + 1);
            auto message = QJsonDocument::fromJson(data).object();
            const auto type = message["type"].toString();
            lastMessage.restart();
            if (type == "hello" && !accepted) {
                if (message["protocol"].toInt() != wire::Protocol ||
                    message["game"].toString() != projectFingerprint(project)) {
                    finish("This server is running a different game or version. Use the same project as the "
                           "host.");
                    return;
                }
                const auto key =
                    options.ticket.isEmpty() ? characterKey(options, project.worldId) : options.ticket;
                if (key.isEmpty()) {
                    finish("Cannot open the local character profile.");
                    return;
                }
                send({{"type", "join"},
                      {"name", options.name},
                      {"graphic", options.graphic},
                      {"key", key},
                      {"game", message["game"]},
                      {"protocol", wire::Protocol}});
            } else if (type == "joined" && !accepted) {
                accepted = true;
                emit client.joined();
            } else if (type == "end") {
                finish(message["reason"].toString().left(512));
            } else if (accepted && type == "frame" && message["draws"].isArray()) {
                Frame frame{message["draws"].toArray()};
                if (frame.draws.size() > 10000) {
                    finish("World frame too large.");
                    return;
                }
                emit client.frameReceived(frame);
            } else if (accepted && type == "status") {
                QStringList names;
                for (auto name : message["players"].toArray())
                    names.append(name.toString().left(32));
                emit client.statusChanged(message["map"].toInt(), message["count"].toInt(), names);
            } else if (accepted && type == "chat") {
                emit client.chatReceived(message["name"].toString().left(32),
                                         message["text"].toString().left(wire::MaxChat));
            } else if (type == "pong" && accepted && message.contains("probe")) {
                send({{"type", "echo"}, {"probe", message["probe"]}});
            } else if (type != "pong") {
                finish("Unexpected world server response.");
            }
        }
        if (!done && socket.bytesAvailable() >= wire::MaxFrame)
            finish("World message exceeds the size limit.");
    }
};

WorldClient::WorldClient(const Project &p, QObject *parent)
    : QObject(parent), impl(std::make_unique<Impl>(*this, p)) {}
WorldClient::~WorldClient() {
    impl->socket.disconnect(this);
    impl->socket.disconnectFromHost();
}
void WorldClient::start(const OnlineOptions &options) {
    auto &c = *impl;
    if (c.started || c.done)
        return;
    c.started = true;
    c.options = options;
    if (!validPlayerName(options.name) || options.graphic < 1 || options.graphic > 3 ||
        options.host.trimmed().isEmpty() || options.port == 0) {
        c.finish("Choose a valid host, port, character name and appearance.");
        return;
    }
    c.lastMessage.start();
    c.heartbeat.start(2000);
    c.socket.connectToHost(options.host.trimmed(), options.port);
}
void WorldClient::sendInput(const QStringList &pressed, const QStringList &held) {
    auto &c = *impl;
    if (!c.accepted || (pressed.isEmpty() && held == c.previousHeld))
        return;
    c.previousHeld = held;
    c.send({{"type", "input"},
            {"pressed", QJsonArray::fromStringList(pressed.mid(0, 24))},
            {"held", QJsonArray::fromStringList(held.mid(0, 16))}});
}
void WorldClient::sendChat(const QString &text) {
    if (impl->accepted && !text.trimmed().isEmpty())
        impl->send({{"type", "chat"}, {"text", text.trimmed().left(wire::MaxChat)}});
}
void WorldClient::leave() {
    if (impl->accepted)
        impl->send({{"type", "leave"}});
    impl->finish({});
}
} // namespace rpg
