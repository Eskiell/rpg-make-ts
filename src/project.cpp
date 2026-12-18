#include "project.h"
#include <QHostAddress>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace rpg {
bool TouchSettings::valid() const {
    static const QRegularExpression key(R"(^(?:space|return|enter|esc|[a-z0-9])\z)");
    return size >= 75 && size <= 135 && opacity >= 25 && opacity <= 100 && inset >= 0 && inset <= 48 &&
           key.match(action).hasMatch() && key.match(cancel).hasMatch() && key.match(menu).hasMatch() &&
           action != cancel && action != menu && cancel != menu;
}

bool validAppId(const QString &id) {
    // Use the common subset of Android application IDs and iOS bundle identifiers.
    static const QRegularExpression pattern(R"(^[a-zA-Z][a-zA-Z0-9]*(?:\.[a-zA-Z][a-zA-Z0-9]*)+\z)");
    return id.size() <= 150 && pattern.match(id).hasMatch();
}

bool validServerHost(const QString &host) {
    if (host.isEmpty() || host.size() > 253 || host != host.trimmed() || host.contains('%'))
        return false;
    QHostAddress ip;
    if (ip.setAddress(host))
        return !ip.isNull() && !ip.isMulticast() && ip != QHostAddress::AnyIPv4 &&
               ip != QHostAddress::AnyIPv6 && ip != QHostAddress::Broadcast;
    static const QRegularExpression label(R"(^[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?\z)");
    bool hasLetter = false;
    for (const auto &part : host.split('.')) {
        if (!label.match(part).hasMatch())
            return false;
        for (const auto &c : part)
            hasLetter |= c.isLetter();
    }
    return hasLetter;
}

bool validAccountUrl(const QString &url) {
    const QUrl target(url, QUrl::StrictMode);
    if (!target.isValid() || url != url.trimmed() || url.endsWith('/') || target.hasQuery() ||
        target.hasFragment() || !target.userInfo().isEmpty() || target.authority().contains('@') ||
        target.port() == 0 || !validServerHost(target.host()) || !target.path().isEmpty())
        return false;
    return target.scheme() == "https" ||
           (target.scheme() == "http" &&
            (target.host() == "localhost" || QHostAddress(target.host()).isLoopback()));
}

Map::Map(QString title, QSize dimensions, int ground) : name(title), size(dimensions) {
    for (int i = 0; i < TileLayerCount; ++i)
        layers[i].fill(i == 0 ? ground : 0, size.width() * size.height());
}
void Map::set(int layer, QPoint p, int id) {
    if (bounds().contains(p))
        layers[layer][key(p)] = id;
}
void Map::resize(QSize dimensions) {
    Map result(name, dimensions);
    result.parent = parent;
    result.effects = effects;
    result.layerNames = layerNames;
    for (int l = 0; l < TileLayerCount; ++l)
        for (int y = 0; y < qMin(size.height(), dimensions.height()); ++y)
            std::copy_n(layers[l].cbegin() + y * size.width(), qMin(size.width(), dimensions.width()),
                        result.layers[l].begin() + y * dimensions.width());
    for (auto it = events.cbegin(); it != events.cend(); ++it)
        if (result.bounds().contains(pos(it.key())))
            result.events[result.key(pos(it.key()))] = it.value();
    *this = std::move(result);
}
Stamp Map::sample(int layer, QRect rect) const {
    rect &= bounds();
    if (rect.isEmpty())
        return {};
    Stamp s{rect.width(), {}};
    for (int y = rect.top(); y <= rect.bottom(); ++y)
        for (int x = rect.left(); x <= rect.right(); ++x)
            s.cells.append(tile(layer, {x, y}));
    return s;
}
void Map::paint(int layer, Tool tool, QPoint start, QPoint end, const Stamp &brush) {
    if (!bounds().contains(start) || !bounds().contains(end) || tool == Tool::Select)
        return;
    QRect r = cellRange(start, end);
    if (tool == Tool::Fill) {
        int old = tile(layer, start);
        QSet<int> seen;
        QList<QPoint> stack{start};
        while (!stack.isEmpty()) {
            QPoint p = stack.takeLast();
            if (!bounds().contains(p) || seen.contains(key(p)) || tile(layer, p) != old)
                continue;
            seen.insert(key(p));
            set(layer, p, brush.tile(p.x(), p.y()));
            stack << p + QPoint(0, -1) << p + QPoint(0, 1) << p + QPoint(1, 0) << p + QPoint(-1, 0);
        }
    } else if (tool == Tool::Rectangle || tool == Tool::Ellipse) {
        for (int y = 0; y < r.height(); ++y)
            for (int x = 0; x < r.width(); ++x) {
                double dx = (2. * x + 1) / r.width() - 1., dy = (2. * y + 1) / r.height() - 1.;
                if (tool == Tool::Rectangle || dx * dx + dy * dy <= 1)
                    set(layer, r.topLeft() + QPoint(x, y), brush.tile(x, y));
            }
    } else {
        int steps = qMax(1, qMax(r.width(), r.height()) - 1);
        for (int i = 0; i <= steps; ++i) {
            QPoint p = start + (end - start) * (double(i) / steps);
            if (tool == Tool::Eraser)
                set(layer, p, 0);
            else
                for (int y = 0; y < brush.height(); ++y)
                    for (int x = 0; x < brush.width; ++x)
                        set(layer, p + QPoint(x, y), brush.tile(x, y));
        }
    }
}
LayerMask Map::contentLayers() const {
    LayerMask mask;
    for (int i = 0; i < TileLayerCount; ++i)
        mask[i] = std::any_of(layers[i].cbegin(), layers[i].cend(), [](int id) { return id != 0; });
    mask[TileLayerCount] = !events.isEmpty();
    return mask;
}

