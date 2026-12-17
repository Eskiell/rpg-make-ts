#include "worldwire.h"
#include <QElapsedTimer>
#include <QFile>
#include <QLockFile>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTimer>
#include <algorithm>

namespace rpg {
namespace {
constexpr int SaveInterval = 15000;
// Only active participants own an encounter. A defeated group can finish its event
// while another group begins a new encounter at the same location.
struct Encounter {
    int map, event, command, enemy;
    double hp;
    QStringList fighters;

    QJsonObject snapshot() const {
        return {{"map", map},     {"event", event}, {"command", command},
                {"enemy", enemy}, {"hp", hp},       {"fighters", QJsonArray::fromStringList(fighters)}};
    }
};
struct Peer {
    QTcpSocket *socket;
    quint64 id;
    qint64 lastPacket, window, pausedUntil = 0;
    int commands = 0, chats = 0;
    bool active = false;
    QString name, path, keyHash;
    std::unique_ptr<ScriptSession> game;
    std::shared_ptr<Encounter> battle;
    QStringList pressed, held;
    Frame frame;
    QJsonObject pose;
    QJsonArray lastDraws, lastBase;
    quint64 worldRevision = 0, rosterRevision = 0, drawRevision = 0, statusRevision = 0;
    qint64 nextSave = 0;
    int map = 0;
    Peer(QTcpSocket *s, quint64 i, qint64 now) : socket(s), id(i), lastPacket(now), window(now) {}
};
using Connection = std::shared_ptr<Peer>;

bool loadRecord(const QString &path, QJsonObject &data) {
    QFile file(path);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly) || file.size() > wire::MaxSave + 4096)
        return false;
    data = QJsonDocument::fromJson(file.readAll()).object();
    return !data.isEmpty();
}
bool readKeys(const QJsonValue &value, QStringList &keys, int limit) {
    if (!value.isArray() || value.toArray().size() > limit)
        return false;
    for (const auto &item : value.toArray()) {
        auto key = item.toString();
        if (key.isEmpty() || key.size() > 32 || key.contains(QChar::Null))
            return false;
        if (!keys.contains(key) && keys.size() < limit)
            keys.append(key);
    }
    return true;
}

// Keep sprites in the map's character pass. Name tags go above the canopy, before the HUD.
QJsonArray compose(const Peer &viewer, const QList<Peer *> &room) {
    const auto &draws = viewer.frame.draws;
    if (room.size() < 2 || !viewer.pose["onMap"].toBool())
        return draws;
    int index = 0;
    while (index < draws.size() && draws.at(index).toArray().at(0) != "map")
        ++index;
    if (index == draws.size())
        return draws;
    const auto map = draws.at(index).toArray();
    const int ox = map.at(2).toInt(), oy = map.at(3).toInt();
    QJsonArray sprites, labels;
    QList<QRect> characters;
    for (int i = index + 1; i < draws.size(); ++i) {
        const auto row = draws.at(i).toArray();
        if (row.at(0) != "sprite")
            break;
        characters.append(QRect(row.at(2).toInt(), row.at(3).toInt(), Tile, Tile));
    }
    for (auto *other : room) {
        if (other == &viewer || !other->active)
            continue;
        const auto &pose = other->pose;
        const int x = pose["px"].toInt() - ox, y = pose["py"].toInt() - oy;
        if (x <= -Tile || x >= 640 || y <= -Tile || y >= 480)
            continue;
        sprites.append(QJsonArray{"sprite", pose["graphic"], x, y, Tile, pose["facing"], pose["step"]});
        const int width = qBound(46, 14 + 8 * int(other->name.size()), 150);
        const int left = qBound(0, x + (Tile - width) / 2, 640 - width);
        // Keep a nearby NPC or the local player visible when a name would cover them.
        const QRect above(left, y - 19, width, 18);
        const bool overlaps = std::any_of(characters.cbegin(), characters.cend(),
                                          [&](const QRect &r) { return above.intersects(r); });
        const int top = y < 20 || (overlaps && y + Tile + 18 <= 480) ? y + Tile : above.top();
        labels.append(QJsonArray{"rect", left, top, width, 18, "#102035", 207, 5, ""});
        labels.append(QJsonArray{"text", left + 3, top, width - 6, 18, other->name, 12, "center", "#bff6ff"});
    }
    if (sprites.isEmpty())
        return draws;
    QJsonArray result;
    int i = 0;
    while (i <= index)
        result.append(draws.at(i++));
    for (const auto &sprite : sprites)
        result.append(sprite);
    while (i < draws.size() && draws.at(i).toArray().at(0) == "sprite")
        result.append(draws.at(i++));
    for (const auto &label : labels)
        result.append(label);
    while (i < draws.size())
        result.append(draws.at(i++));
    return result;
}
} // namespace

