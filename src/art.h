#pragma once
#include "project.h"
#include <QPainter>

namespace rpg {
QImage villageTiles();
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
    void draw(QPainter &p, const Map &map, QRect area, int scale, int layer = -1, bool hide = false,
              Pass pass = Pass::All) const;
    void drawTile(QPainter &p, QPoint cell, int id, int scale) const;
    void events(QPainter &p, const Map &map, int scale, bool editing, QPoint start) const;
};
} // namespace rpg
