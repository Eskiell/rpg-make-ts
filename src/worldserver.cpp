#include "administration.h"
#include "worldwire.h"
#include <QElapsedTimer>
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
    qint64 probe = -1, latency = -1;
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
    Administration admin;
    struct Ticket {
        QString name, keyHash;
        qint64 expires;
    };
    QHash<QByteArray, Ticket> tickets;
    QString directory;
    QHostAddress bind;
    quint16 port = 0;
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
        QObject::connect(&server, &WorldServer::warning, &server,
                         [this](const QString &issue) { admin.log(issue, "warning"); });
        timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&timer, &QTimer::timeout, &server, [this] { tick(); });
    }

    bool saveWorld() {
        if (!dirty)
            return true;
        if (!admin.store.write("world", {{"world", project.worldId}, {"values", values}}))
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
            if (data.isEmpty() ||
                !admin.store.write(peer.path,
                                   {{"name", peer.name}, {"keyHash", peer.keyHash}, {"save", data}})) {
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
            admin.log(peer.name + " disconnected.");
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
            socket->flush();
            socket->disconnectFromHost();
        }
        if (socket->state() == QAbstractSocket::UnconnectedState) {
            socket->deleteLater();
        } else {
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            QTimer::singleShot(3000, socket, &QObject::deleteLater);
        }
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
        if (admin.bans.contains(name, Qt::CaseInsensitive))
            return drop(peer, "This character is banned from the world.");
        for (const auto &other : std::as_const(connections))
            if (other->active && other->name.toCaseFolded() == name.toCaseFolded())
                return drop(peer, "That character is already connected.");
        peer.name = name;
        peer.path = QString::fromLatin1(wire::digest(name.toCaseFolded().toUtf8()));
        const auto digest = wire::digest(key.toLatin1());
        if (project.distribution.online) {
            const auto entry = tickets.take(digest);
            if (entry.name != name || entry.expires <= clock.elapsed())
                return drop(peer, "Please sign in again to join this world.");
            peer.keyHash = entry.keyHash;
        } else {
            peer.keyHash = QString::fromLatin1(digest);
        }
        QJsonObject record;
        if (!admin.store.read(peer.path, record))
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
        admin.log(name + " connected.");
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
            peer.probe = now;
            send(peer, {{"type", "pong"}, {"probe", now}});
        } else if (type == "echo") {
            if (peer.probe >= 0 && request["probe"].toInteger(-1) == peer.probe) {
                peer.latency = now - peer.probe;
                peer.probe = -1;
            }
        } else if (type == "input") {
            peer.held.clear();
            if (!readKeys(request["pressed"], peer.pressed, 24) || !readKeys(request["held"], peer.held, 16))
                return drop(peer, "Invalid input.");
        } else if (type == "chat") {
            auto text = request["text"].toString().simplified();
            if (text.isEmpty() || text.size() > wire::MaxChat || ++peer.chats > 5)
                return;
            if (admin.mutes.contains(peer.name, Qt::CaseInsensitive)) {
                send(peer, {{"type", "chat"}, {"name", ""}, {"text", "Your character is muted."}});
                return;
            }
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
                {"rates", admin.rates},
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
    bool reload(QString &error) {
        QJsonObject record;
        if (!admin.store.read("world", record) ||
            (!record.isEmpty() && (record["world"] != project.worldId || !record["values"].isObject() ||
                                   !validWorldValues(record["values"].toObject()))) ||
            !admin.load(directory)) {
            error = "Invalid world or administration data.";
            return false;
        }
        dirty = record.isEmpty();
        values = record.value("values").toObject();
        worldRevision = ++serial;
        if (!saveWorld()) {
            error = "Cannot write world data.";
            return false;
        }
        return true;
    }
    bool start(QString &error) {
        if (listener.isListening()) {
            error = "The world is already running.";
            return false;
        }
        if (!listener.listen(bind, port)) {
            error = listener.errorString();
            return false;
        }
        port = listener.serverPort();
        clock.start();
        nextSave = SaveInterval;
        timer.start(16);
        admin.log(QString("World started on %1 port %2.").arg(bind.toString()).arg(port));
        return true;
    }
    bool flush(QString &error) {
        for (const auto &peer : std::as_const(connections))
            if (peer->active && !capture(*peer, true, error))
                return false;
        if (!saveWorld()) {
            error = "Cannot save shared world data.";
            return false;
        }
        return true;
    }
    void pause() {
        if (!listener.isListening())
            return;
        timer.stop();
        listener.close();
        tickets.clear();
        const auto members = connections.values();
        for (const auto &peer : members)
            drop(*peer, "The world server stopped.");
        if (!saveWorld())
            emit server.warning("Cannot save shared world data.");
        admin.log("World stopped.");
    }

    QJsonObject status() {
        QJsonArray players, maps, items, battles;
        QSet<const Encounter *> seen;
        qint64 totalLatency = 0;
        int measured = 0;
        for (const auto &peer : std::as_const(connections)) {
            if (!peer->active)
                continue;
            QJsonObject player;
            if (peer->game->administer({{"action", "inspect"}}, player))
                player = {{"editable", false}};
            if (clock.elapsed() < peer->pausedUntil)
                player["editable"] = false;
            player["name"] = peer->name;
            player["map"] = peer->map;
            for (const auto *key : {"x", "y", "graphic"})
                player[key] = peer->pose.value(key);
            player["muted"] = admin.mutes.contains(peer->name, Qt::CaseInsensitive);
            player["latency"] = peer->latency < 0 ? QJsonValue::Null : QJsonValue(peer->latency);
            if (peer->latency >= 0) {
                ++measured;
                totalLatency += peer->latency;
            }
            player["battle"] = "";
            if (const auto *fight = peer->battle.get()) {
                const auto &enemy = project.enemies.at(fight->enemy - 1);
                player["battle"] = enemy.name;
                if (!seen.contains(fight)) {
                    auto details = fight->snapshot();
                    details["enemy"] = enemy.name;
                    details["maxHp"] = enemy.hp;
                    battles.append(details);
                    seen.insert(fight);
                }
            }
            players.append(player);
        }
        for (auto it = project.maps.cbegin(); it != project.maps.cend(); ++it)
            maps.append(QJsonObject{{"id", it.key()},
                                    {"name", it->name},
                                    {"width", it->size.width()},
                                    {"height", it->size.height()}});
        for (int i = 0; i < project.items.size(); ++i)
            items.append(QJsonObject{{"id", i + 1}, {"name", project.items.at(i).name}});
        auto result = admin.metrics();
        const bool running = listener.isListening();
        result["ok"] = true;
        result["running"] = running;
        result["title"] = project.title;
        result["worldId"] = project.worldId;
        result["bind"] = bind.toString();
        result["port"] = port;
        result["capacity"] = limit;
        result["uptime"] = running ? clock.elapsed() / 1000 : 0;
        result["latency"] = measured ? QJsonValue(totalLatency / measured) : QJsonValue::Null;
        result["backend"] = admin.store.backend();
        result["players"] = players;
        result["maps"] = maps;
        result["items"] = items;
        result["battles"] = battles;
        result["bans"] = QJsonArray::fromStringList(admin.bans);
        result["mutes"] = QJsonArray::fromStringList(admin.mutes);
        result["rates"] = admin.rates;
        result["logs"] = admin.logs;
        result["backups"] = admin.store.backups();
        return result;
    }

    QJsonObject command(const QJsonObject &request) {
        const auto action = request["action"].toString();
        const auto name = request["name"].toString().trimmed();
        QString error;
        if (action == "console") {
            auto parsed = consoleCommand(request["command"].toString());
            if (parsed.isEmpty())
                return failure("Unknown command or arguments. Type help to see available commands.");
            const auto verb = parsed.value("action").toString();
            if (verb == "help")
                return success("status, players, save, backup, broadcast <message>, "
                               "kick|ban|unban|mute|unmute <name>, teleport <name> <map> <x> <y>");
            if (verb == "status")
                return success(QString("%1  |  %2/%3 online  |  %4")
                                   .arg(listener.isListening() ? "Running" : "Stopped")
                                   .arg(population)
                                   .arg(limit)
                                   .arg(admin.store.backend()));
            if (verb == "players") {
                QStringList names;
                for (const auto &p : std::as_const(connections))
                    if (p->active)
                        names << p->name;
                return success(names.isEmpty() ? "No players online." : names.join(", "));
            }
            return command(parsed);
        }
        if (action == "start")
            return start(error) ? success("World started.") : failure(error);
        if (action == "stop") {
            if (!listener.isListening())
                return failure("World is already stopped.");
            if (!flush(error))
                return failure(error);
            pause();
            return success("World saved and stopped.");
        }
        if (action == "save" || action == "backup") {
            if (!flush(error))
                return failure(error);
            if (action == "save")
                return success("World and characters saved.");
            QString file;
            if (!admin.store.backup(file))
                return failure(file);
            return success("Backup created: " + file);
        }
        if (action == "restore") {
            if (listener.isListening())
                return failure("Stop the world before restoring a backup.");
            if (!admin.store.restore(name, error) || !reload(error))
                return failure(error);
            return success("Restored " + name + ". The world remains stopped.");
        }
        if (action == "rates") {
            auto settings = admin.rates;
            for (auto key : {"xp", "gold", "drop", "respawn"})
                if (request.contains(key))
                    settings[key] = request[key];
            if (!validRates(settings))
                return failure("Choose multipliers from 0 to 100 and a respawn time of 0 to 86400 seconds.");
            if (!admin.update(admin.bans, admin.mutes, settings))
                return failure("Could not save settings.");
            worldRevision = ++serial;
            return success("Gameplay rates updated.");
        }
        if (action == "broadcast") {
            const auto text = request["text"].toString().simplified();
            if (!listener.isListening() || text.isEmpty() || text.size() > wire::MaxChat)
                return failure("Send a message of 1 to 240 characters while the world is running.");
            const auto members = connections.values();
            for (const auto &p : members)
                if (p->active)
                    send(*p, {{"type", "chat"}, {"name", "Server"}, {"text", text}});
            return success(QString("Broadcast sent to %1 players.").arg(population));
        }
        if (!validPlayerName(name))
            return failure("Choose a valid character name.");
        Connection player;
        for (const auto &p : std::as_const(connections))
            if (p->active && !p->name.compare(name, Qt::CaseInsensitive)) {
                player = p;
                break;
            }
        if (action == "ban" || action == "unban" || action == "mute" || action == "unmute") {
            auto bans = admin.bans, mutes = admin.mutes;
            const bool block = action.endsWith("ban"), adding = !action.startsWith("un");
            auto &list = block ? bans : mutes;
            const auto it = std::find_if(list.begin(), list.end(), [&](const QString &n) {
                return !n.compare(name, Qt::CaseInsensitive);
            });
            if (adding && it == list.end())
                list.append(player ? player->name : name);
            else if (!adding && it != list.end())
                list.erase(it);
            else
                return failure("This restriction is already in the requested state.");
            if (!admin.update(bans, mutes, admin.rates))
                return failure("Cannot save moderation settings.");
            if (player && action == "ban")
                drop(*player, "This character has been banned.");
            return success(
                name + (block ? (adding ? " banned." : " unbanned.") : (adding ? " muted." : " unmuted.")));
        }
        if (!player)
            return failure("Character is not online.");
        if (action == "kick") {
            drop(*player, "Disconnected by an administrator.");
            return success(name + " kicked.");
        }
        if (action != "edit" && action != "teleport")
            return failure("Unknown administration action.");
        if (clock.elapsed() < player->pausedUntil)
            return failure("Please wait until the map transition has finished.");
        auto patch = request;
        patch.remove("name");
        QJsonObject result;
        if (auto issue = player->game->administer(patch, result))
            return failure(issue.message.left(240));
        if (!capture(*player, true, error)) {
            fail(*player, error);
            return failure(error);
        }
        if (action == "teleport") {
            player->pressed.clear();
            player->held.clear();
            player->lastDraws = {};
        }
        return success(name + (action == "edit" ? " updated." : " teleported."));
    }
};