Map Map::extract(QRect area, LayerMask include) const {
    area &= bounds();
    Map patch("Prefab", area.size(), 0);
    for (int i = 0; i < TileLayerCount; ++i)
        if (include[i])
            patch.layers[i] = sample(i, area).cells;
    if (include[TileLayerCount])
        for (auto it = events.cbegin(); it != events.cend(); ++it)
            if (const auto cell = pos(it.key()); area.contains(cell))
                patch.events.insert(patch.key(cell - area.topLeft()), it.value());
    return patch;
}

Placement Map::canPlace(const Map &patch, QPoint at, LayerMask include) const {
    if (!bounds().contains(QRect(at, patch.size)))
        return Placement::Outside;
    if (include.none())
        return Placement::Protected;
    if (include[TileLayerCount])
        for (auto it = patch.events.cbegin(); it != patch.events.cend(); ++it)
            if (events.contains(key(at + patch.pos(it.key()))))
                return Placement::EventConflict;
    return Placement::Ready;
}

Placement Map::place(const Map &patch, QPoint at, LayerMask include) {
    auto result = canPlace(patch, at, include);
    if (result != Placement::Ready)
        return result;
    for (int i = 0; i < TileLayerCount; ++i)
        if (include[i])
            for (int k = 0; k < patch.layers[i].size(); ++k)
                if (int id = patch.layers[i][k])
                    set(i, at + patch.pos(k), id);
    if (include[TileLayerCount])
        for (auto it = patch.events.cbegin(); it != patch.events.cend(); ++it)
            events.insert(key(at + patch.pos(it.key())), it.value());
    return Placement::Ready;
}

// Mirror the default Game_Map and Game_Player rules without running project scripts in the editor.
Collision Project::collisionAt(const Map &map, QPoint cell) const {
    bool passable = map.tile(0, cell) != 0;
    for (int i = TileLayerCount - 1; i >= 0; --i) {
        int id = map.tile(i, cell);
        if (id && passage[id] != Inherit) {
            passable = passage[id] == Open;
            break;
        }
    }
    if (!passable)
        return Collision::Terrain;
    auto it = map.events.constFind(map.key(cell));
    if (it == map.events.cend() || !it->solid)
        return Collision::Free;
    return it->condition ? Collision::ConditionalEvent : Collision::SolidEvent;
}

