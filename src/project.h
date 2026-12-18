#pragma once
#include <QImage>
#include <QMap>
#include <QRect>
#include <QSet>
#include <array>
#include <bitset>
#include <optional>

namespace rpg {
constexpr int Tile = 32, Columns = 8, BuiltinRows = 18, Builtins = Columns * BuiltinRows;
constexpr int TileLayerCount = 5;
// The last bit represents the Events tab.
using LayerMask = std::bitset<TileLayerCount + 1>;
constexpr int MaxPrefabs = 256;
constexpr int TreeTop = 32, TreeBase = TreeTop + 2 * Columns;
constexpr int MaxExtent = 300, MaxMaps = 200, MaxRows = 512;
inline QRect cellRange(QPoint a, QPoint b) {
    return QRect({qMin(a.x(), b.x()), qMin(a.y(), b.y())}, QPoint(qMax(a.x(), b.x()), qMax(a.y(), b.y())));
}
enum class Tool { Pencil, Rectangle, Ellipse, Fill, Select, Eraser };
enum class CommandType { Message, Transfer, Switch, Item, Battle, Recover, Script };
enum Passage : quint8 { Open, Block, Inherit };
enum class Collision { Free, Terrain, SolidEvent, ConditionalEvent };
enum class Placement { Ready, Outside, Protected, EventConflict };
struct Command {
    CommandType type = CommandType::Message;
    QString text;
    int value = 0;
    QPoint target;
    bool enabled = true;
    bool operator==(const Command &) const = default;
};
struct Event {
    QString name;
    int graphic = 1;
    bool solid = true, touch = false, once = false;
    int condition = 0;
    QList<Command> commands;
    bool operator==(const Event &) const = default;
};
using Plane = QList<quint16>;
struct Stamp {
    int width = 1;
    Plane cells = {1};
    int height() const { return int(cells.size()) / width; }
    int tile(int x, int y) const { return cells[(y % height()) * width + x % width]; }
};
struct MapEffects {
    static constexpr int MaxParticles = 500, MaxTextureSize = 2048;
    static inline const QStringList Presets{"none", "rain", "snow", "fireflies", "embers", "leaves"};
    static inline const QStringList Transitions{"instant", "fade", "white", "crossfade", "wipe", "iris"};
    QImage fogTexture;
    int fogOpacity = 0, fogZoom = 100, fogX = 12, fogY = 0;
    QString particles = "none";
    int count = 90, wind = 0, speed = 100;
    QString transition = "instant";
    int duration = 600;
    bool operator==(const MapEffects &) const = default;
};
struct Map {
    QString name;
    int parent = 0;
    QSize size;
    std::array<Plane, TileLayerCount> layers;
    std::array<QString, TileLayerCount> layerNames;
    QMap<int, Event> events;
    MapEffects effects;
    explicit Map(QString title = "Map", QSize dimensions = {20, 15}, int ground = 1);
    QRect bounds() const { return {{0, 0}, size}; }
    int key(QPoint p) const { return p.y() * size.width() + p.x(); }
    QPoint pos(int key) const { return {key % size.width(), key / size.width()}; }
    int tile(int layer, QPoint p) const { return bounds().contains(p) ? layers[layer][key(p)] : 0; }
    void set(int layer, QPoint p, int id);
    void resize(QSize dimensions);
    Stamp sample(int layer, QRect rect) const;
    void paint(int layer, Tool tool, QPoint start, QPoint end, const Stamp &brush);
    LayerMask contentLayers() const;
    Map extract(QRect area, LayerMask include) const;
    Placement canPlace(const Map &patch, QPoint at, LayerMask include) const;
    Placement place(const Map &patch, QPoint at, LayerMask include);
    bool operator==(const Map &) const = default;
};
struct Item {
    QString name;
    int healing;
};
struct Enemy {
    QString name;
    int hp, attack, reward;
};
struct Sheet {
    QString name;
    QImage image;
};
struct Script {
    QString name;
    QString source;
    bool enabled = true;
    bool operator==(const Script &) const = default;
};
Script scriptTemplate(const QString &name);
QList<Script> starterScripts();

struct TouchSettings {
    bool leftHanded = false, dpad = false;
    int size = 100, opacity = 75, inset = 16;
    QString action = "space", cancel = "esc", menu = "i";
    bool valid() const;
    bool operator==(const TouchSettings &) const = default;
};
bool validAppId(const QString &id);
inline bool mobilePlatform(const QString &platform) {
    return platform == "ios" || platform == "android";
}

struct Distribution {
    bool online = false;
    QString host = "127.0.0.1";
    int port = 42770;
    QString accountUrl = "http://127.0.0.1:8089";
    QString platform;
    bool includeServer = false;
    QString appId;
    TouchSettings touch;
    bool operator==(const Distribution &) const = default;
};
bool validServerHost(const QString &host);
bool validAccountUrl(const QString &url);

struct Project {
    QList<Script> scripts = starterScripts();
    QString worldId;
    Distribution distribution;
    QString title = "New Adventure", hero = "Rowan";
    int hp = 50, attack = 12, graphic = 2;
    QList<Item> items = {{"Potion", 25}, {"Elixir", 100}};
    QList<Enemy> enemies = {{"Forest slime", 32, 5, 12}, {"Stone guardian", 68, 10, 40}};
    QList<Sheet> sheets;
    QList<quint8> passage;
    QSet<int> aboveCharacters;
    QMap<int, Map> maps;
    QList<Map> prefabs;
    int startMap = 1;
    QPoint start = {9, 7};
    Project();
    bool references(int id, QSize newSize = {}) const;
    Collision collisionAt(const Map &map, QPoint cell) const;
    bool addSheet(QString name, const QImage &image);
    static Project sample();
};
bool packageGame(const Project &project, const QString &folder, QString &error);
QImage readFogTexture(QIODevice &input);
bool saveProject(const Project &project, const QString &path, QString &error);
std::optional<Project> loadProject(const QString &path, QString &error);
} // namespace rpg
