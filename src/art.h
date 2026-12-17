#pragma once
#include "project.h"
#include <QPainter>
#include <bitset>

namespace rpg {
// The last bit represents the Events tab.
using LayerMask = std::bitset<TileLayerCount + 1>;

QImage villageTiles();
void drawEffects(QPainter &painter, const MapEffects &effects, QPoint scroll, double seconds);
void drawTransition(QPainter &painter, const QImage &from, const QImage &to, const QString &type,
                    double progress);
QImage sprite(int graphic, int direction = 0, int step = 0);
class Tiles {
    QImage atlas;
    QSet<int> aboveCharacters;
    mutable QHash<int, QImage> borders;
    QImage terrain(int id, int edges) const;

  public:
    enum class Pass { All, Below, Above };
    explicit Tiles(const Project &project);
    const QImage &image() const { return atlas; }
    static QRect source(int id) { return {id % Columns * Tile, id / Columns * Tile, Tile, Tile}; }
    void draw(QPainter &p, const Map &map, QRect area, int scale, Pass pass = Pass::All,
              int focusedLayer = -1, LayerMask hidden = {}) const;
    void drawTile(QPainter &p, QPoint cell, int id, int scale) const;
    void events(QPainter &p, const Map &map, int scale, bool editing, QPoint start) const;
};
} // namespace rpg