Project::Project() : worldId(QUuid::createUuid().toString(QUuid::WithoutBraces)), passage(Builtins, Inherit) {
    maps.insert(1, Map("Map001"));
    for (int id : {1, 2, 3, 5, 6, 7, 28, 29, 30, 31, 86, 87, 133, 134, 135, 136, 137, 138})
        passage[id] = Open;
    for (int id : {4,  16, 17, 18, 19, 20, 21, 22, 23, 24, 25,  26,  27,  61,  62,
                   69, 70, 71, 77, 78, 79, 85, 93, 94, 95, 139, 140, 141, 142, 143})
        passage[id] = Block;
    for (int i = TreeTop; i < TreeBase; ++i)
        aboveCharacters.insert(i);
    for (int i = TreeBase; i < TreeBase + Columns; ++i)
        passage[i] = Block;
    for (int base : {56, 96})
        for (int y = 0; y < 5; ++y)
            for (int x = 0; x < 5; ++x)
                passage[base + y * 8 + x] = Block;
    for (int row = 12; row < 16; ++row)
        for (int x = 5; x < 8; ++x)
            passage[row * 8 + x] = Block;
}
bool Project::references(int id, QSize newSize) const {
    QRect allowed({0, 0}, newSize);
    if (startMap == id && !allowed.contains(start))
        return true;
    auto referencesMap = [&](const Map &map) {
        for (const auto &event : map.events)
            for (const auto &cmd : event.commands)
                if (cmd.type == CommandType::Transfer && cmd.value == id && !allowed.contains(cmd.target))
                    return true;
        return false;
    };
    return std::any_of(maps.cbegin(), maps.cend(), referencesMap) ||
           std::any_of(prefabs.cbegin(), prefabs.cend(), referencesMap);
}
bool Project::addSheet(QString name, const QImage &image) {
    if (image.isNull() || image.width() != Columns * Tile || image.height() % Tile ||
        passage.size() / Columns + image.height() / Tile > MaxRows)
        return false;
    sheets.append({name, image});
    passage.append(QList<quint8>(Columns * image.height() / Tile, Open));
    return true;
}
} // namespace rpg

