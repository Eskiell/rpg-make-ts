#include "online.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QTest>
#include <stdexcept>

using namespace rpg;

namespace {
#define CHECK(...)                                                                                           \
    do {                                                                                                     \
        if (!(__VA_ARGS__))                                                                                  \
            throw std::runtime_error("Online test failed at line " + std::to_string(__LINE__) +              \
                                     " => " #__VA_ARGS__);                                                   \
    } while (false)
#define WAIT_FOR(...) CHECK(QTest::qWaitFor([&] { return (__VA_ARGS__); }, 5000))

struct Peer {
    bool joined = false, ended = false;
    int map = 0, population = 0;
    QString reason;
    QStringList nearby, messages;
    Frame frame;
    WorldClient client;

    Peer(const Project &project, const OnlineOptions &options) : client(project) {
        QObject::connect(&client, &WorldClient::joined, &client, [this] { joined = true; });
        QObject::connect(&client, &WorldClient::ended, &client, [this](const QString &error) {
            ended = true;
            reason = error;
        });
        QObject::connect(&client, &WorldClient::frameReceived, &client,
                         [this](const Frame &f) { frame = f; });
        QObject::connect(&client, &WorldClient::statusChanged, &client,
                         [this](int id, int count, const QStringList &others) {
                             map = id;
                             population = count;
                             nearby = others;
                         });
        QObject::connect(&client, &WorldClient::chatReceived, &client,
                         [this](const QString &who, const QString &text) { messages << who + "|" + text; });
        client.start(options);
    }

    bool shows(const QString &text) const {
        for (const auto &value : frame.draws) {
            const auto row = value.toArray();
            if (row.at(0) == "text" && row.at(5) == text)
                return true;
        }
        return false;
    }

    // Both test maps match the viewport exactly. Require a stationary sprite, not an intermediate step.
    bool standing(int graphic, int x, int y, int facing = -1) const {
        for (const auto &value : frame.draws) {
            const auto row = value.toArray();
            if (row.at(0) == "sprite" && row.at(1) == graphic && row.at(2) == x * Tile &&
                row.at(3) == y * Tile && (facing < 0 || row.at(5) == facing) && row.at(6) == 0)
                return true;
        }
        return false;
    }
};

void expectRejection(const Project &game, const OnlineOptions &options) {
    Peer rejected(game, options);
    WAIT_FOR(rejected.ended);
    CHECK(!rejected.joined && !rejected.reason.isEmpty());
}

Project battleGame() {
    Project game;
    game.start = {3, 3};
    auto &map = game.maps[1];
    const Event slime{
        "Slime", 6, true, true, true, 0, {{CommandType::Battle, "", 0}, {CommandType::Switch, "", 1}}};
    map.events[map.key({3, 4})] = slime;
    map.events[map.key({2, 4})] = slime;
    game.scripts.append(Script{"Battle probe", R"(
class BattleProbe extends Behaviour {
    draw(): void {
        const actor = Main.player.actor();
        const slime = Main.map.events[4 * Main.map.width + 3];
        let state = "";
        if (Main.scene instanceof Scene_Battle) {
            state = ["battle", Main.scene.enemy.hp, actor.hp].join("|");
        } else if (Main.scene instanceof Scene_Item) {
            state = "inventory";
        } else if (Main.scene instanceof Scene_Map && Main.switches.get(1) &&
                   Main.selfSwitches.get("1/" + slime.id + "/A") && !Main.map.eventAt(3, 4)) {
            state = ["cleared", actor.hp, Main.party.gold, Main.message.visible()].join("|");
        }
        Graphics.text(0, 0, 300, 20, state);
    }
}
new BattleProbe();
)"});
    return game;
}

void simultaneousBattleTests() {
    for (bool shared : {true, false}) {
        QTemporaryDir world, profiles;
        CHECK(world.isValid() && profiles.isValid());
        auto game = battleGame();
        auto &map = game.maps[1];
        map.events[map.key({3, 4})].commands[0].enabled = shared;
        QString error;
        WorldServer server(game);
        CHECK(server.listen(QHostAddress::LocalHost, 0, world.path(), error));
        Peer a(game, {"127.0.0.1", server.port(), "Ada", 1, profiles.path()});
        WAIT_FOR(a.standing(1, 3, 3));
        Peer b(game, {"127.0.0.1", server.port(), "Ben", 2, profiles.path()});
        WAIT_FOR(b.standing(2, 4, 3));
        b.client.sendInput({"left"}, {});
        WAIT_FOR(b.standing(2, 3, 3));
        a.client.sendInput({"down"}, {});
        b.client.sendInput({"down"}, {});
        WAIT_FOR(a.shows("battle|32|50") && b.shows("battle|32|50"));

        auto attackTogether = [&] {
            a.client.sendInput({"return"}, {});
            b.client.sendInput({"return"}, {});
        };
        attackTogether();
        if (shared) {
            WAIT_FOR(a.shows("battle|8|45") && b.shows("battle|8|45"));
            // Both attacks could finish the fight. Settle victory once for each player.
            attackTogether();
            WAIT_FOR(a.shows("cleared|45|12|true") && b.shows("cleared|45|12|true"));
        } else {
            // Opting out keeps two private enemies on the same event.
            WAIT_FOR(a.shows("battle|20|45") && b.shows("battle|20|45"));
            attackTogether();
            WAIT_FOR(a.shows("battle|8|40") && b.shows("battle|8|40"));
        }
    }
}

void sharedBattleTests() {
    QTemporaryDir world, profiles;
    CHECK(world.isValid() && profiles.isValid());
    auto game = battleGame();
    QString error;
    WorldServer server(game);
    CHECK(server.listen(QHostAddress::LocalHost, 0, world.path(), error));
    const OnlineOptions ada{"127.0.0.1", server.port(), "Ada", 1, profiles.path()};
    const OnlineOptions ben{"127.0.0.1", server.port(), "Ben", 2, profiles.path()};
    const OnlineOptions cora{"127.0.0.1", server.port(), "Cora", 3, profiles.path()};
    Peer a(game, ada);
    WAIT_FOR(a.standing(1, 3, 3));
    Peer b(game, ben);
    WAIT_FOR(b.standing(2, 4, 3));
    Peer c(game, cora);
    WAIT_FOR(c.standing(3, 2, 3));

    a.client.sendInput({"down"}, {});
    WAIT_FOR(a.shows("battle|32|50"));
    a.client.sendInput({"return"}, {});
    WAIT_FOR(a.shows("battle|20|45") && b.shows("In battle  ·  HP 20"));

    // The same enemy type at a different event starts an independent fight.
    c.client.sendInput({"down"}, {});
    WAIT_FOR(c.shows("battle|32|50"));
    b.client.sendInput({"left"}, {});
    WAIT_FOR(b.standing(2, 3, 3));
    b.client.sendInput({"down"}, {});
    WAIT_FOR(b.shows("battle|20|50") && a.shows("battle|20|45"));
    b.client.sendInput({"return"}, {});
    WAIT_FOR(a.shows("battle|8|45") && b.shows("battle|8|45"));
    CHECK(c.shows("battle|32|50"));

    // Victory must also close the teammate's inventory without another counterattack.
    b.client.sendInput({"i"}, {});
    WAIT_FOR(b.shows("inventory"));
    a.client.sendInput({"return"}, {});
    WAIT_FOR(a.shows("cleared|45|12|true") && b.shows("cleared|45|12|true"));
    a.client.leave();
    b.client.leave();
    WAIT_FOR(server.playerCount() == 1);

    // Disconnect before dismissing the notice. Both players keep exactly one reward,
    // the post-battle switch and the run-once event's self switch.
    Peer returnedA(game, ada), returnedB(game, ben);
    WAIT_FOR(returnedA.shows("cleared|45|12|false") && returnedB.shows("cleared|45|12|false"));
    c.client.sendInput({"return"}, {});
    WAIT_FOR(c.shows("battle|20|45"));
    c.client.leave();
    WAIT_FOR(server.playerCount() == 2);
    Peer returnedC(game, cora);
    WAIT_FOR(returnedC.standing(3, 2, 3));
    returnedC.client.sendInput({"down"}, {});
    WAIT_FOR(returnedC.shows("battle|32|50"));
}
} // namespace

void onlineTests() {
    sharedBattleTests();
    simultaneousBattleTests();
    QTemporaryDir world, profiles, otherProfiles;
    CHECK(world.isValid() && profiles.isValid() && otherProfiles.isValid());
    Project game;
    game.start = {3, 3};
    game.maps[1].set(0, {4, 3}, 4);
    auto legacy = game;
    legacy.scripts.removeIf([](const Script &s) { return s.name == "Online"; });
    game.maps.insert(2, Map("Harbor"));
    game.maps[1].events[game.maps[1].key({3, 5})] = {
        "Gate",
        0,
        false,
        true,
        false,
        0,
        {{CommandType::Script, "Online.set(9, 17); Main.party.gainGold(13);"},
         {CommandType::Transfer, "", 2, {5, 5}}}};
    // Observe the server-side F11 API through normal draw commands.
    game.scripts.append(Script{"World probe", R"(
class WorldProbe extends Behaviour {
    private initial = 0;
    private counted = false;
    start(): void {
        this.initial = Online.get(9);
    }
    update(): void {
        // Both players increment once on the first tick with two players.
        if (Online.count === 2 && !this.counted) {
            this.counted = true;
            Online.set(1, Online.get(1) + 1);
        }
    }
    draw(): void {
        if (!Online.connected) return;
        Graphics.text(0, 0, 200, 20, [Online.name, Online.count, Online.get(9), Main.party.gold].join("|"));
        Graphics.text(0, 20, 200, 20, "nearby:" + Online.players.map(peer => peer.name).join(","));
        Graphics.text(0, 40, 200, 20, "shared:" + this.initial + "|" + Online.get(1));
    }
}
new WorldProbe();
)"});
    QString error;
    OnlineOptions ada, ben;
    {
        WorldServer server(game);
        CHECK(server.listen(QHostAddress::LocalHost, 0, world.path(), error, 2));
        CHECK(server.port() != 0);
        CHECK(QFile::exists(world.filePath("world.json")));
        WorldServer other(game);
        CHECK(!other.listen(QHostAddress::LocalHost, 0, world.path(), error));
        ada = {"127.0.0.1", server.port(), "Ada", 1, profiles.path()};
        ben = {"127.0.0.1", server.port(), "Ben", 2, otherProfiles.path()};
        Peer a(game, ada);
        WAIT_FOR(a.joined && a.map == 1 && a.standing(1, 3, 3));
        auto duplicate = ada;
        duplicate.profileDir = otherProfiles.path();
        expectRejection(game, duplicate);
        auto different = game;
        different.maps[1].set(0, {4, 3}, 1);
        expectRejection(different, ben);
        Peer b(game, ben);
        WAIT_FOR(b.joined && a.population == 2 && b.population == 2 && a.shows("Ben") && b.shows("Ada") &&
                 a.shows("nearby:Ben") && b.shows("nearby:Ada"));
        WAIT_FOR(a.shows("shared:0|2") && b.shows("shared:0|2"));
        CHECK(b.standing(2, 2, 3)); // Water blocks the cell to the right of the occupied start.
        CHECK(a.nearby == QStringList{"Ben"} && b.nearby == QStringList{"Ada"});
        auto extra = ada;
        extra.name = "Cora";
        expectRejection(game, extra);
        CHECK(server.playerCount() == 2);
        a.client.sendChat("Hello, 世界");
        WAIT_FOR(a.messages.contains("Ada|Hello, 世界") && b.messages.contains("Ada|Hello, 世界"));

        // The water changes Ada's facing but prevents the move. Ben sees her next successful step.
        a.client.sendInput({"right"}, {});
        WAIT_FOR(a.standing(1, 3, 3, 2) && b.standing(1, 3, 3, 2));
        a.client.sendInput({"down"}, {});
        WAIT_FOR(a.standing(1, 3, 4) && b.standing(1, 3, 4));
        a.client.sendInput({"down"}, {});
        WAIT_FOR(a.map == 2 && a.standing(1, 5, 5) && a.nearby.isEmpty() && b.nearby.isEmpty() &&
                 !a.shows("Ben") && !b.shows("Ada") && a.shows("nearby:") && b.shows("nearby:") &&
                 a.shows("Ada|2|17|13") && b.shows("Ben|2|17|0"));
        b.client.sendChat("Only on this map");
        WAIT_FOR(b.messages.contains("Ben|Only on this map"));
        // A later frame on Ada's socket is a delivery barrier for the chat routing assertion.
        a.client.sendInput({"left"}, {});
        WAIT_FOR(a.standing(1, 4, 5));
        CHECK(!a.messages.contains("Ben|Only on this map"));
        a.client.leave();
        WAIT_FOR(b.population == 1 && server.playerCount() == 1);
        expectRejection(game, duplicate);
        server.stop();
        WAIT_FOR(b.ended);
    }
    {
        WorldServer restarted(game);
        CHECK(restarted.listen(QHostAddress::LocalHost, ada.port, world.path(), error));
        Peer a(game, ada), b(game, ben);
        WAIT_FOR(a.map == 2 && a.standing(1, 4, 5) && a.shows("Ada|2|17|13") && b.map == 1 &&
                 b.standing(2, 2, 3) && b.shows("Ben|2|17|0"));
        // start() must see the saved value, before either character's first update.
        WAIT_FOR(a.shows("shared:17|4") && b.shows("shared:17|4"));
        restarted.stop();
        WAIT_FOR(a.ended && b.ended);
    }
    WorldServer oldProject(legacy);
    CHECK(oldProject.listen(QHostAddress::LocalHost, 0, world.filePath("legacy"), error));
    auto guest = ada;
    guest.port = oldProject.port();
    Peer player(legacy, guest);
    WAIT_FOR(player.joined && player.map == 1 && player.standing(1, 3, 3));
    player.client.leave();
    WAIT_FOR(oldProject.playerCount() == 0);
}
