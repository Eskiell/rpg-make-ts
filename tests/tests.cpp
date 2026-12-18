#include "dialogs.h"
#include "editor.h"
#include "online.h"
#include "play.h"
#include "scripts.h"
#include <QtTest/QTest>
#include <QtWidgets>
#include <iostream>
#include <stdexcept>
using namespace rpg;

namespace {
#define CHECK(...)                                                                                           \
    do {                                                                                                     \
        if (!(__VA_ARGS__))                                                                                  \
            throw std::runtime_error("Failed at line " + std::to_string(__LINE__) + " => " #__VA_ARGS__);    \
    } while (false)
void drawing() {
    Map m("Test", {8, 7});
    m.paint(0, Tool::Pencil, {1, 1}, {6, 1}, {1, {2}});
    for (int x = 1; x < 7; ++x)
        CHECK(m.tile(0, {x, 1}) == 2);
    m.paint(1, Tool::Rectangle, {4, 4}, {1, 1}, {2, {7, 8, 9, 10}});
    CHECK(m.tile(1, {2, 1}) == 8);
    CHECK(m.tile(1, {4, 4}) == 10);
    CHECK(m.sample(1, QRect(1, 1, 2, 2)).cells == Plane({7, 8, 9, 10}));
    m.paint(0, Tool::Rectangle, {3, 0}, {3, 6}, {1, {4}});
    m.paint(0, Tool::Fill, {2, 2}, {2, 2}, {1, {5}});
    CHECK(m.tile(0, {1, 0}) == 5 && m.tile(0, {4, 2}) == 1 && m.tile(0, {2, 1}) == 2);
    m.paint(0, Tool::Fill, {2, 2}, {2, 2}, {2, {5, 6}});
    CHECK(m.tile(0, {1, 0}) == 6 && m.tile(0, {2, 0}) == 5);
    m.paint(2, Tool::Ellipse, {1, 1}, {5, 5}, {1, {6}});
    CHECK(m.tile(2, {1, 1}) == 0 && m.tile(2, {3, 3}) == 6);
    m.paint(2, Tool::Eraser, {3, 3}, {3, 3}, {});
    CHECK(m.tile(2, {3, 3}) == 0);
    m.paint(3, Tool::Pencil, {1, 1}, {2, 1}, {1, {4}});
    m.paint(4, Tool::Rectangle, {1, 1}, {2, 1}, {2, {32, 33}});
    m.layerNames[4] = "Canopy";
    m.events[m.key({2, 2})].name = "Chest";
    m.resize({11, 8});
    CHECK(m.events[m.key({2, 2})].name == "Chest" && m.tile(1, {4, 4}) == 10);
    CHECK(m.tile(3, {2, 1}) == 4 && m.tile(4, {2, 1}) == 33 && m.tile(4, {10, 7}) == 0);
    m.resize({2, 2});
    CHECK(m.layerNames[4] == "Canopy");
    CHECK(m.events.isEmpty() && m.tile(3, {1, 1}) == 4 && m.tile(4, {1, 1}) == 32);
}
void storage() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    auto path = dir.filePath("sample.rpgw");
    auto project = Project::sample();
    QString error;
    CHECK(!project.addSheet("Wrong", QImage(240, 32, QImage::Format_RGB32)));
    CHECK(project.addSheet("Imported", villageTiles()));
    project.aboveCharacters.insert(Builtins + 1);
    project.aboveCharacters.remove(32);
    project.passage[32] = Block;
    auto &effects = project.maps[1].effects;
    effects.fogTexture = QImage(32, 32, QImage::Format_ARGB32_Premultiplied);
    effects.fogTexture.fill(QColor(255, 255, 255, 92));
    effects.fogOpacity = 58;
    effects.fogY = -12;
    effects.particles = "rain";
    effects.transition = "iris";
    effects.duration = 800;
    CHECK(!runtimeData(project)["maps"].toArray().at(0).toObject()["effects"].toObject().contains("texture"));
    CHECK(!runtimeData(project)["maps"].toArray().at(0).toObject().contains("layerNames"));
    project.maps[1].layerNames[4] = "Canopy & sky";
    project.maps[1].set(0, {1, 2}, Builtins + 1);
    project.maps[1].set(3, {1, 2}, 4);
    project.maps[1].set(4, {1, 2}, 35);
    project.title = "The Sky — 星";
    CHECK(!project.distribution.online && !QUuid(project.worldId).isNull());
    const auto fingerprint = projectFingerprint(project);
    project.distribution.online = true;
    CHECK(projectFingerprint(project) == fingerprint);
    CHECK(saveProject(project, path, error));
    auto loaded = loadProject(path, error);
    CHECK(loaded && loaded->title == project.title && loaded->scripts == project.scripts);
    CHECK(loaded->distribution.online && loaded->worldId == project.worldId);
    CHECK(projectFingerprint(*loaded) == fingerprint);
    CHECK(loaded->maps == project.maps && loaded->passage == project.passage);
    CHECK(loaded->aboveCharacters == project.aboveCharacters);
    CHECK(loaded->prefabs == project.prefabs && !runtimeData(project).contains("prefabs"));
    CHECK(loaded->sheets.size() == 1 &&
          loaded->sheets[0].image.pixel(45, 16) == villageTiles().pixel(45, 16));
    CHECK(project.references(2) && !project.references(2, {20, 15}));
    CHECK(project.references(2, {5, 5}));
    auto folder = dir.filePath("My Game");
    CHECK(packageGame(project, folder, error));
    CHECK(!packageGame(project, folder, error));
    auto exported = loadProject(folder + "/Game.rpgw", error);
    CHECK(exported && exported->maps == project.maps && exported->scripts == project.scripts);
    CHECK(exported->prefabs.isEmpty());
    CHECK(exported->aboveCharacters == project.aboveCharacters && exported->passage == project.passage);
    CHECK(exported->distribution.online && exported->worldId == project.worldId);
    CHECK(projectFingerprint(*exported) == fingerprint);
    exported->worldId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    CHECK(projectFingerprint(*exported) != fingerprint);
    QFile saved(path);
    CHECK(saved.open(QIODevice::ReadOnly));
    const auto json = QJsonDocument::fromJson(saved.readAll()).object();
    saved.close();
    CHECK(json["format"] == "RPG Make TS 1" && json["language"] == "typescript");
    auto writeProject = [&](const QJsonObject &object) {
        CHECK(saved.open(QIODevice::WriteOnly));
        auto bytes = QJsonDocument(object).toJson();
        CHECK(saved.write(bytes) == bytes.size());
        saved.close();
    };
    auto legacy = json;
    legacy.remove("worldId");
    legacy.remove("distribution");
    legacy.remove("aboveCharacters");
    legacy.remove("prefabs");
    auto legacyMaps = legacy["maps"].toArray();
    auto firstMap = legacyMaps.at(0).toObject();
    firstMap.remove("effects");
    firstMap.remove("layerNames");
    auto runs = firstMap["runs"].toArray();
    CHECK(runs.size() == 5);
    runs.removeLast();
    runs.removeLast();
    firstMap["runs"] = runs;
    legacyMaps[0] = firstMap;
    legacy["maps"] = legacyMaps;
    auto oldScripts = legacy["scripts"].toArray();
    const int mapScript = std::find_if(project.scripts.cbegin(), project.scripts.cend(),
                                       [](const Script &s) { return s.name == "Game_Map"; }) -
                          project.scripts.cbegin();
    auto section = oldScripts.at(mapScript).toObject();
    const QString oldLoop = "for (const layer of [2, 1, 0])";
    section["source"] = section["source"].toString().replace(
        "for (let layer = this.layers.length - 1; layer >= 0; layer--)", oldLoop);
    CHECK(section["source"].toString().contains(oldLoop));
    oldScripts[mapScript] = section;
    legacy["scripts"] = oldScripts;
    auto oldPassage = legacy["passage"].toArray();
    for (int id = 32; id < 56; ++id)
        oldPassage[id] = Block;
    oldPassage[34] = Open;
    legacy["passage"] = oldPassage;
    writeProject(legacy);
    auto upgraded = loadProject(path, error);
    CHECK(upgraded && upgraded->passage[32] == Inherit && upgraded->passage[48] == Block);
    CHECK(!upgraded->distribution.online && !QUuid(upgraded->worldId).isNull());
    const auto copyPath = dir.filePath("copy.rpgw");
    CHECK(QFile::copy(path, copyPath));
    auto copy = loadProject(copyPath, error);
    CHECK(copy && copy->worldId == upgraded->worldId &&
          projectFingerprint(*copy) == projectFingerprint(*upgraded));
    CHECK(upgraded->aboveCharacters.contains(32) && !upgraded->aboveCharacters.contains(48));
    CHECK(upgraded->passage[34] == Open && upgraded->passage[35] == Block);
    CHECK(upgraded->scripts == project.scripts && upgraded->prefabs.isEmpty());
    CHECK(upgraded->maps[1].effects == MapEffects{});
    CHECK(upgraded->maps[1].layerNames[0].isEmpty() && upgraded->maps[1].layerNames[4].isEmpty());
    CHECK(upgraded->maps[1].tile(0, {1, 2}) == Builtins + 1 && upgraded->maps[1].tile(3, {1, 2}) == 0 &&
          upgraded->maps[1].tile(4, {1, 2}) == 0);
    const auto custom = section["source"].toString().replace(oldLoop, "for (const layer of [1, 0])");
    section["source"] = custom;
    oldScripts[mapScript] = section;
    legacy["scripts"] = oldScripts;
    writeProject(legacy);
    auto customized = loadProject(path, error);
    CHECK(customized && customized->scripts.at(mapScript).source == custom);
    CHECK(customized->worldId != upgraded->worldId);
    auto rejectProject = [&](QJsonObject invalid) {
        writeProject(invalid);
        CHECK(!loadProject(path, error));
    };
    for (const auto key : {"worldId", "distribution"}) {
        auto invalid = json;
        invalid[key] = "invalid";
        rejectProject(invalid);
    }
    auto malformed = json;
    auto library = malformed["prefabs"].toArray();
    library.append(library.first());
    malformed["prefabs"] = library;
    rejectProject(malformed);
    auto invalidOrder = json;
    invalidOrder["aboveCharacters"] = QJsonArray{int(project.passage.size())};
    rejectProject(invalidOrder);
    runs.append(runs.at(0));
    firstMap["runs"] = runs;
    legacyMaps[0] = firstMap;
    legacy["maps"] = legacyMaps;
    rejectProject(legacy);
    for (const auto key : {"texture", "fogX", "count", "particles", "transition", "duration"}) {
        auto broken = json;
        auto maps = json["maps"].toArray();
        auto first = maps.at(0).toObject();
        auto settings = first["effects"].toObject();
        settings[key] = "invalid";
        first["effects"] = settings;
        maps[0] = first;
        broken["maps"] = maps;
        rejectProject(broken);
    }
    for (const auto &key : {"format", "language", "scripts"}) {
        auto incomplete = json;
        incomplete.remove(key);
        rejectProject(incomplete);
        auto unsupported = json;
        unsupported[key] = "unsupported";
        rejectProject(unsupported);
    }
#ifdef Q_OS_MACOS
    CHECK(QFileInfo(folder + "/RPGPlayer.app/Contents/MacOS/RPGPlayer").isExecutable());
#endif
    project.maps[2].parent = 2;
    CHECK(saveProject(project, path, error) && !loadProject(path, error));
    project.maps[2].parent = 1;
    project.maps[1].set(0, {1, 2}, 65000);
    CHECK(saveProject(project, path, error) && !loadProject(path, error));
    QFile invalid(path);
    CHECK(invalid.open(QIODevice::WriteOnly));
    invalid.write("{ incomplete");
    invalid.close();
    CHECK(!loadProject(path, error));
}
void requireScript(const ScriptError &error) {
    if (error)
        throw std::runtime_error(QString("TypeScript section %1, line %2: %3")
                                     .arg(error.section)
                                     .arg(error.line)
                                     .arg(error.message)
                                     .toStdString());
}
struct TestGame {
    ScriptSession vm;
    explicit TestGame(const Project &p) { requireScript(vm.start(p)); }
    void execute(const QString &code) { requireScript(vm.run({"Test", code}, -1)); }
    void expect(const QString &condition) {
        execute("if (!(" + condition + ")) throw new Error('Failed assertion " + condition + "');");
    }
    Frame tick(const QString &key = {}) {
        Frame frame;
        requireScript(vm.frame(frame, key.isEmpty() ? QStringList() : QStringList{key}));
        return frame;
    }
    bool shows(const QString &key, const QByteArray &text) {
        return QJsonDocument(tick(key).draws).toJson().contains(text);
    }
};
void upperLayers() {
    Project p;
    auto &map = p.maps[1];
    map.set(3, {0, 0}, 4);
    map.set(4, {0, 0}, 1);
    map.set(3, {1, 0}, 4);
    map.set(4, {1, 0}, TreeTop);
    map.set(4, {2, 0}, TreeBase);
    TestGame game(p);
    game.expect("Main.map.passable(0, 0) && !Main.map.passable(1, 0) && !Main.map.passable(2, 0)");
    const Tiles tiles(p);
    auto render = [&](int focus, LayerMask hidden = {}) {
        QImage image(Tile, Tile, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        tiles.draw(painter, map, {0, 0, 1, 1}, Tile, Tiles::Pass::All, focus, hidden);
        painter.end();
        return image;
    };
    LayerMask hidden;
    hidden.set(4);
    const auto water = render(-1, hidden);
    CHECK(render(3, hidden) == water);
    hidden.set(3);
    const auto ground = render(-1, hidden);
    CHECK(ground != water && render(4) == ground && render(-1) == ground);
    CHECK(render(3) != water && render(3) != ground);
    CHECK(render(2, hidden) != ground);
    hidden.set(0);
    CHECK(render(-1, hidden).pixelColor(8, 8).alpha() == 0);
    hidden.reset(4);
    CHECK(render(-1, hidden) == ground);
}
void checkPrefabsAndCollisions() {
    Project p;
    p.maps.insert(2, Map("Destination", {8, 8}));
    auto &source = p.maps[1];
    const QPoint cell(3, 4);
    auto collision = [&] { return p.collisionAt(source, cell); };
    CHECK(collision() == Collision::Free);
    source.set(4, cell, TreeTop);
    source.set(1, cell, 4);
    CHECK(collision() == Collision::Terrain);
    source.set(3, cell, 28);
    CHECK(collision() == Collision::Free);
    source.set(4, cell, TreeBase);
    CHECK(collision() == Collision::Terrain);
    source.set(4, cell, TreeTop);
    Event door{"Door",
               1,
               true,
               false,
               false,
               0,
               {{CommandType::Transfer, "", 2, {5, 4}}, {CommandType::Script, "Main.party.steps++;", 0, {}}}};
    source.events.insert(source.key(cell), door);
    CHECK(collision() == Collision::SolidEvent);
    source.events[source.key(cell)].condition = 3;
    CHECK(collision() == Collision::ConditionalEvent);
    source.events[source.key(cell)].solid = false;
    CHECK(collision() == Collision::Free);
    source.events[source.key(cell)] = door;
    auto patch = source.extract({2, 2, 3, 4}, ~LayerMask{});
    CHECK(patch.size == QSize(3, 4) && patch.events.value(patch.key({1, 2})) == door);
    source.events.clear();
    p.prefabs.append(patch);
    CHECK(p.references(2) && p.references(2, {4, 4}) && !p.references(2, {6, 5}));
    auto &dest = p.maps[2];
    dest.set(4, {0, 0}, 16);
    dest.set(0, {1, 2}, 2);
    auto include = patch.contentLayers();
    include.reset(0);
    const Map before = dest;
    CHECK(dest.place(patch, {6, 6}, include) == Placement::Outside && dest == before);
    CHECK(dest.place(patch, {0, 0}, {}) == Placement::Protected && dest == before);
    CHECK(dest.place(patch, {0, 0}, include) == Placement::Ready);
    CHECK(dest.tile(4, {0, 0}) == 16 && dest.tile(0, {1, 2}) == 2 && dest.tile(4, {1, 2}) == TreeTop);
    CHECK(dest.events.value(dest.key({1, 2})) == door);
    dest.set(4, {1, 2}, 0);
    CHECK(dest.place(patch, {0, 0}, include) == Placement::EventConflict && dest.tile(4, {1, 2}) == 0);
    dest.events[dest.key({1, 2})].name = "Local door";
    CHECK(p.prefabs.first().events.first() == door);
    QTemporaryDir dir;
    QString error;
    CHECK(saveProject(p, dir.filePath("test.rpgw"), error));
    auto loaded = loadProject(dir.filePath("test.rpgw"), error);
    CHECK(loaded && loaded->prefabs == p.prefabs && loaded->maps == p.maps);
    TestGame game(*loaded);
    game.execute("Main.player.transfer(2, 0, 2);");
    game.expect("!Main.player.passable(1, 2)");
    game.execute("Main.map.eventAt(1, 2)?.start();");
    game.tick();
    game.expect("Main.player.x === 5 && Main.player.y === 4 && Main.party.steps === 1");
}
void trees() {
    auto p = Project::sample();
    for (int id = 32; id < 56; ++id) {
        CHECK(p.passage[id] == (id < 48 ? Inherit : Block));
        CHECK(p.aboveCharacters.contains(id) == (id < 48));
    }
    // Approach the apple tree from the left, walk behind it and try to enter the trunk.
    p.start = {8, 2};
    const auto out = qEnvironmentVariable("RPG_PREVIEWS");
    if (!out.isEmpty()) {
        QString error;
        CHECK(saveProject(p, out + "/tree-test.rpgw", error));
    }
    auto &map = p.maps[1];
    CHECK(map.tile(2, {9, 2}) == 36);
    map.set(0, {27, 14}, 4);
    map.set(1, {27, 14}, 0);
    map.set(1, {27, 15}, 24);
    TestGame game(p);
    game.expect("!Main.map.passable(27, 14) && !Main.map.passable(27, 15)");
    auto walk = [&](QString key) {
        game.tick(key);
        for (int i = 0; i < 8; ++i)
            game.tick();
        return game.tick();
    };
    const auto frame = walk("right");
    game.expect("Main.player.x === 9 && Main.player.y === 2");
    walk("down");
    game.expect("Main.player.y === 3");
    walk("down");
    game.expect("Main.player.y === 3 && Main.party.steps === 2");

    auto render = [](const Project &project, const Frame &commands) {
        QImage image(640, 480, QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        drawFrame(painter, project, Tiles(project), commands);
        painter.end();
        return image;
    };
    const auto picture = render(p, frame);
    if (!out.isEmpty())
        CHECK(picture.save(out + "/behind-tree.png"));
    const auto area = QRect(9 * Tile, 2 * Tile, Tile, Tile);
    p.aboveCharacters.remove(36);
    const auto inFront = render(p, frame);
    CHECK(picture.copy(area) != inFront.copy(area));
    QImage expected = inFront;
    QPainter painter(&expected);
    Tiles(p).drawTile(painter, {9, 2}, 36, Tile);
    painter.end();
    CHECK(picture == expected);

    // A translucent imported tile must be drawn exactly once, between the sprite and the HUD.
    QImage sheet(Columns * Tile, Tile, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(QColor(200, 0, 0, 128));
    CHECK(p.addSheet("Veil", sheet));
    p.aboveCharacters.insert(Builtins);
    p.maps[1].set(4, {9, 2}, Builtins);
    Frame overlay;
    overlay.draws = {QJsonArray{"map", 1, 7, 8}, QJsonArray{"sprite", 1, 281, 56, 32, 0, 0},
                     QJsonArray{"rect", 281, 56, 8, 8, "#00ff00", 255, 0, ""}};
    const auto covered = render(p, overlay);
    p.maps[1].set(4, {9, 2}, 0);
    auto plain = render(p, overlay);
    QPainter cover(&plain);
    cover.fillRect(281, 56, 32, 32, QColor(200, 0, 0, 128));
    cover.fillRect(281, 56, 8, 8, Qt::green);
    cover.end();
    CHECK(covered == plain);
}
void atmosphere() {
    Project project = Project::sample();
    project.start = {6, 8};
    auto &mist = project.maps[1].effects;
    mist.fogOpacity = 52;
    mist.particles = "fireflies";
    mist.count = 75;
    mist.transition = "crossfade";
    mist.duration = 900;
    auto &inn = project.maps[2].effects;
    inn.transition = "iris";
    inn.duration = 800;
    auto &grove = project.maps[3].effects;
    grove.particles = "leaves";
    grove.wind = 45;
    grove.transition = "fade";
    auto copy = project.maps[1];
    copy.resize({20, 18});
    CHECK(copy.effects == mist);
    const auto out = qEnvironmentVariable("RPG_PREVIEWS");
    if (!out.isEmpty()) {
        QString error;
        CHECK(saveProject(project, out + "/weather.rpgw", error));
    }
    TestGame game(project);
    auto first = game.tick();
    auto command = first.draws.at(0).toArray();
    CHECK(command.at(4) == 52 && command.at(8) == "fireflies" && command.at(12) == "crossfade");
    const Tiles tiles(project);
    auto render = [&](const Frame &frame, double t) {
        QImage image(640, 480, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&image);
        drawFrame(p, project, tiles, frame, t);
        p.end();
        return image;
    };
    auto outdoors = render(first, 0);
    CHECK(outdoors != render(first, 1));
    if (!out.isEmpty())
        CHECK(outdoors.save(out + "/fog.png"));
    game.execute("Main.map.setFog(0); Main.map.setParticles('none');");
    const auto clear = game.tick();
    CHECK(render(clear, 0) == render(clear, 1));
    for (const auto &kind : MapEffects::Presets.mid(1)) {
        game.execute("Main.map.setParticles('" + kind + "', 80, -12, 120);");
        auto frame = game.tick();
        CHECK(frame.draws.at(0).toArray().at(8) == kind);
        CHECK(render(frame, 0) != render(frame, 1));
    }
    game.execute("Main.player.transfer(2, 9, 11, 'wipe', 450);");
    auto second = game.tick();
    command = second.draws.at(0).toArray();
    CHECK(command.at(12) == "wipe" && command.at(13) == 450 && command.at(8) == "none");
    CHECK(game.tick().draws.at(0).toArray().at(12) == "iris");
    game.execute("Main.player.transfer(1, 6, 8);");
    command = game.tick().draws.at(0).toArray();
    CHECK(command.at(12) == "crossfade" && command.at(8) == "leaves");
    game.tick("up");
    game.expect("Main.map.mapId === 2");
    CHECK(game.tick().draws.at(0).toArray().at(12) == "iris");
    const auto indoors = render(second, 0);
    for (const auto &mode : MapEffects::Transitions.mid(1)) {
        auto blend = [&](double t) {
            QImage result(outdoors.size(), outdoors.format());
            QPainter p(&result);
            drawTransition(p, outdoors, indoors, mode, t);
            p.end();
            return result;
        };
        CHECK(blend(0) == outdoors);
        CHECK(blend(1) == indoors);
        const auto middle = blend(.5);
        CHECK(middle != outdoors && middle != indoors);
    }
    // Walk into the inn and check the actual player reveals the destination from left to right.
    mist = {};
    inn.transition = "wipe";
    inn.duration = 650;
    bool entered = false;
    QTimer::singleShot(90, [&] {
        auto *w = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!w)
            return;
        const QRect left(0, 80, 64, 300), right(576, 80, 64, 300);
        const auto before = w->grab().toImage();
        QTest::keyClick(w, Qt::Key_Up);
        QTest::qWait(240);
        const auto during = w->grab().toImage();
        QTest::qWait(590);
        const auto after = w->grab().toImage();
        entered = before.copy(left) != after.copy(left) && during.copy(left) == after.copy(left) &&
                  before.copy(right) != after.copy(right) && during.copy(right) == before.copy(right);
        if (!out.isEmpty())
            during.save(out + "/entry-wipe.png");
        w->reject();
    });
    requireScript(playtest(nullptr, project));
    CHECK(entered);
}
void gameplay() {
    TestGame run(Project::sample());
    run.expect("Main.player.x == 12 && Main.player.y == 12");
    run.expect("!Main.map.passable(23, 7) && Main.map.passable(23, 11)");
    run.tick("up");
    for (int i = 0; i < 9; ++i)
        run.tick();
    run.tick("right");
    run.expect("Main.player.x == 13 && Main.player.y == 11 && Main.party.steps == 2");
    CHECK(run.shows("return", "The lanterns"));
    CHECK(run.shows("return", "If you need to rest"));
    run.tick("return");
    run.expect("!Main.message.visible()");
    CHECK(run.shows("return", "Welcome back, Rowan!"));
    run.tick("return");
    run.tick("return");
    run.execute("Main.player.moveTo(6, 8);");
    run.tick("up");
    run.expect("Main.map.mapId == 2 && Main.player.x == 9 && Main.player.y == 11");
    run.tick("down");
    run.expect("Main.map.mapId == 1 && Main.player.x == 6 && Main.player.y == 8");
    run.execute("Main.player.moveTo(9, 11);");
    run.tick("up");
    CHECK(run.shows("return", "Received Elixir"));
    run.expect("Main.party.itemNumber(2) == 1 && !Main.map.eventAt(9, 10)");
    run.tick("return");
    run.execute("Main.player.moveTo(34, 11);");
    run.tick("right");
    run.expect("Main.map.mapId == 3 && Main.player.x == 1 && Main.player.y == 9");
    run.expect("!Main.map.eventAt(17, 9)");
    run.execute("Main.player.moveTo(8, 9);");
    CHECK(run.shows("right", "Forest slime"));
    run.expect("Main.scene instanceof Scene_Battle && Main.scene.enemy.hp == 32");
    run.tick("return");
    run.expect("Main.scene.enemy.hp == 20 && Main.player.actor().hp == 45");
    CHECK(run.shows("i", "Inventory"));
    run.tick("down");
    run.tick("return");
    run.expect("Main.party.itemNumber(2) == 0 && Main.player.actor().hp == 45");
    run.tick("return");
    CHECK(run.shows("return", "Received 12 gold"));
    run.expect("Main.party.gold == 12 && Main.scene instanceof Scene_Map && !Main.switches.get(1)");
    run.tick("return");
    run.expect("Main.map.eventAt(17, 9) && !Main.map.eventAt(9, 9)");
    run.execute("Main.player.moveTo(1, 9);");
    run.tick("left");
    run.expect("Main.map.mapId == 1 && Main.player.x == 34 && Main.player.y == 11");
    run.execute("Main.player.actor().hp = 0;");
    CHECK(run.shows("", "Game Over"));
    CHECK(run.tick("return").finished);
}
void scripting() {
    auto p = Project::sample();
    CHECK(!checkScripts(p.scripts));
    p.scripts.append(Script{"Disabled", "function bad syntax !!!", false});
    p.scripts.append(Script{"Test", R"ts(
interface Profile { name: string; }
Main.party.gainGold(42);
Main.switches.set(3, true);
Main.player.actor().changeHp(-12);
const profile: Profile = Main.player.actor();
console.log("Actor", profile.name);
const mapId: number = Main.map.mapId;
const gold: number = Main.party.gold;
message("Hero " + profile.name + " at " + mapId + " has " + gold + " gold");
Main.party.gainItem(2);
Main.player.transfer(2, 9, 11);
battle(1);
)ts"});
    CHECK(!checkScripts(p.scripts));
    TestGame game(p);
    game.expect("Main.party.gold == 42 && Main.switches.get(3) && "
                "Main.player.actor().hp == 38");
    CHECK(game.shows("", "Hero Rowan at 1 has 42 gold"));
    game.tick("return");
    game.expect("Main.party.itemNumber(2) == 1 && Main.map.mapId == 2 && Main.scene.enemy.id == 1");
    auto invalidType = p.scripts;
    invalidType.append(Script{"Type error", "const damage: number = 'oops';"});
    auto diagnostic = checkScripts(invalidType);
    CHECK(diagnostic && diagnostic.section == invalidType.size() - 1 &&
          diagnostic.message.contains("TS2322"));
    CHECK(!checkEventScript(p.scripts, "const n: number = 5; reward(n);"));
    auto eventError = checkEventScript(p.scripts, "const n = 'bad';\nreward(n);");
    CHECK(eventError && eventError.line == 2 && eventError.origin == "Event script");
    p.scripts = {{"Broken", "let x = 1;\nlet y = );"}};
    auto error = checkScripts(p.scripts);
    CHECK(error && error.section == 0 && error.line == 2 && error.message.startsWith("TS"));
    p.scripts = {{"Helper", "function badMethod() {\n  throw new Error('oops');\n}"},
                 {"Start", "badMethod();"}};
    ScriptSession runtime;
    error = runtime.start(p);
    CHECK(error && error.section == 0 && error.line == 2);
    p.scripts = {{"Loop", "while (true) {}"}};
    CHECK(!checkScripts(p.scripts));
    ScriptSession timed;
    CHECK(timed.start(p).message.contains("time limit"));
    p.scripts.clear();
    TestGame empty(p);
    Frame f;
    CHECK(empty.vm.frame(f).message.contains("Main"));
    p.scripts = {{"Custom", R"ts(class Main {
  static frame(pressed: string[], held: string[]) {
    if (held.includes('esc')) return null;
    if (!pressed.length) throw new Error('custom frame error');
    return [['text', 0, 0, 640, 40, pressed[0], 15, 'center', '#ffffff']];
  }
})ts"}};
    TestGame custom(p);
    CHECK(custom.shows("test-key", "test-key"));
    requireScript(custom.vm.frame(f, {}, {"esc"}));
    CHECK(f.finished);
    error = custom.vm.frame(f);
    CHECK(error && error.section == 0 && error.line == 4);
    custom.execute("Main.frame = () => Array(8193).fill([]);");
    CHECK(custom.vm.frame(f).message.contains("8192"));
    custom.execute("Main.frame = () => [['text', {}]];");
    CHECK(custom.vm.frame(f).message.contains("numbers or strings"));
    p = Project::sample();
    p.maps[1].events[p.maps[1].key({14, 11})].commands[0].text =
        "const n: number = 1;\nthrow new Error('event error');";
    TestGame brokenEvent(p);
    brokenEvent.execute("Main.player.moveTo(13,11);");
    brokenEvent.tick("right");
    error = brokenEvent.vm.frame(f, {"return"});
    CHECK(error && error.origin.startsWith("Event ") && error.line == 2);
}
void behaviours() {
    auto p = Project::sample();
    CHECK(p.scripts.first().name == "Behaviour" && p.scripts.last().name == "Main");
    CHECK(p.scripts[1].name == "Regeneration" && !p.scripts[1].enabled);
    p.scripts.insert(p.scripts.size() - 1, Script{"Probe", R"ts(
class Probe extends Behaviour {
    static log: string[] = [];
    constructor(private id: string) { super(); }
    start() {
        Main.player.actor();
        Probe.log.push("start" + this.id);
    }
    onEnable() { Probe.log.push("enable" + this.id); }
    update() { Probe.log.push("update" + this.id); }
    lateUpdate() { Probe.log.push("late" + this.id); }
    draw() { Probe.log.push("draw" + this.id); }
    onDisable() { Probe.log.push("disable" + this.id); }
    destroy() { Probe.log.push("destroy" + this.id); }
}
const a = new Probe('A');
new Probe('B');
a.disable();
)ts"});
    TestGame game(p);
    game.expect(R"(typeof Regeneration === "undefined" && !a.isEnabled())");
    auto log = [&](QString expected) {
        game.expect("JSON.stringify(Probe.log) === JSON.stringify([" + expected + "])");
        game.execute("Probe.log = [];");
    };
    log("");
    game.tick();
    log(R"("startB","enableB","updateB","lateB","drawB")");
    game.execute("a.enable();");
    game.tick("i");
    log(R"("startA","enableA","updateA","updateB","lateA","lateB","drawA","drawB")");
    game.execute("a.disable(); a.disable(); a.enable();");
    game.tick("esc");
    log(R"("disableA","enableA","updateA","updateB","lateA","lateB","drawA","drawB")");
    game.execute("a.remove(); a.remove(); a.enable();");
    game.expect("!a.isEnabled()");
    game.tick();
    log(R"("disableA","destroyA","updateB","lateB","drawB")");
    CHECK(game.tick("esc").finished);
    log(R"("disableB","destroyB")");

    // A new instance must wait for the next frame. Removed instances skip all remaining hooks.
    game.execute(R"ts(
new class extends Behaviour {
    update() {
        target.remove();
        new Probe('D');
        this.remove();
    }
    lateUpdate() { throw new Error('Removed object updated'); }
    draw() { throw new Error('Removed object drawn'); }
};
const target = new Probe('C');
Main.start();
)ts");
    game.tick();
    log(R"("startC","enableC","disableC","destroyC")");
    game.tick();
    log(R"("startD","enableD","updateD","lateD","drawD")");

    p.scripts[1].enabled = true;
    p.scripts.removeAt(p.scripts.size() - 2);
    TestGame healing(p);
    healing.execute("Main.player.actor().changeHp(-20);");
    for (int i = 0; i < 59; ++i)
        healing.tick();
    healing.expect("Main.player.actor().hp === 30");
    CHECK(healing.shows("", "Regen +5 HP"));
    healing.expect("Main.player.actor().hp === 35");
    healing.execute("Main.player.actor().hp = 0;");
    CHECK(!healing.shows("", "Regen +5 HP"));
    healing.expect("Main.player.actor().dead() && Main.scene instanceof Scene_Gameover");

    p.scripts.append(Script{"Broken hook", R"ts(new class extends Behaviour {
    lateUpdate(): void {
        throw new Error('late error');
    }
};)ts"});
    TestGame broken(p);
    Frame f;
    auto error = broken.vm.frame(f);
    CHECK(error && error.section == p.scripts.size() - 1 && error.line == 3 &&
          error.message.contains("late error"));
}
void definitions() {
    QList<Script> scripts{{"Rules", R"ts(
// 😃 function visit() {}
class Starter {
    visit(): void {}
    build(): Child { return new Child(); }
}
class Child extends Starter {
    visit(): void { super.visit(); }
    test(): void { this.visit(); this.test(); }
}
function visit() {}
throw new Error('Indexing must never execute the draft.');
)ts"},
                          {"Calls", R"ts(/* visit() */ "visit()";
visit();
const unit = new Starter();
unit.visit();
unit.build().visit();
function test(child: Child) { child?.visit(); }
function invoke(unit: Starter | Child) { unit.visit(); }
missing();
// An incomplete draft should still be navigable.
function pending(
)ts"}};
    DefinitionIndex index;
    index.build(scripts);
    auto resolve = [&](int section, QString prefix, QString expected) {
        int ref = scripts[section].source.indexOf(prefix);
        CHECK(ref >= 0);
        const auto link = index.at(section, ref + prefix.size() - 1);
        CHECK(link.targets.size() == 1);
        const auto &target = link.targets.first();
        CHECK(target.section == 0 && target.label == expected);
        CHECK(scripts[0].source.mid(target.start, target.length) ==
              scripts[section].source.mid(link.start, link.length));
    };
    resolve(0, "super.visit", "Starter.visit()");
    resolve(0, "this.visit", "Child.visit()");
    resolve(0, "this.test", "Child.test()");
    resolve(1, "\nvisit", "visit()");
    resolve(1, "new Starter", "Starter");
    resolve(1, "unit.visit", "Starter.visit()");
    resolve(1, ".build().visit", "Child.visit()");
    resolve(1, "child?.visit", "Child.visit()");
    CHECK(index.at(1, scripts[1].source.lastIndexOf("unit.visit") + 6).targets.size() == 2);
    CHECK(index.at(1, scripts[1].source.indexOf("missing")).targets.isEmpty());
    CHECK(index.at(1, scripts[1].source.indexOf("visit")).targets.isEmpty());
    CHECK(index.at(1, scripts[1].source.indexOf("\"visit") + 1).targets.isEmpty());
    CHECK(index.at(0, scripts[0].source.indexOf("visit")).targets.isEmpty());

    auto draft = Project::sample().scripts;
    draft.append(Script{"Completion", "Main.player."});
    index.build(draft);
    const auto choices = index.completions(draft.size() - 1, draft.last().source.size());
    CHECK(choices.contains("transfer") && choices.contains("actor") && choices.contains("moveTo"));
    scripts[0].source.prepend("\n\n");
    index.build(scripts);
    resolve(1, "new Starter", "Starter");
    scripts.removeFirst();
    index.build(scripts);
    CHECK(index.at(0, scripts[0].source.indexOf("Starter")).targets.isEmpty());
}
void capture(QWidget *w, const char *name, QRect region = {}) {
    auto out = qEnvironmentVariable("RPG_PREVIEWS");
    if (!out.isEmpty()) {
        auto pix = w->grab(region.isEmpty() ? w->rect() : region);
        CHECK(pix.save(out + "/" + name + ".png"));
    }
}
bool navigate(QDialog *dialog, QListWidget *sections, QStackedWidget *pages) {
    auto *back = dialog->findChild<QPushButton *>("definitionBack");
    if (!back || back->isEnabled())
        return false;
    auto edit = [&] { return static_cast<QPlainTextEdit *>(pages->currentWidget()); };
    auto open = [&](QString name) {
        auto matches = sections->findItems(name, Qt::MatchExactly);
        if (!matches.isEmpty())
            sections->setCurrentItem(matches.first());
        return !matches.isEmpty();
    };
    auto click = [&](QString prefix) {
        auto *source = edit();
        auto cursor = source->document()->find(prefix);
        if (cursor.isNull())
            return false;
        cursor.setPosition(cursor.selectionEnd() - 1);
        source->setTextCursor(cursor);
        source->centerCursor();
        auto point = source->cursorRect(cursor).center() + QPoint(3, 0);
        auto *view = source->viewport();
        QMouseEvent hover(QEvent::MouseMove, point, view->mapToGlobal(point), Qt::NoButton, Qt::NoButton,
                          Qt::ControlModifier);
        QApplication::sendEvent(view, &hover);
        if (view->cursor().shape() != Qt::PointingHandCursor)
            return false;
        QTest::mouseClick(view, Qt::LeftButton, Qt::ControlModifier, point);
        return true;
    };
    if (!open("Main") || !click("Main.player.update") ||
        sections->currentItem()->text() != "Game_Character" ||
        edit()->textCursor().selectedText() != "update" || !back->isEnabled())
        return false;
    capture(dialog, "definition");
    back->click();
    if (sections->currentItem()->text() != "Main" || back->isEnabled() ||
        !edit()->textCursor().block().text().contains("Main.player.update"))
        return false;
    auto caret = edit()->document()->find("Graphics.update");
    caret.clearSelection();
    edit()->setTextCursor(caret);
    QTest::keyClick(edit(), Qt::Key_B, Qt::ControlModifier);
    if (sections->currentItem()->text() != "Graphics" || edit()->textCursor().selectedText() != "update")
        return false;
    QTest::keyClick(edit(), Qt::Key_BracketLeft, Qt::ControlModifier);
    if (sections->currentItem()->text() != "Main" || back->isEnabled())
        return false;
    if (!click("Main.scene?.update"))
        return false;
    auto *menu = dialog->findChild<QMenu *>("tsDefinitions");
    if (!menu)
        return false;
    capture(menu, "definition-options");
    QAction *battle = nullptr;
    for (auto *action : menu->actions())
        if (action->text().startsWith("Scene_Battle.update"))
            battle = action;
    if (battle)
        battle->trigger();
    menu->close();
    if (!battle || sections->currentItem()->text() != "Scene_Battle")
        return false;
    back->click();
    auto *main = edit();
    const auto original = main->toPlainText();
    main->appendPlainText("Main.player");
    main->moveCursor(QTextCursor::End);
    QTest::keyClicks(main, ".");
    auto *suggestions = main->findChild<QCompleter *>();
    if (!suggestions || !suggestions->popup()->isVisible())
        return false;
    capture(suggestions->popup(), "completions");
    QTest::keyClicks(main, "transf");
    QTest::keyClick(suggestions->popup(), Qt::Key_Return);
    if (!main->toPlainText().endsWith("Main.player.transfer"))
        return false;
    main->setPlainText(original);
    main->appendPlainText("draftOnly();\nfunction draftOnly() {}");
    if (!click("draftOnly") || !edit()->textCursor().block().text().startsWith("function draftOnly"))
        return false;
    back->click();
    main->setPlainText(original);
    return !back->isEnabled();
}
void layerTools() {
    Editor ed;
    ed.resize(1440, 930);
    ed.show();
    ed.activateWindow();
    CHECK(QTest::qWaitForWindowActive(&ed));
    auto *canvas = ed.findChild<QWidget *>("canvas");
    auto *tree = ed.findChild<QTreeWidget *>("mapTree");
    auto *town = tree->topLevelItem(0)->child(0);
    auto action = [&](QString text) {
        for (auto *a : ed.findChildren<QAction *>())
            if (a->text() == text || a->text().startsWith(text + " "))
                return a;
        throw std::runtime_error("Missing action " + text.toStdString());
    };
    auto control = [&](QString tab, QString name) {
        auto *button = ed.findChild<QToolButton *>(tab);
        CHECK(button);
        auto *child = button->findChild<QToolButton *>(name);
        CHECK(child);
        return child;
    };
    auto *groundLock = control("layerTab1", "layerLock");
    auto *objectsLock = control("layerTab3", "layerLock");
    auto *eventLock = control("eventsTab", "layerLock");
    auto *detailEye = control("layerTab2", "layerEye");
    auto *objectsEye = control("layerTab3", "layerEye");
    auto *groundEye = control("layerTab1", "layerEye");
    auto *eventEye = control("eventsTab", "layerEye");
    auto at = [](int x, int y) { return QPoint(x * Tile + 8, y * Tile + 8); };
    auto click = [&](QPoint pos, Qt::KeyboardModifiers keys = {}) {
        QTest::mouseClick(canvas, Qt::LeftButton, keys, pos);
    };
    const auto initial = ed.map();
    QTest::mouseClick(groundLock, Qt::LeftButton);
    CHECK(groundLock->isChecked() && groundEye->isChecked() && !action("Delete")->isEnabled());
    click(at(12, 6));
    CHECK(ed.map() == initial);
    QTest::mouseClick(detailEye, Qt::LeftButton);
    QTest::mouseClick(objectsEye, Qt::LeftButton, Qt::AltModifier);
    CHECK(!groundEye->isChecked() && !detailEye->isChecked() && objectsEye->isChecked() &&
          !eventEye->isChecked());
    CHECK(ed.currentLayer() == 2 && groundLock->isChecked());
    capture(&ed, "isolated");
    QTest::mouseClick(objectsEye, Qt::LeftButton, Qt::AltModifier);
    CHECK(groundEye->isChecked() && !detailEye->isChecked() && eventEye->isChecked() &&
          ed.currentLayer() == 0);
    click(at(9, 2), Qt::AltModifier);
    CHECK(ed.currentLayer() == 2);
    click(at(9, 2), Qt::AltModifier);
    CHECK(ed.currentLayer() == 0);
    click(at(14, 11), Qt::AltModifier);
    CHECK(ed.editingEvents());
    QTest::mouseClick(eventLock, Qt::LeftButton);
    QTest::mousePress(canvas, Qt::LeftButton, {}, at(14, 11));
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, at(13, 11));
    CHECK(ed.map() == initial && !ed.isWindowModified());
    QTest::mouseClick(eventLock, Qt::LeftButton);
    QTest::mouseClick(detailEye, Qt::LeftButton);
    QTest::keyClick(canvas, Qt::Key_F7);
    auto grabCell = [&](int x, int y) {
        return canvas->grab(QRect(x * Tile, y * Tile, Tile, Tile)).toImage();
    };
    const auto roof = grabCell(5, 3), canopy = grabCell(9, 2);
    QTest::keyClick(canvas, Qt::Key_C);
    CHECK(action("Collisions")->isChecked() && grabCell(5, 3) != roof && grabCell(9, 2) == canopy);
    QTest::mouseMove(canvas, at(9, 4));
    capture(&ed, "collisions");
    capture(ed.centralWidget(), "layer-controls",
            ed.findChild<QToolButton *>("layerTab1")
                ->geometry()
                .united(ed.findChild<QToolButton *>("eventsTab")->geometry()));
    QTest::keyClick(canvas, Qt::Key_C);
    CHECK(grabCell(5, 3) == roof && ed.map() == initial && !ed.isWindowModified());
    auto select = [&] {
        QTest::keyClick(canvas, Qt::Key_S);
        QTest::mousePress(canvas, Qt::LeftButton, {}, at(4, 2));
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, at(8, 7));
    };
    select();
    action("Cut")->trigger();
    CHECK(ed.map().tile(0, {4, 2}) == initial.tile(0, {4, 2}) && ed.map().tile(2, {4, 2}) == 0);
    action("Undo")->trigger();
    CHECK(ed.map() == initial && groundLock->isChecked());
    select();
    int count = ed.document().prefabs.size();
    QTimer::singleShot(60, &ed, [&] {
        auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d)
            return;
        auto *name = d->findChild<QLineEdit *>("prefabName");
        auto *ground = d->findChild<QCheckBox *>("prefabLayer0");
        if (!name || !ground) {
            d->reject();
            return;
        }
        name->setText("Village house");
        ground->setChecked(false);
        capture(d, "save-prefab");
        d->accept();
    });
    action("Save Selection as Prefab…")->trigger();
    CHECK(ed.document().prefabs.size() == count + 1);
    CHECK(ed.document().prefabs.last().events.size() == 1 &&
          ed.document().prefabs.last().tile(0, {0, 0}) == 0);
    action("Undo")->trigger();
    CHECK(ed.document().prefabs.size() == count);
    action("Redo")->trigger();
    tree->setCurrentItem(town->child(0));
    CHECK(!groundLock->isChecked() && ed.currentMap() == 2);
    const Map inn = ed.map();
    auto placeFromLibrary = [&] {
        ed.activateWindow();
        CHECK(QTest::qWaitForWindowActive(&ed));
        QTimer::singleShot(60, &ed, [&] {
            auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            auto *items = d->findChild<QListWidget *>("prefabList");
            auto *place = d->findChild<QPushButton *>("placePrefab");
            if (!items || !place) {
                d->reject();
                return;
            }
            items->setCurrentRow(count);
            capture(d, "prefab-library");
            place->click();
        });
        QTest::keyClick(canvas, Qt::Key_B);
        ed.activateWindow();
        CHECK(QTest::qWaitForWindowActive(&ed));
    };
    QTest::mouseClick(objectsLock, Qt::LeftButton);
    placeFromLibrary();
    click(at(1, 1));
    CHECK(ed.map().tile(2, {1, 1}) == 0 && ed.map().events.contains(inn.key({3, 6})));
    action("Undo")->trigger();
    CHECK(ed.map() == inn);
    QTest::mouseClick(objectsLock, Qt::LeftButton);
    placeFromLibrary();
    click(at(18, 13));
    CHECK(ed.map() == inn);
    QTest::mouseMove(canvas, at(1, 1));
    CHECK(ed.statusBar()->currentMessage().isEmpty());
    capture(&ed, "prefab-placement");
    click(at(1, 1));
    CHECK(ed.map().tile(2, {1, 1}) == 56 && ed.map().tile(0, {1, 1}) == inn.tile(0, {1, 1}));
    CHECK(ed.map().events.value(inn.key({3, 6})) == initial.events.value(initial.key({6, 7})));
    click(at(10, 1));
    CHECK(ed.map().events.contains(inn.key({12, 6})));
    QTest::keyClick(canvas, Qt::Key_Escape);
    action("Undo")->trigger();
    CHECK(!ed.map().events.contains(inn.key({12, 6})));
    action("Undo")->trigger();
    CHECK(ed.map() == inn);
    tree->setCurrentItem(town);
    CHECK(groundLock->isChecked());
    bool renamed = false, removed = false;
    QTimer::singleShot(50, &ed, [&] {
        auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d)
            return;
        auto *rename = d->findChild<QPushButton *>("renamePrefab");
        auto *remove = d->findChild<QPushButton *>("deletePrefab");
        if (rename && remove) {
            QTimer::singleShot(40, d, [] {
                if (auto *input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                    input->setTextValue("Cottage");
                    input->accept();
                }
            });
            rename->click();
            renamed = ed.document().prefabs.last().name == "Cottage";
            QTimer::singleShot(40, d, [] {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    box->button(QMessageBox::Yes)->click();
            });
            remove->click();
            removed = ed.document().prefabs.size() == count;
        }
        d->reject();
    });
    action("Prefab Library…")->trigger();
    CHECK(renamed && removed);
    action("Undo")->trigger();
    CHECK(ed.document().prefabs.last().name == "Cottage");
    ed.hide();
}
void gui() {
    Editor ed;
    ed.resize(1440, 930);
    ed.show();
    ed.activateWindow();
    QTest::qWait(120);
    capture(&ed, "editor");
    auto *canvas = ed.findChild<QWidget *>("canvas");
    auto *palette = ed.findChild<QWidget *>("palette");
    auto *tree = ed.findChild<QTreeWidget *>("mapTree");
    CHECK(canvas && palette && tree);
    auto *terrain = ed.findChild<QToolButton *>("layerTab1");
    auto *trees = ed.findChild<QToolButton *>("layerTab3");
    auto *fourth = ed.findChild<QToolButton *>("layerTab4");
    auto *fifth = ed.findChild<QToolButton *>("layerTab5");
    auto *events = ed.findChild<QToolButton *>("eventsTab");
    CHECK(terrain && trees && fourth && fifth && events);
    auto *dim = ed.findChild<QCheckBox *>("dimOthers");
    auto *hide = ed.findChild<QCheckBox *>("hideAbove");
    CHECK(dim && hide && dim->isChecked() && !hide->isChecked());
    QTest::keyClick(canvas, Qt::Key_H);
    CHECK(dim->isChecked() && hide->isChecked());
    QTest::keyClick(canvas, Qt::Key_D);
    CHECK(!dim->isChecked() && hide->isChecked());
    dim->click();
    hide->click();
    CHECK(dim->isChecked() && !hide->isChecked());
    CHECK(terrain->isChecked() && terrain->accessibleName().contains("Terrain"));
    CHECK(fifth->accessibleName() == "Layer 5" && fifth->accessibleDescription() == "0 tiles");
    QTest::mouseClick(trees, Qt::LeftButton);
    CHECK(ed.currentLayer() == 2 && trees->isChecked() && !terrain->isChecked());
    CHECK(trees->toolTip().contains("Double-click to rename"));
    QTest::mouseMove(canvas, {9 * Tile + 8, 2 * Tile + 8});
    CHECK(trees->accessibleDescription().endsWith(" tiles · Tile 36"));
    CHECK(terrain->accessibleDescription() == "936 tiles · Tile 1" &&
          fifth->accessibleDescription() == "0 tiles");
    capture(&ed, "layer-focus");
    auto trigger = [&](QString text) {
        for (auto *a : ed.findChildren<QAction *>()) {
            if (a->text() == text || a->text().startsWith(text + " ")) {
                a->trigger();
                return;
            }
        }
        throw std::runtime_error("Missing action " + text.toStdString());
    };
    auto *details = ed.findChild<QToolButton *>("layerTab2");
    CHECK(details);
    auto *detailEye = details->findChild<QToolButton *>("layerEye");
    auto *treeEye = trees->findChild<QToolButton *>("layerEye");
    auto *eventEye = events->findChild<QToolButton *>("layerEye");
    for (auto *tab : {terrain, details, trees, fourth, fifth, events}) {
        auto *eye = tab->findChild<QToolButton *>("layerEye");
        CHECK(eye && eye->isChecked() && eye->isEnabled());
    }
    const Map before = ed.map();
    auto cellImage = [canvas](int x, int y) {
        return canvas->grab(QRect(x * Tile, y * Tile, Tile, Tile)).toImage();
    };
    const auto fence = cellImage(3, 8);
    QTest::mouseClick(detailEye, Qt::LeftButton);
    CHECK(!detailEye->isChecked() && detailEye->toolTip().contains("Show") && trees->isChecked());
    CHECK(cellImage(3, 8) != fence);
    const auto mira = cellImage(14, 11);
    QTest::mouseClick(eventEye, Qt::LeftButton);
    CHECK(!eventEye->isChecked() && cellImage(14, 11) != mira);
    QTest::mouseClick(eventEye, Qt::LeftButton);
    CHECK(cellImage(14, 11) == mira && !detailEye->isChecked());
    QTest::mouseMove(canvas, {14 * Tile + 8, 11 * Tile + 8});
    CHECK(events->accessibleDescription() == "Mira");
    capture(&ed, "layer-eyes");
    auto captureStrip = [&](const char *name) {
        capture(ed.centralWidget(), name, terrain->geometry().united(events->geometry()));
    };
    captureStrip("layer-strip");
    ed.resize(ed.minimumSize());
    CHECK(terrain->width() > 2 * detailEye->width());
    captureStrip("layer-strip-compact");
    ed.resize(1440, 930);
    QTest::mouseClick(treeEye, Qt::LeftButton);
    CHECK(trees->isChecked() && !treeEye->isChecked());
    QTest::mouseClick(canvas, Qt::LeftButton, {}, {9 * Tile + 8, 2 * Tile + 8});
    CHECK(ed.map() == before && !ed.isWindowModified());
    QTest::keyClick(canvas, Qt::Key_H);
    CHECK(!eventEye->isEnabled() && !eventEye->isChecked());
    QTest::keyClick(canvas, Qt::Key_H);
    CHECK(eventEye->isChecked() && !detailEye->isChecked() && !treeEye->isChecked());
    auto *town = tree->topLevelItem(0)->child(0);
    tree->setCurrentItem(town->child(0));
    CHECK(treeEye->isChecked() && detailEye->isChecked());
    tree->setCurrentItem(town);
    CHECK(!treeEye->isChecked() && !detailEye->isChecked());
    trigger("Show All Layers");
    CHECK(treeEye->isChecked() && detailEye->isChecked() && !ed.isWindowModified());
    CHECK(cellImage(3, 8) == fence);
    QTest::keyClick(canvas, Qt::Key_F6);
    CHECK(ed.currentLayer() == 1);
    QTest::mouseClick(palette, Qt::LeftButton, {}, QPoint(3 * 32 + 8, 32 + 8));
    QTest::mouseClick(canvas, Qt::LeftButton, {}, QPoint(12 * 32 + 8, 6 * 32 + 8));
    CHECK(ed.map().tile(1, {12, 6}) == 11);
    trigger("Undo");
    CHECK(ed.map().tile(1, {12, 6}) == 0);
    trigger("Redo");
    CHECK(ed.map().tile(1, {12, 6}) == 11);
    QTest::mouseDClick(palette, Qt::LeftButton, {}, QPoint(10, 7 * 32 + 10));
    QTest::mouseClick(canvas, Qt::LeftButton, {}, QPoint(11 * 32 + 8, 4 * 32 + 8));
    CHECK(ed.map().tile(1, {11, 4}) == 56 && ed.map().tile(1, {15, 8}) == 92);
    trigger("Undo");
    QTest::keyClick(canvas, Qt::Key_F5, Qt::ShiftModifier);
    CHECK(ed.currentLayer() == 3 && !ed.editingEvents() && fourth->isChecked());
    auto enterName = [&](QString name) {
        QTimer::singleShot(50, &ed, [name] {
            if (auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                dialog->setTextValue(name);
                dialog->accept();
            }
        });
    };
    enterName("  Canopy  ");
    QTest::keyClick(canvas, Qt::Key_F2);
    CHECK(ed.map().layerNames[3] == "Canopy" && fourth->accessibleName() == "4 · Canopy");
    enterName("");
    QTest::mouseDClick(fourth, Qt::LeftButton);
    CHECK(fourth->accessibleName() == "Layer 4");
    ed.activateWindow();
    CHECK(QTest::qWaitForWindowActive(&ed));
    trigger("Undo");
    CHECK(fourth->accessibleName() == "4 · Canopy");
    QTest::mouseClick(palette, Qt::LeftButton, {}, QPoint(4 * Tile + 8, 8));
    QTest::mouseClick(canvas, Qt::LeftButton, {}, QPoint(12 * Tile + 8, 6 * Tile + 8));
    QTest::keyClick(canvas, Qt::Key_F6, Qt::ShiftModifier);
    CHECK(ed.currentLayer() == 4 && !ed.editingEvents());
    QTest::mouseClick(palette, Qt::LeftButton, {}, QPoint(8, 4 * Tile + 8));
    QTest::mouseClick(canvas, Qt::LeftButton, {}, QPoint(12 * Tile + 8, 6 * Tile + 8));
    CHECK(ed.map().tile(3, {12, 6}) == 4 && ed.map().tile(4, {12, 6}) == TreeTop);
    CHECK(fifth->isChecked() && fourth->accessibleDescription() == "1 tile · Tile 4" &&
          fifth->accessibleDescription() == "1 tile · Tile 32");
    capture(&ed, "five-layers");
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(canvas, &leave);
    CHECK(fifth->accessibleDescription() == "1 tile");
    trigger("Select");
    auto *fourthEye = fourth->findChild<QToolButton *>("layerEye");
    QTest::mouseClick(fourthEye, Qt::LeftButton);
    QTest::mouseClick(canvas, Qt::LeftButton, {}, {12 * Tile + 8, 6 * Tile + 8});
    trigger("Cut");
    CHECK(ed.map().tile(3, {12, 6}) == 4 && ed.map().tile(4, {12, 6}) == 0);
    trigger("Undo");
    QTest::mouseClick(fourthEye, Qt::LeftButton);
    trigger("Paste");
    QTest::mouseClick(canvas, Qt::LeftButton, {}, {12 * Tile + 8, 9 * Tile + 8});
    CHECK(ed.map().tile(3, {12, 9}) == 0 && ed.map().tile(4, {12, 9}) == TreeTop);
    trigger("Undo");
    QTest::mousePress(canvas, Qt::LeftButton, {}, QPoint(12 * 32 + 8, 6 * 32 + 8));
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, QPoint(13 * 32 + 8, 7 * 32 + 8));
    trigger("Cut");
    CHECK(ed.map().tile(3, {12, 6}) == 0 && ed.map().tile(4, {12, 6}) == 0);
    trigger("Undo");
    QTest::mouseClick(fourthEye, Qt::LeftButton);
    trigger("Paste");
    QTest::mouseClick(canvas, Qt::LeftButton, {}, {12 * Tile + 8, 9 * Tile + 8});
    CHECK(ed.map().tile(3, {12, 9}) == 0 && ed.map().tile(4, {12, 9}) == TreeTop);
    trigger("Undo");
    QTest::mouseClick(fourthEye, Qt::LeftButton);
    trigger("Paste");
    QTest::mouseClick(canvas, Qt::LeftButton, {}, QPoint(12 * 32 + 8, 9 * 32 + 8));
    CHECK(ed.map().tile(1, {12, 9}) == 11 && ed.map().tile(0, {12, 9}) == 3);
    CHECK(ed.map().tile(3, {12, 9}) == 4 && ed.map().tile(4, {12, 9}) == TreeTop);
    trigger("1/2");
    CHECK(canvas->width() == ed.map().size.width() * 16);
    trigger("1/1");
    tree->setCurrentItem(town->child(0));
    CHECK(ed.currentMap() == 2 && fourth->accessibleName() == "Layer 4");
    tree->setCurrentItem(town);
    CHECK(fourth->accessibleName() == "4 · Canopy");
    QTest::keyClick(canvas, Qt::Key_F8);
    CHECK(ed.editingEvents() && events->isChecked() && !fifth->isChecked());
    CHECK(!dim->isEnabled() && !hide->isEnabled());
    capture(&ed, "events");
    bool dialogSeen = false;
    auto dialog = [&](QString expected, const char *file, bool accept = false) {
        dialogSeen = false;
        QTimer::singleShot(60, &ed, [&, expected, file, accept] {
            auto *w = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!w)
                return;
            dialogSeen = w->windowTitle().contains(expected);
            capture(w, file);
            if (accept)
                w->accept();
            else
                w->reject();
        });
    };
    dialog("Event Editor", "event");
    QTest::mouseDClick(canvas, Qt::LeftButton, {}, QPoint(14 * 32 + 8, 11 * 32 + 8));
    CHECK(dialogSeen);
    dialog("Database", "database");
    trigger("Database…");
    CHECK(dialogSeen);
    bool tilesOk = false;
    QTimer::singleShot(60, &ed, [&] {
        auto *w = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!w)
            return;
        auto *grid = w->findChild<QWidget *>("tileRulesGrid");
        auto *passage = w->findChild<QComboBox *>("tilePassage");
        auto *order = w->findChild<QComboBox *>("tileOrder");
        auto *behind = w->findChild<QPushButton *>("walkBehind");
        auto *base = w->findChild<QPushButton *>("solidBase");
        if (!grid || !grid->isVisible() || !passage || !order || !behind || !base) {
            w->reject();
            return;
        }
        tilesOk = passage->currentIndex() == Block && order->currentIndex() == 0;
        QTest::mousePress(grid, Qt::LeftButton, {}, Tiles::source(32).center());
        QTest::mouseMove(grid, Tiles::source(41).center());
        QTest::mouseRelease(grid, Qt::LeftButton, {}, Tiles::source(41).center());
        base->click();
        tilesOk &= passage->currentIndex() == Block && order->currentIndex() == 0;
        behind->click();
        tilesOk &= passage->currentIndex() == Inherit && order->currentIndex() == 1;
        capture(w, "tile-settings");
        base->click();
        order->setCurrentIndex(1);
        w->accept();
    });
    const auto trunk = Tiles::source(48).center();
    QContextMenuEvent rules(QContextMenuEvent::Mouse, trunk, palette->mapToGlobal(trunk));
    QApplication::sendEvent(palette, &rules);
    CHECK(tilesOk);
    for (int id : {32, 33, 40, 41})
        CHECK(ed.document().passage[id] == Block && ed.document().aboveCharacters.contains(id));
    CHECK(ed.document().passage[34] == Inherit && !ed.document().aboveCharacters.contains(48));
    trigger("Undo");
    CHECK(ed.document().passage[32] == Inherit && ed.document().aboveCharacters.contains(32));
    dialog("Material Manager", "materials");
    trigger("Material Manager…");
    CHECK(dialogSeen);
    ed.activateWindow();
    canvas->setFocus();
    QTest::qWait(75);
    bool scriptsOk = false, errorsOk = false, eventScriptOk = false, previewOk = false, navigationOk = false;
    QTimer::singleShot(50, &ed, [&] {
        auto *w = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!w)
            return;
        auto *sections = w->findChild<QListWidget *>("scriptSections");
        auto *check = w->findChild<QPushButton *>("checkTs");
        auto *status = w->findChild<QLabel *>("tsStatus");
        if (sections && check && status) {
            check->click();
            scriptsOk =
                status->text().contains("TypeScript OK") && sections->count() == ed.document().scripts.size();
            auto *pages = w->findChild<QStackedWidget *>();
            auto *name = w->findChild<QLineEdit *>("scriptName");
            auto *add = w->findChild<QPushButton *>("newBehaviour");
            const auto actors = sections->findItems("Game_Actor", Qt::MatchExactly);
            const auto examples = sections->findItems("Regeneration", Qt::MatchExactly);
            if (actors.size() != 1 || !pages || !name || !add || examples.size() != 1) {
                scriptsOk = false;
                w->reject();
                return;
            }
            navigationOk = navigate(w, sections, pages);
            sections->setCurrentItem(examples.first());
            examples.first()->setCheckState(Qt::Checked);
            capture(w, "regeneration");
            sections->setCurrentItem(actors.first());
            auto *actor = static_cast<QPlainTextEdit *>(pages->currentWidget());
            actor->setPlainText(actor->toPlainText().replace("super.attackDamage(target) * 1",
                                                             "super.attackDamage(target) * 2"));
            check->click();
            capture(w, "scripts");
            add->click();
            if (sections->currentItem()->text() != "MyBehaviour" ||
                sections->currentRow() != sections->count() - 2) {
                scriptsOk = false;
                w->reject();
                return;
            }
            capture(w, "behaviour");
            auto *probe = static_cast<QPlainTextEdit *>(pages->currentWidget());
            name->selectAll();
            QTest::keyClicks(name, "FrameProbe");
            probe->setPlainText(
                probe->toPlainText()
                    .replace("start(): void {", "start(): void {\n        Main.variables.set(19, 42);")
                    .replace("update(): void {", "update(): void {\n        Main.variables.add(20);"));
            check->click();
            scriptsOk = scriptsOk && status->text().contains("TypeScript OK");
            sections->setCurrentRow(sections->count() - 1);
            auto *main = static_cast<QPlainTextEdit *>(pages->currentWidget());
            auto text = main->toPlainText();
            main->setPlainText("let x = 1;\nx = );");
            sections->setCurrentRow(0);
            check->click();
            errorsOk =
                sections->currentRow() == sections->count() - 1 && main->textCursor().blockNumber() == 1;
            main->setPlainText(
                text.replace("// battle(1);", "Main.party.gainGold(17);\nbattle(1);").trimmed());
            w->activateWindow();
            main->setFocus();
            if (!QTest::qWaitFor([w] { return w->isActiveWindow(); }, 1000)) {
                w->reject();
                return;
            }
            QTimer::singleShot(0, w, [&] {
                auto *game = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!game || game->objectName() != "playtest")
                    return;
                QTimer::singleShot(80, game, [&, game] {
                    const auto before = game->grab().toImage();
                    QTest::keyClick(game, Qt::Key_Return);
                    QTimer::singleShot(80, game, [&, game, before] {
                        previewOk = game->grab().toImage() != before;
                        capture(game, "battle");
                        QTest::keyClick(game, Qt::Key_Escape);
                    });
                });
                QTimer::singleShot(1500, game, &QDialog::reject);
            });
            QTest::keyClick(main, Qt::Key_F12);
            previewOk = previewOk && status->text().contains("Playtest ended");
            if (!previewOk)
                std::cerr << "Preview status: " << status->text().toStdString() << std::endl;
            w->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Apply)->click();
            add->click();
            auto *next = static_cast<QPlainTextEdit *>(pages->currentWidget());
            scriptsOk = scriptsOk && next->toPlainText().contains("class MyBehaviour2 extends Behaviour") &&
                        next->toPlainText().contains("new MyBehaviour2();");
            main->setPlainText("Main.party.gainGold(2);");
        }
        w->reject();
    });
    QTest::keyClick(canvas, Qt::Key_F11);
    CHECK(scriptsOk);
    CHECK(navigationOk);
    CHECK(errorsOk);
    CHECK(previewOk);
    CHECK(ed.document().scripts.last().source.endsWith("battle(1);"));
    CHECK(ed.document().scripts.at(ed.document().scripts.size() - 2).name == "FrameProbe");
    QTemporaryDir folder;
    QString error;
    CHECK(folder.isValid() && packageGame(ed.document(), folder.filePath("Test"), error));
    auto snapshot = loadProject(folder.filePath("Test/Game.rpgw"), error);
    CHECK(snapshot && snapshot->scripts == ed.document().scripts);
    TestGame applied(*snapshot);
    CHECK(applied.shows("", "Forest slime"));
    CHECK(applied.shows("return", "Regen +5 HP"));
    applied.expect("Main.variables.get(19) == 42 && Main.variables.get(20) == 2");
    applied.expect("Main.party.gold == 17 && Main.scene.enemy.hp == 8 && Main.player.actor().hp == 45");