namespace rpg {
Project Project::sample() {
    Project p;
    p.worldId = "a594f356-61c1-4c27-b180-02f89a98bf6a";
    p.title = "The Willow Vale";
    p.start = {12, 12};
    Map village("Willowbrook", {36, 26}), inn("The Lantern Inn", {20, 15}, 85),
        grove("Pinewood Trail", {26, 19}, 2);
    village.layerNames = {"Terrain", "Details", "Trees & buildings"};
    inn.layerNames = {"Floor", "Furniture"};
    grove.layerNames = {"Terrain", "Plants", "Trees"};
    inn.parent = 1;
    auto patch = [](Map &m, int l, int x, int y, int w, int h, int id) {
        m.paint(l, Tool::Rectangle, {x, y}, {x + w - 1, y + h - 1}, {1, {quint16(id)}});
    };
    auto stamp = [](Map &m, int l, int x, int y, int id, int w, int h) {
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i)
                m.set(l, {x + i, y + j}, id + j * Columns + i);
    };
    auto decorate = [](Map &m) {
        for (int y = 0; y < m.size.height(); ++y)
            for (int x = 0; x < m.size.width(); ++x) {
                int hash = (x * 379 + y * 151 + x * y * 13 + 71) % 157;
                if (hash < 24)
                    m.set(1, {x, y}, hash < 16 ? 8 : 9 + (hash % 6));
            }
    };
    auto door = [](Map &map, QPoint at, int destination, QPoint target) {
        map.events[map.key(at)] = {
            "Entrance", 0, false, true, false, 0, {{CommandType::Transfer, "", destination, target}}};
    };
    decorate(village);
    auto rect = [&](int x, int y, int w, int h, int id) { patch(village, 0, x, y, w, h, id); };
    rect(11, 0, 3, 26, 3);
    rect(0, 10, 36, 3, 3);
    rect(6, 7, 2, 4, 3);
    rect(17, 7, 2, 4, 3);
    rect(5, 12, 2, 3, 3);
    rect(4, 14, 2, 8, 3);
    rect(6, 20, 7, 2, 3);
    rect(10, 9, 5, 5, 3);
    rect(8, 10, 3, 4, 5);
    rect(17, 19, 2, 3, 3);
    rect(13, 20, 5, 2, 3);
    rect(28, 8, 4, 3, 3);
    rect(29, 5, 2, 4, 3);
    rect(29, 13, 2, 7, 3);
    rect(7, 0, 2, 3, 2);
    rect(0, 3, 4, 5, 2);
    rect(0, 15, 4, 6, 2);
    rect(18, 21, 5, 5, 2);
    rect(22, 0, 4, 4, 4);
    rect(23, 3, 4, 4, 4);
    rect(22, 6, 4, 3, 4);
    rect(22, 9, 3, 6, 4);
    rect(21, 14, 4, 5, 4);
    rect(22, 18, 4, 3, 4);
    rect(23, 20, 4, 6, 4);
    for (int y = 0; y < 26; ++y)
        for (int x = 0; x < 36; ++x) {
            int base = village.tile(0, {x, y});
            if (base == 3 || base == 4 || base == 5)
                village.set(1, {x, y}, 0);
        }
    for (int y = 0; y < 3; ++y)
        patch(village, 1, 21, 10 + y, 5, 1, 28 + y);
    for (QPoint pos : {QPoint(24, 2), {25, 4}, {23, 8}, {22, 16}, {24, 21}})
        village.set(1, pos, 15);
    for (int x = 0; x < 36; x += 2)
        if (x < 10 || (x > 13 && x < 22) || x >= 26) {
            stamp(village, 2, x, -1, 32 + ((x / 2) % 2) * 2, 2, 3);
            stamp(village, 2, x, 23, x == 8 || x == 14 ? 36 : 32, 2, 3);
        }
    for (int y : {1, 3, 5, 7, 13, 15, 17, 19, 21})
        for (int x : {0, 34})
            stamp(village, 2, x, y, y % 3 ? 32 : 34, 2, 3);
    for (QPoint pos : {QPoint(2, 1),
                       {9, 2},
                       {14, 1},
                       {20, 2},
                       {2, 13},
                       {2, 17},
                       {19, 16},
                       {3, 21},
                       {15, 21},
                       {26, 5},
                       {27, 2},
                       {29, 1},
                       {31, 4},
                       {32, 7},
                       {26, 14},
                       {31, 13},
                       {31, 17},
                       {28, 19},
                       {32, 21}})
        stamp(village, 2, pos.x(), pos.y(), pos.x() % 3 == 0 ? 36 : pos.y() % 2 ? 34 : 32, 2, 3);
    for (int x : {2, 3, 4, 5, 8, 9, 10, 14, 15, 16, 19, 20})
        village.set(1, {x, 8}, 24);
    for (int x : {5, 8, 16, 19})
        village.set(1, {x, 8}, 25);
    stamp(village, 2, 4, 2, 56, 5, 5);
    stamp(village, 2, 15, 2, 96, 5, 5);
    stamp(village, 2, 15, 14, 56, 5, 5);
    stamp(village, 2, 8, 12, 61, 2, 2);
    for (int x : {5, 8, 16, 19})
        village.set(1, {x, 7}, 17);
    for (int x : {6, 7, 8, 9, 10})
        for (int y = 16; y < 20; ++y)
            village.set(1, {x, y}, 77 + (x + 2) % 3);
    for (int x = 6; x <= 10; ++x)
        village.set(1, {x, 15}, 24);
    for (int y = 16; y < 20; ++y)
        village.set(1, {10, y}, 26);
    for (QPoint at : {QPoint(10, 7), {14, 7}, {20, 9}, {26, 9}, {10, 13}, {14, 13}, {10, 21}, {14, 21}})
        stamp(village, 2, at.x(), at.y(), 63, 1, 2);
    for (QPoint at : {QPoint(2, 9),
                      {4, 9},
                      {8, 9},
                      {10, 5},
                      {15, 9},
                      {16, 9},
                      {19, 9},
                      {18, 13},
                      {3, 16},
                      {5, 22},
                      {28, 9},
                      {31, 8},
                      {27, 13},
                      {28, 13},
                      {16, 19},
                      {19, 19}})
        village.set(1, at, at.y() % 2 ? 17 : 16);
    for (QPoint at : {QPoint(3, 7), {4, 7}, {20, 7}, {6, 14}, {27, 9}, {20, 19}, {28, 17}})
        village.set(1, at, 20);
    village.set(1, {3, 6}, 21);
    village.set(1, {2, 6}, 21);
    village.set(1, {6, 13}, 21);
    village.set(1, {20, 6}, 21);
    village.set(1, {15, 19}, 21);
    for (int y = 0; y < 3; ++y)
        village.set(1, {29 + y, 8}, 31);
    for (int y = 4; y <= 5; ++y)
        for (int x = 29; x <= 30; ++x)
            village.set(1, {x, y}, 27);
    for (int x : {3, 4, 5, 8, 9, 15, 16, 18, 19})
        village.set(1, {x, 5 + (x % 2)}, 9 + (x % 4));
    for (int x : {2, 3, 4, 5, 7, 9, 10, 15, 16, 17, 18, 19})
        village.set(1, {x, 9}, 9 + x % 4);
    for (int x : {2, 3, 7, 14, 15, 16, 17, 18, 19, 20})
        village.set(1, {x, 13}, 9 + x % 4);
    door(village, {6, 7}, 2, {9, 11});
    door(inn, {9, 12}, 1, {6, 8});
    for (int y = 10; y <= 12; ++y)
        door(village, {35, y}, 3, {1, 9});
    village.events[village.key({14, 11})] = {
        "Mira", 1, true, false, false, 0, {{CommandType::Script, "Village.greet();", 0, {}}}};
    p.scripts.insert(p.scripts.size() - 1, scriptTemplate("Village"));
    village.events[village.key({20, 12})] = {
        "Crossroads",
        5,
        true,
        false,
        false,
        0,
        {{CommandType::Message, "West  •  The Lantern Inn\nEast  •  Pinewood Trail", 0, {}}}};
    village.events[village.key({9, 10})] = {
        "Supplies", 4, true, false, true, 0, {{CommandType::Item, "", 1, {}}}};
    village.events[village.key({17, 7})] = {
        "Blue cottage",
        0,
        false,
        true,
        false,
        0,
        {{CommandType::Message, "The door is locked. A note reads, “Gone fishing.”", 0, {}}}};
    village.events[village.key({17, 19})] = {
        "Gardener",
        3,
        true,
        false,
        false,
        0,
        {{CommandType::Message, "I left an elixir beside the well. Take it with you!", 0, {}}}};
    patch(inn, 0, 3, 3, 14, 10, 7);
    patch(inn, 0, 8, 5, 3, 8, 86);
    patch(inn, 1, 3, 3, 14, 1, 27);
    stamp(inn, 1, 3, 3, 101, 2, 2);
    stamp(inn, 1, 14, 3, 101, 2, 2);
    stamp(inn, 1, 5, 7, 117, 2, 2);
    stamp(inn, 1, 12, 7, 117, 2, 2);
    stamp(inn, 1, 16, 5, 103, 1, 2);
    for (int x : {4, 7, 11, 14})
        stamp(inn, 1, x, 7, 119, 1, 2);
    for (int x : {6, 12})
        inn.set(1, {x, 3}, 93);
    inn.set(1, {9, 12}, 31);
    inn.events[inn.key({9, 6})] = {
        "Innkeeper",
        3,
        true,
        false,
        false,
        0,
        {{CommandType::Message, "Rest as long as you like. The first night is on us.", 0, {}},
         {CommandType::Recover, "", 0, {}}}};
    decorate(grove);
    patch(grove, 0, 0, 8, 20, 3, 3);
    for (int x = 0; x < 25; x += 2)
        for (int y : {0, 2, 4, 11, 13, 15})
            if (x % 4 || y != 4)
                stamp(grove, 2, x, y, ((x + y) % 3) ? 34 : 32, 2, 3);
    for (int y = 8; y <= 10; ++y)
        door(grove, {0, y}, 1, {34, 11});
    grove.events[grove.key({9, 9})] = {"Wild slime",
                                       6,
                                       true,
                                       true,
                                       true,
                                       0,
                                       {{CommandType::Battle, "", 0, {}}, {CommandType::Switch, "", 1, {}}}};
    grove.events[grove.key({17, 9})] = {
        "Treasure", 4, true, false, true, 1, {{CommandType::Item, "", 1, {}}}};
    LayerMask objects;
    objects.set(2);
    auto apple = village.extract({9, 2, 2, 3}, objects);
    apple.name = "Apple tree";
    LayerMask details;
    details.set(1);
    auto garden = village.extract({6, 15, 5, 5}, details);
    garden.name = "Vegetable garden";
    auto building = objects | details;
    building.set(TileLayerCount);
    auto lodge = village.extract({4, 2, 5, 6}, building);
    lodge.name = "Inn with entrance";
    p.prefabs = {apple, garden, lodge};
    p.maps = {{1, village}, {2, inn}, {3, grove}};
    return p;
}
} // namespace rpg
