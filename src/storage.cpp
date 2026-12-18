#include "project.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>

namespace rpg {
QImage readFogTexture(QIODevice &input) {
    QImageReader reader(&input, "png");
    const auto size = reader.size();
    if (size.isEmpty() || size.width() > MapEffects::MaxTextureSize ||
        size.height() > MapEffects::MaxTextureSize)
        return {};
    return reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
namespace {
constexpr auto ProjectFormat = "RPG Make TS 1";
constexpr auto ScriptLanguage = "typescript";
constexpr int LegacyLayerCount = 3;
constexpr int FileLimit = 96 * 1024 * 1024;
constexpr int FogPixelLimit = 32 * 1024 * 1024;
QJsonObject encodeRegion(const Map &m) {
    QJsonArray layers, events;
    for (const auto &plane : m.layers) {
        QJsonArray runs;
        for (int i = 0; i < plane.size();) {
            int end = i + 1;
            while (end < plane.size() && plane[end] == plane[i])
                ++end;
            runs.append(plane[i]);
            runs.append(end - i);
            i = end;
        }
        layers.append(runs);
    }
    for (auto ev = m.events.cbegin(); ev != m.events.cend(); ++ev) {
        const auto &e = ev.value();
        QJsonArray commands;
        for (const auto &c : e.commands)
            commands.append(QJsonArray{int(c.type), c.text, c.value, c.target.x(), c.target.y(), c.enabled});
        events.append(QJsonObject{{"cell", ev.key()},
                                  {"name", e.name},
                                  {"graphic", e.graphic},
                                  {"solid", e.solid},
                                  {"touch", e.touch},
                                  {"once", e.once},
                                  {"condition", e.condition},
                                  {"commands", commands}});
    }
    return {{"name", m.name},
            {"width", m.size.width()},
            {"height", m.size.height()},
            {"runs", layers},
            {"events", events}};
}
QJsonObject encode(const Project &p, bool dataOnly = false) {
    QJsonArray maps, items, enemies, sheets, passage, aboveCharacters, scripts;
    if (!dataOnly)
        for (const auto &script : p.scripts)
            scripts.append(
                QJsonObject{{"name", script.name}, {"source", script.source}, {"enabled", script.enabled}});
    for (const auto &i : p.items)
        items.append(QJsonArray{i.name, i.healing});
    for (const auto &e : p.enemies)
        enemies.append(QJsonArray{e.name, e.hp, e.attack, e.reward});
    if (!dataOnly)
        for (const auto &s : p.sheets) {
            QBuffer png;
            png.open(QIODevice::WriteOnly);
            if (!s.image.save(&png, "PNG"))
                return {};
            sheets.append(QJsonArray{s.name, QString::fromLatin1(png.data().toBase64())});
        }
    for (int id = 0; id < p.passage.size(); ++id) {
        passage.append(p.passage[id]);
        if (p.aboveCharacters.contains(id))
            aboveCharacters.append(id);
    }
    int fogPixels = 0;
    for (auto it = p.maps.cbegin(); it != p.maps.cend(); ++it) {
        const auto &m = it.value();
        const auto &fx = m.effects;
        QJsonObject effects{
            {"fogOpacity", fx.fogOpacity}, {"fogZoom", fx.fogZoom},  {"fogX", fx.fogX}, {"fogY", fx.fogY},
            {"particles", fx.particles},   {"count", fx.count},      {"wind", fx.wind}, {"speed", fx.speed},
            {"transition", fx.transition}, {"duration", fx.duration}};
        if (!dataOnly && !fx.fogTexture.isNull()) {
            fogPixels += fx.fogTexture.width() * fx.fogTexture.height();
            QBuffer png;
            png.open(QIODevice::WriteOnly);
            if (fogPixels > FogPixelLimit || !fx.fogTexture.save(&png, "PNG"))
                return {};
            effects.insert("texture", QString::fromLatin1(png.data().toBase64()));
        }
        auto map = encodeRegion(m);
        map.insert("id", it.key());
        map.insert("parent", m.parent);
        map.insert("effects", effects);
        if (!dataOnly) {
            QJsonArray names;
            for (const auto &name : m.layerNames)
                names.append(name);
            map.insert("layerNames", names);
        }
        maps.append(map);
    }
    QJsonObject data{{"format", ProjectFormat},
                     {"language", ScriptLanguage},
                     {"scripts", scripts},
                     {"title", p.title},
                     {"hero", p.hero},
                     {"hp", p.hp},
                     {"attack", p.attack},
                     {"graphic", p.graphic},
                     {"items", items},
                     {"enemies", enemies},
                     {"sheets", sheets},
                     {"passage", passage},
                     {"aboveCharacters", aboveCharacters},
                     {"maps", maps},
                     {"start", QJsonArray{p.startMap, p.start.x(), p.start.y()}}};
    if (!dataOnly) {
        data.insert("worldId", p.worldId);
        const auto &d = p.distribution;
        // Previously bundled 0.17.0 players require a boolean zip field when loading Game.rpgw.
        QJsonObject release{{"online", d.online},
                            {"platform", d.platform},
                            {"zip", false},
                            {"includeServer", d.online && d.includeServer}};
        if (!d.appId.isEmpty())
            release["appId"] = d.appId;
        const auto &t = d.touch;
        release["touch"] = QJsonObject{{"leftHanded", t.leftHanded}, {"dpad", t.dpad},   {"size", t.size},
                                       {"opacity", t.opacity},       {"inset", t.inset}, {"action", t.action},
                                       {"cancel", t.cancel},         {"menu", t.menu}};
        if (d.online) {
            release["host"] = d.host;
            release["port"] = d.port;
            release["accountUrl"] = d.accountUrl;
        }
        data.insert("distribution", release);
    }
    if (!dataOnly && !p.prefabs.isEmpty()) {
        QJsonArray library;
        for (const auto &prefab : p.prefabs)
            library.append(encodeRegion(prefab));
        data.insert("prefabs", library);
    }
    return data;
}

struct Invalid {};
void check(bool ok) {
    if (!ok)
        throw Invalid{};
}
int number(QJsonValue v, int low, int high) {
    auto n = v.toInt();
    check(v.isDouble() && v.toDouble() == n && n >= low && n <= high);
    return n;
}
QString name(QJsonValue v) {
    check(v.isString() && !v.toString().trimmed().isEmpty());
    return v.toString();
}
bool flag(QJsonValue v) {
    check(v.isBool());
    return v.toBool();
}
QJsonArray list(QJsonValue v) {
    check(v.isArray());
    return v.toArray();
}

bool decodeRegion(const QJsonObject &a, Map &m, const Project &p) {
    auto layers = list(a["runs"]);
    check(layers.size() == LegacyLayerCount || layers.size() == TileLayerCount);
    int cells = m.size.width() * m.size.height();
    // The constructor leaves missing upper layers transparent.
    for (int l = 0; l < layers.size(); ++l) {
        auto runs = list(layers.at(l));
        int index = 0;
        for (int i = 0; i < runs.size(); i += 2) {
            int tile = number(runs.at(i), 0, p.passage.size() - 1);
            int count = number(runs.at(i + 1), 1, cells - index);
            std::fill_n(m.layers[l].begin() + index, count, tile);
            index += count;
        }
        check(index == cells);
    }
    for (auto value : list(a["events"])) {
        auto ev = value.toObject();
        int key = number(ev["cell"], 0, cells - 1);
        check(!m.events.contains(key));
        Event e{name(ev["name"]),
                number(ev["graphic"], 0, 6),
                flag(ev["solid"]),
                flag(ev["touch"]),
                flag(ev["once"]),
                number(ev["condition"], 0, 99),
                {}};
        for (auto row : list(ev["commands"])) {
            auto c = row.toArray();
            auto type = CommandType(number(c.at(0), 0, int(CommandType::Script)));
            int n = number(c.at(2), 0, 999999);
            if (type == CommandType::Switch)
                check(n >= 1 && n <= 99);
            if (type == CommandType::Item)
                check(n < p.items.size());
            if (type == CommandType::Battle)
                check(n < p.enemies.size());
            check(c.at(1).isString());
            e.commands.append({type,
                               c.at(1).toString(),
                               n,
                               {number(c.at(3), 0, MaxExtent - 1), number(c.at(4), 0, MaxExtent - 1)},
                               flag(c.at(5))});
        }
        m.events.insert(key, e);
    }
    return layers.size() == LegacyLayerCount;
}

// Saved projects include their own scripts. Only update the original passage loop.
void upgradePassageLoop(QList<Script> &scripts) {
    const QString original = "    passable(x: number, y: number): boolean {\n"
                             "        // Passage 2 defers to the layer below.\n"
                             "        for (const layer of [2, 1, 0]) {\n"
                             "            const tile = this.tileId(x, y, layer);";
    auto updated = original;
    updated.replace("const layer of [2, 1, 0]", "let layer = this.layers.length - 1; layer >= 0; layer--");
    for (auto &script : scripts)
        if (script.name == "Game_Map")
            script.source.replace(original, updated);
}

// Upgrade interdependent original templates as a group. Never replace a
// custom F11 section or mix versions if one of the originals was edited.
void upgradeTemplates(QList<Script> &scripts, const QStringList &sections, const QByteArray &digest) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QList<Script *> originals;
    for (auto &script : scripts) {
        if (!sections.contains(script.name))
            continue;
        if (!script.enabled || sections.value(originals.size()) != script.name)
            return;
        hash.addData(script.source.toUtf8());
        originals.append(&script);
    }
    if (originals.size() == sections.size() && hash.result().toHex() == digest)
        for (auto *script : originals)
            script->source = scriptTemplate(script->name).source;
}

Project decode(const QJsonObject &o) {
    check(o["format"] == ProjectFormat && o["language"] == ScriptLanguage);
    Project p;
    p.scripts.clear();
    for (auto v : list(o["scripts"])) {
        auto section = v.toObject();
        check(section["source"].isString());
        p.scripts.append({name(section["name"]), section["source"].toString(), flag(section["enabled"])});
    }
    p.title = name(o["title"]);
    // Independently opened copies of a pre-multiplayer project must agree on an identity.
    const auto id = o.contains("worldId")
                        ? QUuid(o["worldId"].toString())
                        : QUuid::createUuidV5(QUuid("{f8aa489a-a602-45c0-bce2-769f26995bd8}"),
                                              QJsonDocument(o).toJson(QJsonDocument::Compact));
    check(!id.isNull());
    p.worldId = id.toString(QUuid::WithoutBraces);
    if (o.contains("distribution")) {
        auto &d = p.distribution;
        const auto settings = o["distribution"].toObject();
        d.online = flag(settings["online"]);
        d.platform = settings["platform"].toString();
        if (settings.contains("appId")) {
            d.appId = name(settings["appId"]);
            check(validAppId(d.appId));
        }
        if (settings.contains("touch")) {
            const auto input = settings["touch"].toObject();
            auto &t = d.touch;
            t.leftHanded = flag(input["leftHanded"]);
            t.dpad = flag(input["dpad"]);
            t.size = number(input["size"], 75, 135);
            t.opacity = number(input["opacity"], 25, 100);
            t.inset = number(input["inset"], 0, 48);
            t.action = name(input["action"]);
            t.cancel = name(input["cancel"]);
            t.menu = name(input["menu"]);
            check(t.valid());
        }
        d.includeServer = flag(settings["includeServer"]);
        check(d.online || !d.includeServer);
        if (d.online) {
            d.host = name(settings["host"]);
            d.port = number(settings["port"], 1, 65535);
            d.accountUrl = name(settings["accountUrl"]);
            check(validServerHost(d.host) && validAccountUrl(d.accountUrl));
        }
    } else if (o.contains("multiplayerMenu")) {
        p.distribution.online = flag(o["multiplayerMenu"]);
    }
    p.hero = name(o["hero"]);
    p.hp = number(o["hp"], 1, 9999);
    p.attack = number(o["attack"], 1, 9999);
    p.graphic = number(o["graphic"], 1, 3);
    p.items.clear();
    for (auto v : list(o["items"])) {
        auto a = v.toArray();
        p.items.append({name(a.at(0)), number(a.at(1), 0, 9999)});
    }
    p.enemies.clear();
    for (auto v : list(o["enemies"])) {
        auto a = v.toArray();
        p.enemies.append(
            {name(a.at(0)), number(a.at(1), 1, 9999), number(a.at(2), 1, 9999), number(a.at(3), 0, 9999)});
    }
    check(!p.items.empty() && !p.enemies.empty());
    for (auto v : list(o["sheets"])) {
        auto a = v.toArray();
        QBuffer buf;
        buf.setData(QByteArray::fromBase64(a.at(1).toString().toLatin1()));
        buf.open(QIODevice::ReadOnly);
        QImageReader reader(&buf, "png");
        check(reader.size().width() == Columns * Tile && reader.size().height() <= MaxRows * Tile);
        check(p.addSheet(name(a.at(0)), reader.read()));
    }
    auto passage = list(o["passage"]);
    check(passage.size() == p.passage.size());
    for (int i = 0; i < passage.size(); ++i)
        p.passage[i] = number(passage.at(i), 0, 2);
    if (o.contains("aboveCharacters")) {
        p.aboveCharacters.clear();
        for (const auto &value : list(o["aboveCharacters"]))
            p.aboveCharacters.insert(number(value, 1, p.passage.size() - 1));
    } else {
        // Older projects blocked all six cells. Only change trees with that original pattern.
        for (int left = TreeTop; left < TreeTop + Columns; left += 2) {
            bool original = true;
            for (int row = 0; row < 3; ++row)
                for (int x = 0; x < 2; ++x)
                    original &= p.passage[left + row * Columns + x] == Block;
            if (original)
                for (int row = 0; row < 2; ++row)
                    for (int x = 0; x < 2; ++x)
                        p.passage[left + row * Columns + x] = Inherit;
        }
    }
    p.maps.clear();
    auto maps = list(o["maps"]);
    check(!maps.empty() && maps.size() <= MaxMaps);
    int fogPixels = 0;
    bool hasLegacyLayers = false;
    for (auto v : maps) {
        auto a = v.toObject();
        int id = number(a["id"], 1, 999999);
        check(!p.maps.contains(id));
        Map m(name(a["name"]), {number(a["width"], 1, MaxExtent), number(a["height"], 1, MaxExtent)});
        m.parent = number(a["parent"], 0, 999999);
        if (a.contains("layerNames")) {
            const auto names = list(a["layerNames"]);
            check(names.size() == TileLayerCount);
            for (int i = 0; i < TileLayerCount; ++i) {
                check(names[i].isString() && names[i].toString().size() <= 64);
                m.layerNames[i] = names[i].toString();
            }
        }
        if (a.contains("effects")) {
            auto effects = a["effects"].toObject();
            auto &fx = m.effects;
            fx.fogOpacity = number(effects["fogOpacity"], 0, 100);
            fx.fogZoom = number(effects["fogZoom"], 25, 400);
            fx.fogX = number(effects["fogX"], -200, 200);
            fx.fogY = number(effects["fogY"], -200, 200);
            fx.particles = effects["particles"].toString();
            check(MapEffects::Presets.contains(fx.particles));
            fx.count = number(effects["count"], 0, MapEffects::MaxParticles);
            fx.wind = number(effects["wind"], -200, 200);
            fx.speed = number(effects["speed"], 0, 300);
            fx.transition = effects["transition"].toString();
            check(MapEffects::Transitions.contains(fx.transition));
            fx.duration = number(effects["duration"], 100, 5000);
            if (effects.contains("texture")) {
                QBuffer png;
                png.setData(QByteArray::fromBase64(effects["texture"].toString().toLatin1()));
                png.open(QIODevice::ReadOnly);
                fx.fogTexture = readFogTexture(png);
                fogPixels += fx.fogTexture.width() * fx.fogTexture.height();
                check(!fx.fogTexture.isNull() && fogPixels <= FogPixelLimit);
            }
        }
        hasLegacyLayers |= decodeRegion(a, m, p);
        p.maps.insert(id, m);
    }
    if (o.contains("prefabs")) {
        const auto library = list(o["prefabs"]);
        check(library.size() <= MaxPrefabs);
        QSet<QString> names;
        for (const auto &value : library) {
            auto a = value.toObject();
            Map patch(name(a["name"]), {number(a["width"], 1, MaxExtent), number(a["height"], 1, MaxExtent)},
                      0);
            auto key = patch.name.trimmed().toCaseFolded();
            check(patch.name.size() <= 64 && !names.contains(key));
            names.insert(key);
            check(!decodeRegion(a, patch, p) && patch.contentLayers().any());
            p.prefabs.append(patch);
        }
    }
    if (hasLegacyLayers)
        upgradePassageLoop(p.scripts);
    upgradeTemplates(p.scripts, {"Online", "Interpreter", "Spriteset_Map", "Scene_Battle", "Scene_Item"},
                     "045b50f5fd8f1c1e9a878a0c21fadc07c2b3f6bdbc4829190ea6594ba06e453d");
    upgradeTemplates(p.scripts, {"Online", "Interpreter", "Scene_Battle"},
                     "f9d6369cf318f82b74e489fd5f2c96361681980f51205a525ba3519bebe306c0");
    if (!o.contains("distribution") && std::none_of(p.scripts.begin(), p.scripts.end(), [](const Script &s) {
            return s.name == "LoginScreen";
        })) {
        for (int i = 0; i < p.scripts.size(); ++i)
            if (p.scripts.at(i).name == "Main") {
                p.scripts.insert(i, scriptTemplate("LoginScreen"));
                break;
            }
    }
    auto start = list(o["start"]);
    p.startMap = number(start.at(0), 1, 999999);
    p.start = {number(start.at(1), 0, MaxExtent - 1), number(start.at(2), 0, MaxExtent - 1)};
    auto valid = [&](int id, QPoint pos) {
        check(p.maps.contains(id) && p.maps.constFind(id)->bounds().contains(pos));
    };
    valid(p.startMap, p.start);
    for (const auto &m : std::as_const(p.maps)) {
        QSet<int> ancestors;
        for (int id = m.parent; id; id = p.maps.constFind(id)->parent) {
            check(p.maps.contains(id) && !ancestors.contains(id));
            ancestors.insert(id);
        }
    }
    auto validateTransfers = [&](const Map &m) {
        for (const auto &e : m.events)
            for (const auto &c : e.commands)
                if (c.type == CommandType::Transfer)
                    valid(c.value, c.target);
    };
    for (const auto &m : std::as_const(p.maps))
        validateTransfers(m);
    for (const auto &m : std::as_const(p.prefabs))
        validateTransfers(m);
    return p;
}
} // namespace
QJsonObject runtimeData(const Project &p) {
    return encode(p, true);
}
bool saveProject(const Project &p, const QString &path, QString &error) {
    auto obj = encode(p);
    const auto bytes = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    if (obj.isEmpty() || bytes.size() > FileLimit) {
        error = "Unable to encode this project within 96 MiB.";
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}
std::optional<Project> loadProject(const QString &path, QString &error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return {};
    }
    if (file.size() > FileLimit) {
        error = "Project exceeds 96 MiB.";
        return {};
    }
    try {
        return decode(QJsonDocument::fromJson(file.readAll()).object());
    } catch (const Invalid &) {
        error = "Invalid or unsupported RPG Make TS project. The current project is unchanged.";
        return {};
    }
}
} // namespace rpg