struct WorldServer::Impl {
    WorldServer &server;
    const Project &project;
    QTcpServer listener;
    QTimer timer;
    QElapsedTimer clock;
    QMap<quint64, Connection> connections;
    std::unique_ptr<QLockFile> lock;
    QDir directory;
    QString fingerprint;
    QJsonObject values;
    // Use monotonically increasing stamps so that map transfers also invalidate local caches.
    struct RoomRevision {
        quint64 roster = 0, draws = 0;
    };
    QHash<int, RoomRevision> revisions;
    quint64 serial = 1, worldRevision = 1, statusRevision = 1, nextId = 1;
    int limit = 0, population = 0;
    qint64 nextSave = 0;
    bool dirty = false;

    Impl(WorldServer &owner, const Project &game) : server(owner), project(game) {
        QObject::connect(&listener, &QTcpServer::newConnection, &server, [this] { acceptClients(); });
        timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&timer, &QTimer::timeout, &server, [this] { tick(); });
    }

    bool saveWorld() {
        if (!dirty)
            return true;
        const auto record = wire::encode({{"world", project.worldId}, {"values", values}});
        if (!wire::writeFile(directory.filePath("world.json"), record))
            return false;
        dirty = false;
        return true;
    }
    void membershipChanged(int map) {
        statusRevision = ++serial;
        revisions[map] = {serial, serial};
    }
    void leaveBattle(Peer &peer) {
        if (!peer.battle)
            return;
        peer.battle->fighters.removeOne(peer.name);
        revisions[peer.battle->map].roster = ++serial;
        peer.battle.reset();
    }
    bool updateBattle(Peer &peer, int mapId, const Map &map, const QJsonObject &state) {
        if (state.isEmpty()) {
            leaveBattle(peer);
            return true;
        }
        const int event = state["event"].toInt(), slot = state["command"].toInt(-1);
        const int enemy = state["enemy"].toInt();
        const double hp = state["hp"].toDouble(-1);
        if (event <= 0 || slot < 0 || enemy <= 0 || enemy > project.enemies.size() || !qIsFinite(hp) ||
            hp < 0 || hp > project.enemies.at(enemy - 1).hp)
            return false;
        const auto origin = map.events.constFind(event - 1);
        if (origin == map.events.cend() || slot >= origin->commands.size())
            return false;
        const auto &command = origin->commands.at(slot);
        if (command.type != CommandType::Battle || !command.enabled || command.value != enemy - 1)
            return false;
        const auto same = [&](const std::shared_ptr<Encounter> &fight) {
            return fight && fight->map == mapId && fight->event == event && fight->command == slot &&
                   fight->enemy == enemy;
        };
        if (!same(peer.battle)) {
            leaveBattle(peer);
            for (const auto &other : std::as_const(connections)) {
                if (same(other->battle) && other->battle->hp > 0) {
                    peer.battle = other->battle;
                    break;
                }
            }
            if (!peer.battle)
                peer.battle = std::make_shared<Encounter>(Encounter{mapId, event, slot, enemy, hp, {}});
            peer.battle->fighters.append(peer.name);
            revisions[mapId].roster = ++serial;
        } else if (hp < peer.battle->hp) {
            // Each VM receives the latest HP before its turn. Only server-side F11
            // scripts can deal damage, and an older snapshot cannot undo a hit.
            peer.battle->hp = hp;
            revisions[mapId].roster = ++serial;
        }
        if (state["defeated"].toBool())
            leaveBattle(peer);
        return true;
    }
    bool capture(Peer &peer, bool save, QString &error) {
        QJsonObject state;
        if (auto issue = peer.game->onlineState(state, save)) {
            error = issue.describe(project.scripts);
            return false;
        }
        auto map = project.maps.constFind(state["map"].toInt());
        if (map == project.maps.cend() ||
            !map->bounds().contains(QPoint(state["x"].toInt(), state["y"].toInt()))) {
            error = "A script returned an invalid player position.";
            return false;
        }
        const auto battle = state.take("battle").toObject();
        if (peer.active && !updateBattle(peer, map.key(), map.value(), battle)) {
            error = "A script returned an invalid battle event or enemy HP.";
            return false;
        }
        if (save) {
            auto data = state.take("save").toObject();
            if (data.isEmpty() || !wire::writeFile(peer.path, wire::encode({{"name", peer.name},
                                                                            {"keyHash", peer.keyHash},
                                                                            {"save", data}}))) {
                error = "Cannot save this character.";
                return false;
            }
        }
        const auto changes = state.take("writes").toObject();
        for (auto it = changes.begin(); it != changes.end(); ++it) {
            if (values.value(it.key()) == it.value())
                continue;
            values.insert(it.key(), it.value());
            dirty = true;
            worldRevision = ++serial;
        }
        if (peer.map != map.key()) {
            if (peer.map)
                membershipChanged(peer.map);
            membershipChanged(map.key());
        } else if (peer.pose != state) {
            auto &room = revisions[peer.map];
            room.draws = ++serial;
            if (peer.pose["x"] != state["x"] || peer.pose["y"] != state["y"] ||
                peer.pose["graphic"] != state["graphic"])
                room.roster = serial;
        }
        peer.map = map.key();
        peer.pose = state;
        return true;
    }
    void drop(Peer &peer, const QString &reason, bool save = true) {
        auto alive = connections.take(peer.id);
        if (!alive)
            return;
        auto *socket = peer.socket;
        socket->disconnect(&server);
        if (peer.active) {
            peer.active = false;
            leaveBattle(peer);
            --population;
            membershipChanged(peer.map);
            worldRevision = ++serial;
            QString error;
            if (save && !capture(peer, true, error))
                emit server.warning(error);
            if (!saveWorld())
                emit server.warning("Cannot save shared world data.");
            emit server.populationChanged(population);
        }
        if (socket->state() == QAbstractSocket::ConnectedState) {
            socket->write(wire::encode({{"type", "end"}, {"reason", reason.left(512)}}));
            socket->disconnectFromHost();
        }
        socket->deleteLater();
    }
    bool send(Peer &peer, const QJsonObject &message) {
        auto bytes = wire::encode(message);
        if (bytes.size() > wire::MaxFrame || peer.socket->bytesToWrite() > 2 * wire::MaxFrame ||
            peer.socket->write(bytes) != bytes.size()) {
            drop(peer, "World data exceeded the connection limit.");
            return false;
        }
        return true;
    }
    void fail(Peer &peer, const QString &message) {
        emit server.warning(message);
        drop(peer, "The server could not run or save your character. Check the host log.", false);
    }

    void join(Peer &peer, const QJsonObject &request) {
        if (request["type"] != "join" || request["protocol"].toInt() != wire::Protocol ||
            request["game"].toString() != fingerprint)
            return drop(peer, "Game or protocol version mismatch.");
        if (population >= limit)
            return drop(peer, "The world is full.");
        const auto name = request["name"].toString();
        const auto key = request["key"].toString();
        const int graphic = request["graphic"].toInt();
        static const QRegularExpression keyPattern(R"(^[0-9a-f]{64}\z)");
        if (!validPlayerName(name) || !keyPattern.match(key).hasMatch() || graphic < 1 || graphic > 3)
            return drop(peer, "Invalid name, avatar or character profile.");
        for (const auto &other : std::as_const(connections))
            if (other->active && other->name.toCaseFolded() == name.toCaseFolded())
                return drop(peer, "That character is already connected.");
        peer.name = name;
        peer.path =
            directory.filePath(QString::fromLatin1(wire::digest(name.toCaseFolded().toUtf8())) + ".json");
        peer.keyHash = QString::fromLatin1(wire::digest(key.toLatin1()));
        QJsonObject record;
        if (!loadRecord(peer.path, record))
            return drop(peer, "The saved character is unreadable.");
        if (!record.isEmpty() && record["keyHash"] != peer.keyHash)
            return drop(peer, "That character belongs to another profile. Choose a different name.");
        if (!record.isEmpty() && record["save"].toObject().isEmpty())
            return drop(peer, "The saved character is incomplete.");
        auto player = project;
        player.hero = name;
        player.graphic = graphic;
        peer.game = std::make_unique<ScriptSession>();
        if (auto issue = peer.game->start(player))
            return fail(peer, issue.describe(project.scripts));
        if (auto issue =
                peer.game->beginOnline(name, record["save"].toObject(), worldFor(peer, project.startMap)))
            return fail(peer, issue.describe(project.scripts));
        QString error;
        if (!capture(peer, true, error))
            return fail(peer, error);
        peer.active = true;
        ++population;
        worldRevision = ++serial;
        // Stagger disk writes for players joining in a group.
        peer.nextSave = clock.elapsed() + SaveInterval / 2 + (peer.id * 997) % (SaveInterval / 2);
        emit server.populationChanged(population);
        send(peer, {{"type", "joined"}});
    }

    void receive(Peer &peer, const QJsonObject &request) {
        const auto now = clock.elapsed();
        peer.lastPacket = now;
        if (now - peer.window >= 1000) {
            peer.window = now;
            peer.commands = peer.chats = 0;
        }
        if (++peer.commands > 150)
            return drop(peer, "Input rate limit exceeded.");
        if (!peer.active)
            return join(peer, request);
        const auto type = request["type"].toString();
        if (type == "leave")
            return drop(peer, {});
        if (type == "ping") {
            send(peer, {{"type", "pong"}});
        } else if (type == "input") {
            peer.held.clear();
            if (!readKeys(request["pressed"], peer.pressed, 24) || !readKeys(request["held"], peer.held, 16))
                return drop(peer, "Invalid input.");
        } else if (type == "chat") {
            auto text = request["text"].toString().simplified();
            if (text.isEmpty() || text.size() > wire::MaxChat || ++peer.chats > 5)
                return;
            const auto members = connections.values();
            for (const auto &other : members)
                if (other->active && other->map == peer.map)
                    send(*other, {{"type", "chat"}, {"name", peer.name}, {"text", text}});
        } else {
            drop(peer, "Unexpected player command.");
        }
    }
    void read(Connection connection) {
        auto &peer = *connection;
        auto *s = peer.socket;
        while (s->canReadLine()) {
            auto bytes = s->readLine(wire::MaxCommand + 1);
            if (!bytes.endsWith('\n'))
                return drop(peer, "Message too large.");
            receive(peer, QJsonDocument::fromJson(bytes).object());
            if (!connections.contains(peer.id))
                return;
        }
        if (s->bytesAvailable() >= wire::MaxCommand)
            drop(peer, "Message too large.");
    }
    void acceptClients() {
        while (listener.hasPendingConnections()) {
            auto *s = listener.nextPendingConnection();
            if (connections.size() >= limit + 16) {
                s->disconnectFromHost();
                s->deleteLater();
                continue;
            }
            s->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            s->setReadBufferSize(4 * wire::MaxCommand);
            auto peer = std::make_shared<Peer>(s, nextId++, clock.elapsed());
            connections.insert(peer->id, peer);
            QObject::connect(s, &QTcpSocket::readyRead, &server, [this, peer] { read(peer); });
            QObject::connect(s, &QTcpSocket::disconnected, &server, [this, peer] { drop(*peer, {}); });
            send(*peer, {{"type", "hello"}, {"game", fingerprint}, {"protocol", wire::Protocol}});
        }
    }

    QJsonObject worldFor(const Peer &peer, int map) const {
        QJsonArray players, battles;
        QSet<const Encounter *> seen;
        // Include a finishing hit only for the players who took part.
        if (peer.battle) {
            battles.append(peer.battle->snapshot());
            seen.insert(peer.battle.get());
        }
        for (const auto &other : std::as_const(connections)) {
            if (&peer == other.get() || !other->active || other->map != map)
                continue;
            if (const auto *fight = other->battle.get(); fight && fight->hp > 0 && !seen.contains(fight)) {
                battles.append(fight->snapshot());
                seen.insert(fight);
            }
            const auto &pose = other->pose;
            players.append(QJsonObject{
                {"name", other->name}, {"x", pose["x"]}, {"y", pose["y"]}, {"graphic", pose["graphic"]}});
        }
        return {{"players", players},
                {"count", population + int(!peer.active)},
                {"values", values},
                {"battles", battles}};
    }
    // Deliver committed writes before each session runs. Ordered turns also make a
    // read-modify-write from two behaviours in the same tick deterministic.
    bool syncWorld(Peer &peer) {
        const auto roster = revisions.value(peer.map).roster;
        if (peer.worldRevision == worldRevision && peer.rosterRevision == roster)
            return true;
        if (auto error = peer.game->setOnlineWorld(worldFor(peer, peer.map))) {
            fail(peer, error.describe(project.scripts));
            return false;
        }
        peer.worldRevision = worldRevision;
        peer.rosterRevision = roster;
        return true;
    }
    void publish(Peer &peer, const QList<Peer *> &room) {
        if (peer.statusRevision != statusRevision) {
            QJsonArray names;
            for (auto *other : room)
                if (&peer != other && other->active)
                    names.append(other->name);
            if (!send(peer,
                      {{"type", "status"}, {"map", peer.map}, {"count", population}, {"players", names}}))
                return;
            peer.statusRevision = statusRevision;
        }
        const auto revision = revisions.value(peer.map).draws;
        if (peer.drawRevision == revision && peer.frame.draws == peer.lastBase)
            return;
        const auto draws = compose(peer, room);
        peer.drawRevision = revision;
        peer.lastBase = peer.frame.draws;
        if (draws != peer.lastDraws && send(peer, {{"type", "frame"}, {"draws", draws}}))
            peer.lastDraws = draws;
    }
    void advance(Peer &peer, qint64 now) {
        const bool save = now >= peer.nextSave;
        if (save)
            peer.nextSave = now + SaveInterval;
        QString error;
        if (now < peer.pausedUntil) {
            peer.pressed.clear();
            if (save && !capture(peer, true, error))
                fail(peer, error);
            return;
        }
        if (!syncWorld(peer))
            return;
        auto issue = peer.game->frame(peer.frame, peer.pressed, peer.held);
        peer.pressed.clear();
        if (issue)
            return fail(peer, issue.describe(project.scripts));
        if (peer.frame.finished)
            return drop(peer, {});
        const int oldMap = peer.map;
        if (!capture(peer, save, error))
            return fail(peer, error);
        if (oldMap != peer.map || peer.lastDraws.isEmpty()) {
            for (const auto &command : std::as_const(peer.frame.draws)) {
                const auto map = command.toArray();
                if (map.at(0) != "map")
                    continue;
                const auto &fx = project.maps.constFind(peer.map)->effects;
                const auto effect = map.size() >= 14 ? map.at(12).toString() : fx.transition;
                if (effect != "instant" && MapEffects::Transitions.contains(effect))
                    peer.pausedUntil = now + qBound(100, map.at(13).toInt(fx.duration), 5000);
                break;
            }
        }
    }
    void tick() {
        const auto now = clock.elapsed();
        const bool save = now >= nextSave;
        const auto members = connections.values();
        QHash<int, QList<Peer *>> rooms;
        for (const auto &peer : members) {
            if (now - peer->lastPacket > (peer->active ? wire::Timeout : 10000)) {
                drop(*peer, "Connection timed out.");
                continue;
            }
            if (!peer->active)
                continue;
            advance(*peer, now);
            if (peer->active)
                rooms[peer->map].append(peer.get());
        }
        for (const auto &peer : members)
            if (peer->active)
                publish(*peer, rooms[peer->map]);
        if (save) {
            nextSave = now + SaveInterval;
            if (!saveWorld())
                emit server.warning("Cannot save shared world data.");
        }
    }
};

