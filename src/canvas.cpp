#include "editor.h"
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollBar>
#include <QStatusBar>

namespace rpg {
namespace {
void outline(QPainter &p, QRect r) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::black, 3));
    p.drawRect(r.adjusted(1, 1, -2, -2));
    p.setPen(QPen(Qt::white, 1));
    p.drawRect(r.adjusted(1, 1, -2, -2));
}
void checks(QPainter &p, QRect area, bool dim = false) {
    p.fillRect(area, dim ? QColor(33, 44, 63) : QColor(235, 235, 235));
    const QColor alternate = dim ? QColor(40, 52, 70) : QColor(214, 214, 214);
    for (int y = area.top() / 8; y <= area.bottom() / 8; ++y)
        for (int x = area.left() / 8; x <= area.right() / 8; ++x)
            if ((x + y) % 2)
                p.fillRect(x * 8, y * 8, 8, 8, alternate);
}
} // namespace
Palette::Palette(Editor &host) : editor(host) {
    setObjectName("palette");
    setFixedSize(host.tiles.image().size());
    setMouseTracking(true);
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QWidget::customContextMenuRequested, this, [this](QPoint point) {
        QPoint cell(point.x() / Tile, point.y() / Tile);
        if (rect().contains(point) && !cell.isNull())
            editor.openDatabase(selection.contains(cell) ? selection : QRect(cell, QSize(1, 1)));
    });
}
void Palette::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    checks(p, e->rect());
    p.drawImage(0, 0, editor.tiles.image());
    if (!selection.isEmpty())
        outline(p, QRect(selection.topLeft() * Tile, selection.size() * Tile));
}
void Palette::select(QPoint last) {
    selection = cellRange(origin, last);
    Stamp s{selection.width(), {}};
    for (int y = selection.top(); y <= selection.bottom(); ++y)
        for (int x = selection.left(); x <= selection.right(); ++x)
            s.cells.append(y * Columns + x);
    editor.pick(s);
    update();
}
void Palette::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    origin = {e->pos().x() / Tile, e->pos().y() / Tile};
    select(origin);
}
void Palette::mouseDoubleClickEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    const QPoint clicked(e->pos().x() / Tile, e->pos().y() / Tile);
    for (int id : {32, 34, 36, 38, 56, 61, 63, 96, 101, 103, 117, 119}) {
        QSize size(2, 2);
        if (id < 56)
            size = {2, 3};
        if (id == 56 || id == 96)
            size = {5, 5};
        if (id == 63 || id == 103 || id == 119)
            size = {1, 2};
        QRect object(QPoint(id % Columns, id / Columns), size);
        if (object.contains(clicked)) {
            origin = object.topLeft();
            select(object.bottomRight());
            return;
        }
    }
}
void Palette::mouseMoveEvent(QMouseEvent *e) {
    QPoint last(qBound(0, e->pos().x(), width() - 1) / Tile, qBound(0, e->pos().y(), height() - 1) / Tile);
    if (e->buttons() & Qt::LeftButton) {
        select(last);
        editor.paletteScroll->ensureVisible(e->pos().x(), e->pos().y(), 4, 16);
    } else {
        int id = last.y() * Columns + last.x();
        QString name = "Village";
        int base = Builtins;
        for (const auto &s : editor.project.sheets) {
            if (id >= base)
                name = s.name;
            base += s.image.height() / Tile * Columns;
        }
        editor.hint->setText(
            id == 0 ? "Transparent tile"
                    : QString("%1   •   Tile %2   •   Right-click for tile settings").arg(name).arg(id));
    }
}
Canvas::Canvas(Editor &host) : editor(host) {
    setObjectName("canvas");
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
}
void Canvas::changeScale(int value) {
    const int old = editor.scale;
    auto *view = editor.scroll;
    const auto center = view->viewport()->rect().center();
    const QPoint target = mapFrom(view->viewport(), center) * (double(value) / old);
    editor.scale = value;
    setFixedSize(editor.map().size * value);
    view->horizontalScrollBar()->setValue(target.x() - center.x());
    view->verticalScrollBar()->setValue(target.y() - center.y());
    editor.updateInfo();
    update();
}
void Canvas::reset(bool clearClipboard) {
    preview.reset();
    prefabIndex = -1;
    pickedCell = {-1, -1};
    dragging = placing = sampling = false;
    selection = {};
    if (clearClipboard) {
        clipboard.clear();
        copiedEvent.reset();
    }
    setFixedSize(editor.map().size * editor.scale);
    update();
}
QPoint Canvas::cell(QPoint pos) const {
    return {qBound(0, pos.x(), width() - 1) / editor.scale, qBound(0, pos.y(), height() - 1) / editor.scale};
}
void Canvas::pickLayer(QPoint at) {
    const auto &m = editor.map();
    const auto hidden = editor.hiddenLayers();
    QList<int> stack;
    if (!hidden[TileLayerCount] && (m.events.contains(m.key(at)) ||
                                    (editor.project.startMap == editor.active && editor.project.start == at)))
        stack.append(TileLayerCount);
    // Match the canvas draw order, including tiles drawn above characters.
    for (bool overhead : {true, false})
        for (int i = TileLayerCount - 1; i >= 0; --i) {
            int id = m.tile(i, at);
            if (!hidden[i] && id && editor.project.aboveCharacters.contains(id) == overhead)
                stack.append(i);
        }
    if (stack.isEmpty()) {
        editor.statusBar()->showMessage("No visible tiles or events here.", 1800);
        return;
    }
    int next = pickedCell == at ? (stack.indexOf(editor.mode) + 1) % stack.size() : 0;
    editor.chooseMode(stack[next]);
    pickedCell = at;
}