WorldServer::WorldServer(const Project &project, QObject *parent)
    : QObject(parent), impl(std::make_unique<Impl>(*this, project)) {}
WorldServer::~WorldServer() {
    stop();
}
bool WorldServer::listen(const QHostAddress &address, quint16 port, const QString &storageDir, QString &error,
                         int maxPlayers, const QString &database) {
    auto &s = *impl;
    if (s.admin.store.isOpen() || storageDir.isEmpty() || maxPlayers < 1 || maxPlayers > 256) {
        error = "Choose an unused world directory and a limit of 1 to 256 players.";
        return false;
    }
    if (auto issue = checkProjectScripts(s.project)) {
        error = issue.describe(s.project.scripts);
        return false;
    }
    s.directory = storageDir;
    s.bind = address;
    s.port = port;
    s.limit = maxPlayers;
    if (!s.admin.store.open(storageDir, s.project.worldId, database, error))
        return false;
    s.fingerprint = projectFingerprint(s.project);
    if (!s.reload(error) || !s.start(error)) {
        s.admin.store.close();
        return false;
    }
    return true;
}
quint16 WorldServer::port() const {
    return impl->listener.serverPort();
}
int WorldServer::playerCount() const {
    return impl->population;
}
bool WorldServer::storageHealthy() const {
    return impl->admin.store.healthy();
}
void WorldServer::stop() {
    impl->pause();
    impl->admin.store.close();
}
// Only the private account service can supply password verifiers or issue a game ticket.
QJsonObject WorldServer::account(const QJsonObject &request) {
    auto &s = *impl;
    if (!s.project.distribution.online || !s.listener.isListening())
        return failure("Account service unavailable.");
    const auto name = request["name"].toString();
    if (!validPlayerName(name))
        return failure("Invalid character name.");
    const auto path = QString::fromLatin1(wire::digest(name.toCaseFolded().toUtf8()));
    const auto key = "account-" + path;
    const auto action = request["action"].toString();
    QJsonObject account;
    if (!s.admin.store.read(key, account))
        return failure("Cannot read account.");
    if (action == "lookup")
        return {{"ok", true}, {"account", account}};
    if (action == "register") {
        // Reserve legacy character names. Never bind a fresh account to an existing save.
        QJsonObject character;
        if (!account.isEmpty() || !s.admin.store.read(path, character) || !character.isEmpty() ||
            s.admin.bans.contains(name, Qt::CaseInsensitive))
            return failure("That name is unavailable.");
        if (!s.admin.store.write(key, {{"name", name},
                                       {"salt", request["salt"]},
                                       {"verifier", request["verifier"]},
                                       {"algorithm", "scrypt-v1"}}))
            return failure("Cannot save account.");
        s.admin.log(name + " registered.");
        return success("Account created.");
    }
    if (action == "issue" && !account.isEmpty() && account["name"] == name &&
        account["verifier"] == request["verifier"]) {
        const auto now = s.clock.elapsed();
        s.tickets.removeIf([&](auto entry) { return entry->expires <= now || entry->name == name; });
        const auto token = request["ticket"].toString();
        if (token.size() != 64 || s.tickets.size() >= 1024)
            return failure("Please try again later.");
        const auto owner = wire::digest("account:" + account["salt"].toString().toLatin1());
        s.tickets.insert(wire::digest(token.toLatin1()), {name, QString::fromLatin1(owner), now + 30000});
        return success("Signed in.");
    }
    return failure("Sign-in failed.");
}
QJsonObject WorldServer::administer(const QJsonObject &request) {
    auto &s = *impl;
    if (!s.admin.store.isOpen())
        return failure("No world is loaded.");
    if (request["action"] == "status")
        return s.status();
    auto response = s.command(request);
    if (response["ok"].toBool())
        s.admin.log(response["message"].toString(), "admin");
    else
        s.admin.log(response["error"].toString(), "warning");
    return response;
}
} // namespace rpg