WorldServer::WorldServer(const Project &project, QObject *parent)
    : QObject(parent), impl(std::make_unique<Impl>(*this, project)) {}
WorldServer::~WorldServer() {
    stop();
}
bool WorldServer::listen(const QHostAddress &address, quint16 port, const QString &storageDir, QString &error,
                         int maxPlayers) {
    auto &s = *impl;
    if (s.listener.isListening() || storageDir.isEmpty() || maxPlayers < 1 || maxPlayers > 256) {
        error = "Choose a world directory and a limit of 1 to 256 players.";
        return false;
    }
    QDir dir(storageDir);
    auto lock = std::make_unique<QLockFile>(dir.filePath("server.lock"));
    lock->setStaleLockTime(0);
    if (!dir.mkpath(".") || !lock->tryLock()) {
        error = "The world directory is busy or unavailable.";
        return false;
    }
    QJsonObject record;
    if (!loadRecord(dir.filePath("world.json"), record) ||
        (!record.isEmpty() && (record["world"] != s.project.worldId || !record["values"].isObject() ||
                               !validWorldValues(record["values"].toObject())))) {
        error = "This world directory contains invalid data or belongs to another game.";
        return false;
    }
    if (auto issue = checkProjectScripts(s.project)) {
        error = issue.describe(s.project.scripts);
        return false;
    }
    s.directory = dir;
    s.values = record.value("values").toObject();
    s.dirty = record.isEmpty();
    if (!s.saveWorld()) {
        error = "Cannot write world data.";
        return false;
    }
    if (!s.listener.listen(address, port)) {
        error = s.listener.errorString();
        return false;
    }
    s.fingerprint = projectFingerprint(s.project);
    s.lock = std::move(lock);
    s.limit = maxPlayers;
    s.clock.start();
    s.nextSave = SaveInterval;
    s.timer.start(16);
    return true;
}
quint16 WorldServer::port() const {
    return impl->listener.serverPort();
}
int WorldServer::playerCount() const {
    return impl->population;
}
void WorldServer::stop() {
    auto &s = *impl;
    if (!s.lock)
        return;
    s.timer.stop();
    s.listener.close();
    const auto members = s.connections.values();
    for (const auto &peer : members)
        s.drop(*peer, "The world server stopped.");
    if (!s.saveWorld())
        emit warning("Cannot save shared world data.");
    s.lock.reset();
}
} // namespace rpg
