#include "art.h"
#include <cmath>

namespace rpg {
Tiles::Tiles(const Project &project)
    : atlas(Columns * Tile, project.passage.size() / Columns * Tile, QImage::Format_ARGB32_Premultiplied),
      aboveCharacters(project.aboveCharacters) {
    atlas.fill(Qt::transparent);
    QPainter p(&atlas);
    p.drawImage(0, 0, villageTiles());
    int y = BuiltinRows * Tile;
    for (const auto &sheet : project.sheets) {
        p.drawImage(0, y, sheet.image);
        y += sheet.image.height();
    }
}
QImage Tiles::terrain(int id, int edges) const {
    int key = id * 256 + edges;
    auto it = borders.constFind(key);
    if (it != borders.cend())
        return it.value();
    auto tile = atlas.copy(source(id));
    auto grass = atlas.copy(source(1));
    bool water = id == 4;
    for (int y = 0; y < Tile; ++y)
        for (int x = 0; x < Tile; ++x) {
            int dist = 64;
            int dx[4] = {x, x, 31 - x, 31 - x}, dy[4] = {y, 31 - y, 31 - y, y};
            for (int i = 0; i < 4; ++i) {
                bool a = edges & (1 << i), b = edges & (1 << ((i + 1) % 4));
                int u = (i % 2) ? dx[i] : dy[i], v = (i % 2) ? dy[i] : dx[i];
                if (a)
                    dist = qMin(dist, u);
                if (b)
                    dist = qMin(dist, v);
                if (a && b && u < 11 && v < 11)
                    dist = qMin(dist, 11 - int(std::hypot(11 - u, 11 - v)));
                if (!a && !b && (edges & (16 << i)))
                    dist = qMin(dist, int(std::hypot(u, v)));
            }
            dist -= ((x * 7 + y * 19 + x * y * 3) % 13) / 6;
            if (dist < 2)
                tile.setPixel(x, y, grass.pixel(x, y));
            else if (water && dist < 7) {
                const unsigned bank[] = {0x537741, 0xaa7a4f, 0x986542, 0x317b93, 0xace3d3};
                tile.setPixel(x, y, 0xff000000 | bank[dist - 2]);
            } else if (dist == 2)
                tile.setPixel(x, y, id == 2 ? 0xff689d48 : 0xffb0995f);
            else if (dist == 3 && id == 3)
                tile.setPixel(x, y, 0xffdab06e);
        }
    borders.insert(key, tile);
    return tile;
}
void Tiles::drawTile(QPainter &p, QPoint cell, int id, int scale) const {
    if (id)
        p.drawImage(QRect(cell * scale, QSize(scale, scale)), atlas, source(id));
}
void Tiles::draw(QPainter &p, const Map &m, QRect area, int scale, Pass pass, int focusedLayer,
                 int visibleLayers) const {
    if (pass == Pass::All) {
        draw(p, m, area, scale, Pass::Below, focusedLayer, visibleLayers);
        draw(p, m, area, scale, Pass::Above, focusedLayer, visibleLayers);
        return;
    }
    area &= m.bounds();
    visibleLayers = qBound(0, visibleLayers, TileLayerCount);
    for (int l = 0; l < visibleLayers; ++l) {
        p.setOpacity(focusedLayer >= 0 && l != focusedLayer ? 0.46 : 1.);
        for (int y = area.top(); y <= area.bottom(); ++y)
            for (int x = area.left(); x <= area.right(); ++x) {
                QPoint cell(x, y);
                int id = m.tile(l, cell);
                if (!id || aboveCharacters.contains(id) != (pass == Pass::Above))
                    continue;
                int edges = 0;
                if (id >= 2 && id <= 6) {
                    const QPoint offsets[] = {{0, -1},  {-1, 0}, {0, 1}, {1, 0},
                                              {-1, -1}, {-1, 1}, {1, 1}, {1, -1}};
                    for (int i = 0; i < 8; ++i) {
                        QPoint neighbor = cell + offsets[i];
                        if (m.bounds().contains(neighbor) && m.tile(l, neighbor) != id)
                            edges |= 1 << i;
                    }
                }
                if (edges)
                    p.drawImage(QRect(cell * scale, QSize(scale, scale)), terrain(id, edges));
                else
                    drawTile(p, cell, id, scale);
            }
    }
    p.setOpacity(1);
}
void Tiles::events(QPainter &p, const Map &m, int scale, bool editing, QPoint start) const {
    auto marker = [&](QPoint pos, int graphic, bool player) {
        QRect r(pos * scale, QSize(scale, scale));
        if (editing) {
            p.fillRect(r, player ? QColor(36, 98, 195, 210) : QColor(35, 32, 57, 108));
            p.setPen(Qt::black);
            p.drawRect(r.adjusted(0, 0, -1, -1));
            p.setPen(Qt::white);
            p.drawRect(r.adjusted(1, 1, -2, -2));
        }
        if (player) {
            QFont f = p.font();
            f.setBold(true);
            f.setPixelSize(scale * 2 / 3);
            p.setFont(f);
            p.drawText(r, Qt::AlignCenter, "S");
        } else
            p.drawImage(editing ? r.adjusted(2, 2, -2, -2) : r, sprite(graphic));
    };
    for (auto it = m.events.cbegin(); it != m.events.cend(); ++it)
        marker(m.pos(it.key()), it->graphic, false);
    if (editing && m.bounds().contains(start))
        marker(start, 0, true);
}
} // namespace rpg