#ifdef Q_OS_MACOS
    // Run the exported game with only the standard system tools on PATH.
    auto smoke = *snapshot;
    smoke.scripts.append(Script{"Check exported damage", R"ts(
Main.scene = new class {
    update(): void {
        const battle = new Scene_Battle(1);
        battle.playerTurn();
        if (battle.enemy.hp !== 8 || Main.party.gold !== 17 || Main.variables.get(19) !== 42) {
            throw new Error('Exported project did not preserve the F11 edits.');
        }
        Main.scene = null;
    }
    draw(): void {}
};
)ts"});
    CHECK(saveProject(smoke, folder.filePath("Test/Game.rpgw"), error));
    QProcess player;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("PATH", "/usr/bin:/bin");
    player.setProcessEnvironment(environment);
    player.start(folder.filePath("Test/RPGPlayer.app/Contents/MacOS/RPGPlayer"), {"-platform", "offscreen"});
    CHECK(player.waitForStarted(3000));
    if (!player.waitForFinished(6000)) {
        player.kill();
        player.waitForFinished();
        throw std::runtime_error("Exported player did not finish. " +
                                 player.readAllStandardError().toStdString());
    }
    CHECK(player.exitStatus() == QProcess::NormalExit && player.exitCode() == 0);
#endif
    auto out = qEnvironmentVariable("RPG_PREVIEWS");
    if (!out.isEmpty()) {
        snapshot->scripts.removeAt(snapshot->scripts.size() - 2);
        snapshot->scripts[1].enabled = false;
        CHECK(saveProject(*snapshot, out + "/combat-test.rpgw", error));
    }
    trigger("Undo");
    CHECK(ed.document().scripts == Project::sample().scripts);
    QTimer::singleShot(50, &ed, [&] {
        auto *w = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!w)
            return;
        for (auto *b : w->findChildren<QPushButton *>())
            if (b->text() == "Edit…") {
                QTimer::singleShot(50, w, [&] {
                    auto *command = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                    if (!command)
                        return;
                    auto *code = command->findChild<QPlainTextEdit *>("tsSource");
                    eventScriptOk = code && code->isVisible() && code->toPlainText() == "Village.greet();";
                    capture(command, "script-event");
                    if (code)
                        code->setPlainText("reward(5);");
                    command->accept();
                });
                b->click();
                break;
            }
        w->accept();
    });
    QTest::mouseDClick(canvas, Qt::LeftButton, {}, QPoint(14 * 32 + 8, 11 * 32 + 8));
    CHECK(eventScriptOk && ed.map().events.value(ed.map().key({14, 11})).commands[0].text == "reward(5);");
    trigger("Undo");
    dialog("Playtest", "game");
    trigger("Playtest");
    CHECK(dialogSeen);
    bool effectsOk = false;
    QTimer::singleShot(80, &ed, [&] {
        auto *w = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!w)
            return;
        auto *opacity = w->findChild<QSpinBox *>("fogOpacity");
        auto *particles = w->findChild<QComboBox *>("particles");
        auto *transition = w->findChild<QComboBox *>("transition");
        auto *preview = w->findChild<QWidget *>("mapPreview");
        auto *play = w->findChild<QPushButton *>("transitionPreview");
        if (!opacity || !particles || !transition || !preview || !play) {
            w->reject();
            return;
        }
        opacity->setValue(50);
        particles->setCurrentText("Fireflies");
        transition->setCurrentText("Iris");
        capture(w, "map-effects");
        const auto before = preview->grab().toImage();
        play->click();
        effectsOk = play->isEnabled() && preview->grab().toImage() != before;
        w->accept();
    });
    trigger("Map Properties…");
    CHECK(effectsOk && ed.map().effects.transition == "iris" && ed.map().effects.fogOpacity == 50 &&
          ed.map().effects.particles == "fireflies");
    trigger("Undo");
    CHECK(ed.map().effects == MapEffects{});
    dialog("New Map", "new-map", true);
    trigger("New Map…");
    CHECK(dialogSeen && ed.document().maps.size() == 4);
    trigger("Undo");
    CHECK(ed.document().maps.size() == 3);
    ed.hide();
}
} // namespace
void onlineTests();
void onlineGuiTests();
void loginScreenTest();
void exportTests();
void touchTests();
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    styleEditor();
    try {
        exportTests();
        touchTests();
        drawing();
        storage();
        upperLayers();
        checkPrefabsAndCollisions();
        trees();
        atmosphere();
        gameplay();
        scripting();
        behaviours();
        definitions();
        layerTools();
        gui();
        onlineTests();
        onlineGuiTests();
        loginScreenTest();
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
    std::cout << "Map editing, storage, gameplay and GUI tests passed.\n";
}