void Canvas::drawCollisions(QPainter &p, const Map &map, QRect area) {
    p.save();
    const int s = editor.scale;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x) {
            const auto rule = editor.project.collisionAt(map, {x, y});
            if (rule == Collision::Free)
                continue;
            const bool conditional = rule == Collision::ConditionalEvent;
            const QRect cell(x * s, y * s, s, s);
            p.fillRect(cell, conditional ? QColor(255, 169, 16, 134) : QColor(222, 36, 54, 118));
            if (s >= 16) {
                const int pad = s * 3 / 8;
                const QRect mark = cell.adjusted(pad, pad, -pad, -pad);
                p.setPen(QPen(conditional ? QColor("#fff2af") : QColor(255, 242, 234, 215), s == Tile ? 2 : 1,
                              Qt::SolidLine, Qt::RoundCap));
                if (conditional)
                    p.drawEllipse(mark);
                else {
                    p.drawLine(mark.topLeft(), mark.bottomRight());
                    p.drawLine(mark.topRight(), mark.bottomLeft());
                }
            }
        }
    p.restore();
}

void Canvas::paintEvent(QPaintEvent *event) {
    QPainter p(this);
    auto &ed = editor;
    int s = ed.scale;
    const auto &map = preview ? *preview : ed.map();
    QRect area(cell(event->rect().topLeft()), cell(event->rect().bottomRight()));
    const auto hidden = ed.hiddenLayers();
    const bool dim = !ed.editingEvents() && !hidden[ed.mode] && ed.dim->isChecked();
    checks(p, event->rect(), dim);
    ed.tiles.draw(p, map, area, s, Tiles::Pass::All, dim ? ed.mode : -1, hidden);
    if (ed.grid->isChecked() || ed.editingEvents()) {
        p.setPen(QColor(25, 28, 40, ed.editingEvents() ? 110 : 52));
        for (int x = area.left(); x <= area.right(); ++x)
            p.drawLine(x * s, 0, x * s, height());
        for (int y = area.top(); y <= area.bottom(); ++y)
            p.drawLine(0, y * s, width(), y * s);
    }
    if (!hidden[TileLayerCount]) {
        p.save();
        if (dim)
            p.setOpacity(0.46);
        ed.tiles.events(p, map, s, ed.editingEvents(),
                        ed.project.startMap == ed.active ? ed.project.start : QPoint(-1, -1));
        p.restore();
    }
    if (ed.collisions->isChecked())
        drawCollisions(p, map, area);
    if (prefabIndex >= 0) {
        if (map.bounds().contains(cursorCell))
            drawPrefab(p, area);
        return;
    }
    if (!selection.isEmpty()) {
        QRect rect(selection.topLeft() * s, selection.size() * s);
        p.fillRect(rect, QColor(47, 120, 218, 60));
        outline(p, rect);
    }
    const auto blocked = hidden | ed.lockedLayers();
    if (blocked[ed.mode] || !map.bounds().contains(cursorCell) || dragging || sampling)
        return;
    QSize size(1, 1);
    auto ghost = [&](const Stamp &stamp) {
        size = QSize(stamp.width, stamp.height());
        p.setOpacity(ed.collisions->isChecked() ? .24 : .66);
        for (int y = 0; y < stamp.height(); ++y)
            for (int x = 0; x < stamp.width; ++x)
                ed.tiles.drawTile(p, cursorCell + QPoint(x, y), stamp.tile(x, y), s);
        p.setOpacity(1);
    };
    if (placing) {
        for (auto it = clipboard.cbegin(); it != clipboard.cend(); ++it)
            if (!blocked[it.key()])
                ghost(it.value());
    } else if (!ed.editingEvents() && ed.tool == Tool::Pencil)
        ghost(ed.brush);
    outline(p, QRect(cursorCell * s, size * s));
}
void Canvas::copyArea(bool remove) {
    if (remove && editor.protectedLayers()[editor.mode])
        return;
    auto &m = editor.map();
    if (editor.editingEvents()) {
        if (selection.isEmpty() || !m.events.contains(m.key(selection.topLeft())))
            return;
        copiedEvent = m.events.value(m.key(selection.topLeft()));
    } else {
        if (selection.isEmpty())
            return;
        const auto hidden = remove ? editor.protectedLayers() : editor.hiddenLayers();
        clipboard.clear();
        for (int i = 0; i < TileLayerCount; ++i)
            if (!hidden[i])
                clipboard.insert(i, m.sample(i, selection));
    }
    if (remove)
        eraseArea();
}
void Canvas::eraseArea() {
    if (selection.isEmpty() || editor.protectedLayers()[editor.mode])
        return;
    Map m = editor.map();
    if (editor.editingEvents())
        m.events.remove(m.key(selection.topLeft()));
    else {
        const auto hidden = editor.protectedLayers();
        for (int i = 0; i < TileLayerCount; ++i)
            if (!hidden[i])
                m.paint(i, Tool::Rectangle, selection.topLeft(), selection.bottomRight(), {1, {0}});
    }
    editor.commitMap(m, "Delete");
}
void Canvas::pasteArea() {
    if (editor.protectedLayers()[editor.mode])
        return;
    if (editor.editingEvents()) {
        if (!copiedEvent || selection.isEmpty())
            return;
        Map m = editor.map();
        for (auto &c : copiedEvent->commands)
            if (c.type == CommandType::Transfer &&
                (!editor.project.maps.contains(c.value) ||
                 !editor.project.maps.constFind(c.value)->bounds().contains(c.target))) {
                editor.statusBar()->showMessage("The destination no longer exists.", 4000);
                return;
            }
        m.events[m.key(selection.topLeft())] = *copiedEvent;
        editor.commitMap(m, "Paste Event");
    } else if (!clipboard.isEmpty()) {
        reset();
        placing = true;
        setFocus();
        editor.statusBar()->showMessage("Click to place the copied layers. Esc cancels.", 4000);
    }
}
void Canvas::contextMenu(QPoint global) {
    QMenu menu;
    if (editor.editingEvents()) {
        QPoint at = selection.topLeft();
        bool exists = editor.map().events.contains(editor.map().key(at));
        menu.addAction(exists ? "Edit Event…" : "New Event…", [this, at] { editor.editEvent(at); });
        menu.addAction("Set Starting Position", [this, at] {
            Project p = editor.project;
            p.startMap = editor.active;
            p.start = at;
            editor.commit(p, editor.active, "Set Starting Position", false);
        });
        menu.addSeparator();
    }
    if (!editor.editingEvents() && !selection.isEmpty()) {
        menu.addAction(editor.savePrefabAction);
        menu.addSeparator();
    }
    menu.addActions({editor.cut, editor.copy, editor.paste, editor.erase});
    menu.exec(global);
}
void Canvas::mousePressEvent(QMouseEvent *e) {
    setFocus();
    auto &ed = editor;
    if (dragging)
        return;
    origin = previous = cursorCell = cell(e->pos());
    ed.updateInfo();
    if (e->button() == Qt::LeftButton && e->modifiers().testFlag(Qt::AltModifier)) {
        pickLayer(origin);
        return;
    }
    pickedCell = {-1, -1};
    if (prefabIndex >= 0) {
        if (e->button() == Qt::LeftButton)
            placePrefab(origin);
        else {
            reset();
            ed.updateInfo();
        }
        return;
    }
    const auto blocked = ed.protectedLayers();
    if (ed.hiddenLayers()[ed.mode] ||
        (blocked[ed.mode] &&
         (ed.editingEvents() || placing || (ed.tool != Tool::Select && e->button() != Qt::RightButton))))
        return;
    if (placing) {
        if (e->button() == Qt::LeftButton) {
            Map m = ed.map();
            for (auto it = clipboard.cbegin(); it != clipboard.cend(); ++it)
                if (!blocked[it.key()])
                    m.paint(it.key(), Tool::Pencil, origin, origin, it.value());
            ed.commitMap(m, "Paste");
        }
        reset();
        return;
    }
    if (ed.editingEvents()) {
        selection = QRect(origin, QSize(1, 1));
        update();
        if (e->button() == Qt::RightButton)
            contextMenu(e->globalPosition().toPoint());
        else
            dragging = ed.map().events.contains(ed.map().key(origin));
        return;
    }
    if (e->button() == Qt::RightButton && ed.tool == Tool::Select) {
        contextMenu(e->globalPosition().toPoint());
        return;
    }
    if (e->button() != Qt::LeftButton && e->button() != Qt::RightButton)
        return;
    sampling = e->button() == Qt::RightButton;
    dragging = true;
    applyDrag(origin);
}
void Canvas::applyDrag(QPoint pos) {
    auto &ed = editor;
    if (ed.editingEvents())
        selection = QRect(pos, QSize(1, 1));
    else if (sampling || ed.tool == Tool::Select)
        selection = cellRange(origin, pos);
    else if (ed.tool == Tool::Pencil || ed.tool == Tool::Eraser) {
        if (!preview)
            preview = ed.map();
        preview->paint(ed.mode, ed.tool, previous, pos, ed.brush);
    } else {
        preview = ed.map();
        preview->paint(ed.mode, ed.tool, origin, ed.tool == Tool::Fill ? origin : pos, ed.brush);
    }
    previous = pos;
    update();
}
void Canvas::mouseMoveEvent(QMouseEvent *e) {
    auto pos = cell(e->pos());
    if (cursorCell == pos)
        return;
    cursorCell = pos;
    if (dragging) {
        applyDrag(pos);
        editor.scroll->ensureVisible(e->pos().x(), e->pos().y(), 16, 16);
    }
    editor.updateInfo();
    update();
}
void Canvas::mouseReleaseEvent(QMouseEvent *e) {
    if (!dragging)
        return;
    auto &ed = editor;
    cursorCell = cell(e->pos());
    if (cursorCell != previous)
        applyDrag(cursorCell);
    dragging = false;
    if (ed.editingEvents()) {
        Map m = ed.map();
        if (origin != cursorCell && !m.events.contains(m.key(cursorCell))) {
            m.events.insert(m.key(cursorCell), m.events.take(m.key(origin)));
            ed.commitMap(m, "Move Event");
        }
    } else if (sampling) {
        auto brush = ed.map().sample(ed.mode, selection);
        ed.palette->selection = {};
        ed.palette->update();
        ed.pick(brush);
        selection = {};
    } else if (preview) {
        Map edited = *preview;
        preview.reset();
        ed.commitMap(edited, "Draw");
    }
    sampling = false;
    update();
}
void Canvas::mouseDoubleClickEvent(QMouseEvent *e) {
    if (prefabIndex >= 0 || e->modifiers().testFlag(Qt::AltModifier)) {
        mousePressEvent(e);
        return;
    }
    if (editor.editingEvents() && !editor.protectedLayers()[editor.mode] && e->button() == Qt::LeftButton) {
        dragging = false;
        editor.editEvent(cell(e->pos()));
    } else
        mousePressEvent(e);
}
void Canvas::keyPressEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Escape) {
        reset();
        editor.updateInfo();
    } else if (editor.editingEvents() && !selection.isEmpty() &&
               (e->key() == Qt::Key_Enter || e->key() == Qt::Key_Return))
        editor.editEvent(selection.topLeft());
    else
        QWidget::keyPressEvent(e);
}
void Canvas::leaveEvent(QEvent *) {
    if (!dragging) {
        cursorCell = {-1, -1};
        editor.updateInfo();
        update();
    }
}
} // namespace rpg
