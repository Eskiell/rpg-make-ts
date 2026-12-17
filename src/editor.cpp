#include "editor.h"
#include "dialogs.h"
#include "online.h"
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QScreen>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>

namespace rpg {
namespace {
struct Revision : QUndoCommand {
    std::function<void(bool)> apply;
    Revision(QString title, std::function<void(bool)> apply) : QUndoCommand(title), apply(std::move(apply)) {}
    void redo() override { apply(true); }
    void undo() override { apply(false); }
};
const QString filter = "RPG Make TS projects (*.rpgw)";
} // namespace
Editor::Editor() {
    setWindowIcon(icon("project"));
    setMinimumSize(825, 560);
    resize(QSize(1430, 902).boundedTo(screen()->availableSize() - QSize(40, 66)));
    history.setUndoLimit(64);
    auto *side = new QSplitter(Qt::Vertical);
    side->setChildrenCollapsible(false);
    side->setHandleWidth(5);
    paletteScroll = new QScrollArea;
    paletteScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    paletteScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    paletteScroll->setFixedWidth(Columns * Tile + paletteScroll->verticalScrollBar()->sizeHint().width() +
                                 2 * paletteScroll->frameWidth());
    paletteScroll->setWidget(palette = new Palette(*this));
    paletteScroll->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    side->addWidget(paletteScroll);
    tree = new QTreeWidget;
    tree->setObjectName("mapTree");
    tree->setHeaderHidden(true);
    tree->setIndentation(18);
    tree->setMinimumHeight(112);
    tree->setExpandsOnDoubleClick(false);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tree, &QTreeWidget::customContextMenuRequested, this, &Editor::treeMenu);
    connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        int id = item->data(0, Qt::UserRole).toInt();
        if (id)
            mapDialog(id, 0);
        else
            tree->expandAll();
    });
    connect(tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        int id = item ? item->data(0, Qt::UserRole).toInt() : 0;
        if (id && id != active)
            switchMap(id);
    });
    side->addWidget(tree);
    side->setSizes({580, 200});
    auto *middle = new QWidget;
    auto *layout = new QGridLayout(middle);
    layout->setContentsMargins(3, 2, 3, 0);
    layout->setSpacing(4);
    layout->addWidget(side, 1, 0);
    side->setFixedWidth(paletteScroll->width());
    scroll = new QScrollArea;
    scroll->setObjectName("workspace");
    scroll->setWidget(canvas = new Canvas(*this));
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    layout->addWidget(scroll, 1, 1);
    layout->setColumnStretch(1, 1);
    layout->setRowStretch(1, 1);
    setCentralWidget(middle);
    statusBar()->addWidget(hint = new QLabel, 1);
    statusBar()->addPermanentWidget(mapInfo = new QLabel);
    statusBar()->addPermanentWidget(modeInfo = new QLabel);
    statusBar()->addPermanentWidget(location = new QLabel);
    mapInfo->setTextFormat(Qt::PlainText);
    hint->setTextFormat(Qt::PlainText);
    mapInfo->setMinimumWidth(210);
    modeInfo->setMinimumWidth(118);
    location->setFixedWidth(90);
    createActions();
    createLayerBar(layout);
    connect(&history, &QUndoStack::cleanChanged, this, [this](bool clean) { setWindowModified(!clean); });
    refresh(true);
}
void Editor::createActions() {
    menuBar()->setNativeMenuBar(false);
    auto *bar = addToolBar("Main");
    bar->setMovable(false);
    bar->setIconSize({24, 24});
    auto action = [&](QMenu *menu, QString label, QString art, QKeySequence key, auto handler,
                      bool onToolbar = true) {
        auto *a = menu->addAction(art.isEmpty() ? QIcon() : icon(art), label);
        a->setMenuRole(QAction::NoRole);
        if (!key.isEmpty())
            a->setShortcut(key);
        a->setToolTip(label.remove('&') +
                      (key.isEmpty() ? QString() : " (" + key.toString(QKeySequence::NativeText) + ")"));
        a->setStatusTip(a->toolTip());
        connect(a, &QAction::triggered, this, handler);
        if (onToolbar && !art.isEmpty())
            bar->addAction(a);
        return a;
    };
    auto *f = menuBar()->addMenu("&File");
    action(f, "New Project…", "new", QKeySequence::New, [this] {
        if (!canDiscard())
            return;
        bool ok = false;
        QString title =
            QInputDialog::getText(this, "New Project", "Game title", QLineEdit::Normal, "New Adventure", &ok)
                .trimmed();
        if (ok && !title.isEmpty()) {
            Project p;
            p.title = title;
            load(p, {});
            history.resetClean();
        }
    });
    action(f, "Open Project…", "open", QKeySequence::Open, [this] {
        auto path = QFileDialog::getOpenFileName(this, "Open Project", {}, filter);
        if (!path.isEmpty() && canDiscard())
            open(path);
    });
    action(f, "Save Project", "save", QKeySequence::Save, [this] { save(); });
    action(f, "Save Project As…", "", QKeySequence::SaveAs, [this] { save(true); });
    action(f, "Export Map as PNG…", "", {}, [this] { exportImage(); });
    action(f, "Create Game Folder…", "", {}, [this] {
        auto path = QFileDialog::getSaveFileName(this, "Choose a new game folder", "My Game");
        if (path.isEmpty())
            return;
        QString error;
        if (!packageGame(project, path, error))
            QMessageBox::warning(this, "Create Game Folder", error);
        else
            QMessageBox::information(this, "Game Created",
                                     "Open RPGPlayer in the game folder. Keep Game.rpgw next to the player.");
    });
    f->addSeparator();
    action(f, "Open Sample Project", "", {}, [this] {
        if (canDiscard())
            load(Project::sample(), {});
    });
    f->addSeparator();
    action(f, "Exit", "", QKeySequence::Quit, [this] { close(); });
    auto *edit = menuBar()->addMenu("&Edit");
    bar->addSeparator();
    cut = action(edit, "Cut", "cut", QKeySequence::Cut, [this] { canvas->copyArea(true); });
    copy = action(edit, "Copy", "copy", QKeySequence::Copy, [this] { canvas->copyArea(false); });
    paste = action(edit, "Paste", "paste", QKeySequence::Paste, [this] { canvas->pasteArea(); });
    erase = action(edit, "Delete", "delete", QKeySequence::Delete, [this] { canvas->eraseArea(); });
    erase->setShortcuts({QKeySequence(Qt::Key_Delete), QKeySequence(Qt::Key_Backspace)});
    edit->addSeparator();
    bar->addSeparator();
    for (bool undo : {true, false}) {
        auto *a = undo ? history.createUndoAction(this) : history.createRedoAction(this);
        a->setIcon(icon(undo ? "undo" : "redo"));
        a->setShortcuts(undo ? QKeySequence::Undo : QKeySequence::Redo);
        edit->addAction(a);
        bar->addAction(a);
    }
    edit->addSeparator();
    action(edit, "New Map…", "", Qt::Key_Insert, [this] { mapDialog(0, active); });
    action(edit, "Map Properties…", "", Qt::Key_Space, [this] { mapDialog(active, 0); });
    action(edit, "Delete Map…", "", {}, [this] { removeMap(active); });
    auto *v = menuBar()->addMenu("&View");
    grid = action(v, "Show Grid", "", Qt::Key_G, [this] { canvas->update(); });
    dim = action(v, "Dim Other Layers", "", Qt::Key_D, [this] { canvas->update(); });
    hideHigher = action(v, "Hide Higher Layers", "", Qt::Key_H, [this] {
        updateLayerBar();
        canvas->update();
    });
    action(v, "Show All Layers", "", {}, [this] {
        soloLayer = -1;
        layerStates[active].hidden.reset();
        hideHigher->setChecked(false);
        updateInfo();
        canvas->update();
    });
    for (auto a : {grid, dim, hideHigher})
        a->setCheckable(true);
    grid->setChecked(true);
    dim->setChecked(true);
    auto *modeMenu = menuBar()->addMenu("&Mode");
    auto *layers = new QActionGroup(this);
    auto addMode = [&](QString label, QString art, QKeySequence key) {
        const int index = modes.size();
        auto *a = action(modeMenu, label, art, key, [this, index] { chooseMode(index); }, false);
        a->setCheckable(true);
        layers->addAction(a);
        modes.append(a);
    };
    const std::array<QKeySequence, TileLayerCount> layerKeys{Qt::Key_F5, Qt::Key_F6, Qt::Key_F7,
                                                             Qt::SHIFT | Qt::Key_F5, Qt::SHIFT | Qt::Key_F6};
    for (int i = 0; i < TileLayerCount; ++i)
        addMode(QString("Layer %1").arg(i + 1), "layer" + QString::number(i), layerKeys[i]);
    addMode("Events", "events", Qt::Key_F8);
    modes[0]->setChecked(true);
    modeMenu->addSeparator();
    renameAction = action(modeMenu, "Rename Layer…", "", Qt::Key_F2, [this] { renameLayer(mode); });
    auto *draw = menuBar()->addMenu("&Draw");
    bar->addSeparator();
    auto *pens = new QActionGroup(this);
    QStringList names = {"Pencil", "Rectangle", "Ellipse", "Flood Fill", "Select", "Eraser"};
    for (int i = 0; i < names.size(); ++i) {
        auto *a = action(draw, names[i], names[i], QKeySequence(QString("PROFSM").mid(i, 1)),
                         [this, i] { chooseTool(Tool(i)); });
        a->setCheckable(true);
        pens->addAction(a);
        tools.append(a);
    }
    tools[0]->setChecked(true);
    bar->addSeparator();
    collisions = action(v, "Collisions", "collisions", Qt::Key_C, [this] {
        updateInfo();
        canvas->update();
    });
    collisions->setCheckable(true);
    collisions->setToolTip("Show collisions (C) — red blocks movement, amber depends on a switch");
    collisions->setStatusTip(collisions->toolTip());
    auto *prefabs = menuBar()->addMenu("Pre&fabs");
    savePrefabAction = action(prefabs, "Save Selection as Prefab…", "", Qt::CTRL | Qt::SHIFT | Qt::Key_P,
                              [this] { savePrefab(); });
    auto *library = action(prefabs, "Prefab Library…", "prefabs", Qt::Key_B, [this] { openPrefabs(); });
    for (auto *a : {collisions, library})
        if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(a)))
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    auto *zoom = menuBar()->addMenu("&Scale");
    bar->addSeparator();
    auto *scales = new QActionGroup(this);
    for (int n : {1, 2, 4}) {
        QString label = "1/" + QString::number(n);
        auto *a = action(zoom, label, label, QKeySequence(Qt::Key_0 + n),
                         [this, n] { canvas->changeScale(Tile / n); });
        a->setCheckable(true);
        scales->addAction(a);
        if (n == 1)
            a->setChecked(true);
    }
    auto *utilities = menuBar()->addMenu("&Tools");
    bar->addSeparator();
    action(utilities, "Database…", "db", Qt::Key_F9, [this] { openDatabase(); });
    action(utilities, "Material Manager…", "resources", Qt::Key_F10, [this] {
        Project p = project;
        if (resourcesDialog(this, p))
            commit(p, active, "Import Tilesets");
    });
    action(utilities, "Script Editor…", "scripts", Qt::Key_F11, [this] { openScripts(); });
    auto *game = menuBar()->addMenu("&Game");
    bar->addSeparator();
    action(game, "Playtest", "play", Qt::Key_F12, [this] { testGame(); });
    auto *online = action(game, "Multiplayer…", "online", Qt::SHIFT | Qt::Key_F12,
                          [this] { multiplayerDialog(this, project); });
    if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(online)))
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    onlineMenu = action(game, "Multiplayer Menu in Exported Game", "", {}, [this](bool enabled) {
        auto next = project;
        next.multiplayerMenu = enabled;
        commit(next, active, "Multiplayer Menu", false);
    });
    onlineMenu->setCheckable(true);
    action(game, "Change Title…", "", {}, [this] {
        bool ok = false;
        QString name =
            QInputDialog::getText(this, "Game", "Game title", QLineEdit::Normal, project.title, &ok)
                .trimmed();
        if (ok && !name.isEmpty() && name != project.title) {
            Project p = project;
            p.title = name;
            commit(p, active, "Change Title");
        }
    });
    auto *help = menuBar()->addMenu("&Help");
    action(help, "Getting Started", "", Qt::Key_F1, [this] {
        QMessageBox::information(
            this, "RPG Make TS",
            "Drag over the tile palette to pick a block. Right-drag on the map to sample tiles. Double-click "
            "a house or tree to select the whole object. The top-left tile erases.\n\n"
            "Hover over the map to see tile IDs and event previews. Double-click a layer or press F2 to name "
            "it.\n"
            "Click an eye to hide or show a layer. View → Show All Layers restores the map.\n"
            "Click a padlock to protect a layer. Alt/Option-click an eye to isolate or restore.\n"
            "Alt/Option-click a cell to cycle through its visible layers. C shows collisions.\n"
            "Select an area with S, then use Prefabs → Save Selection as Prefab. B opens the library.\n"
            "D   Dim other layers     H   Hide higher layers\n"
            "F5, F6, F7   Edit layers 1–3\nShift+F5, Shift+F6   Edit layers 4–5\n"
            "F8   Edit events. Double-click a cell or right-click for a starting "
            "position.\n"
            "F9   Edit passage and draw order in Tilesets. Right-click a palette tile for quick access.\n"
            "F10   Manage PNG tilesets\nF11   Edit TypeScript "
            "scripts\nF12   Playtest     Shift+F12   Multiplayer\n\n"
            "Right-click the map tree to add a map. Double-click a map to change its size, fog, "
            "particles or entry transition.\n\n"
            "Play with arrow keys, Space or Enter to interact, I for inventory and Esc to return.");
    });
    action(help, "About RPG Make TS", "", {}, [this] {
        QMessageBox::about(
            this, "About RPG Make TS",
            "RPG Make TS 0.14.0\nC++ and Qt editor with TypeScript game scripts.\nProject format: .rpgw");
    });
}
void Editor::chooseMode(int index) {
    if (index != soloLayer)
        soloLayer = -1;
    mode = index;
    modes[mode]->setChecked(true);
    canvas->reset();
    updateInfo();
}
void Editor::chooseTool(Tool next) {
    tool = next;
    tools[int(tool)]->setChecked(true);
    if (editingEvents())
        chooseMode(0);
    canvas->reset();
    updateInfo();
}
void Editor::pick(Stamp stamp) {
    brush = std::move(stamp);
    if (tool == Tool::Eraser || tool == Tool::Select || editingEvents())
        chooseTool(Tool::Pencil);
    canvas->reset();
    updateInfo();
}
void Editor::updateInfo() {
    auto &m = map();
    updateLayerBar();
    mapInfo->setText(QString("%1: %2  (%3 × %4)")
                         .arg(active, 3, 10, QChar('0'))
                         .arg(mapInfo->fontMetrics().elidedText(m.name, Qt::ElideRight, 180))
                         .arg(m.size.width())
                         .arg(m.size.height()));
    modeInfo->setText(modes[mode]->text() + QString("    %1%").arg(100 * scale / Tile));
    auto cell = canvas->cursorCell;
    location->setText(
        m.bounds().contains(cell)
            ? QString("%1, %2").arg(cell.x(), 3, 10, QChar('0')).arg(cell.y(), 3, 10, QChar('0'))
            : "");
    if (const auto message = canvas->prefabHint(); !message.isEmpty())
        hint->setText(message);
    else if (hiddenLayers()[mode])
        hint->setText("This layer is hidden. Click its eye to edit it.");
    else if (lockedLayers()[mode])
        hint->setText("Layer locked. Click the padlock to edit it.");
    else if (collisions->isChecked()) {
        QString message = "Red blocks movement. Amber depends on a switch.";
        if (m.bounds().contains(cell))
            switch (project.collisionAt(m, cell)) {
            case Collision::Free:
                message = "Walkable";
                break;
            case Collision::Terrain:
                message = "Blocked by tile passage or missing ground";
                break;
            case Collision::SolidEvent:
                message = "Blocked by solid event";
                break;
            case Collision::ConditionalEvent:
                message = "Solid when its event switch is on";
                break;
            }
        hint->setText("Collisions (C)    •    " + message);
    } else if (soloLayer >= 0)
        hint->setText("Isolated layer. Alt/Option-click its eye to restore the previous view.");
    else if (tool == Tool::Select && !editingEvents())
        hint->setText(
            "Select an area and right-click to save a prefab. Locked and hidden layers are protected.");
    else if (editingEvents())
        hint->setText("Double-click to edit an event. Right-click to set the starting position.");
    else
        hint->setText(QString("%1    •    %2 × %3    •    Right-drag to sample tiles")
                          .arg(tools[int(tool)]->text())
                          .arg(brush.width)
                          .arg(brush.height()));
}
void Editor::switchMap(int id) {
    soloLayer = -1;
    active = id;
    updateTileCounts();
    canvas->reset();
    scroll->horizontalScrollBar()->setValue(0);
    scroll->verticalScrollBar()->setValue(0);
    updateInfo();
}
void Editor::refresh(bool rebuild) {
    onlineMenu->setChecked(project.multiplayerMenu);
    updateTileCounts();
    if (rebuild) {
        setWindowTitle(project.title + "[*] — RPG Make TS");
        tiles = Tiles(project);
        palette->setFixedSize(tiles.image().size());
        if (std::any_of(brush.cells.cbegin(), brush.cells.cend(),
                        [this](int id) { return id >= project.passage.size(); })) {
            brush = {};
            palette->selection = {1, 0, 1, 1};
        }
        palette->update();
        QSignalBlocker block(tree);
        tree->clear();
        auto root = new QTreeWidgetItem(tree, {project.title});
        root->setIcon(0, icon("project"));
        std::function<void(QTreeWidgetItem *, int)> populate = [&](auto *parent, int pid) {
            for (auto it = project.maps.cbegin(); it != project.maps.cend(); ++it) {
                if (it->parent != pid)
                    continue;
                auto item = new QTreeWidgetItem(parent, {it->name});
                item->setData(0, Qt::UserRole, it.key());
                item->setIcon(0, icon("map"));
                if (it.key() == active)
                    tree->setCurrentItem(item);
                populate(item, it.key());
            }
        };
        populate(root, 0);
        tree->expandAll();
    }
    canvas->reset();
    updateInfo();
}
void Editor::commit(Project next, int id, const QString &label, bool rebuild) {
    auto previous = project;
    int old = active;
    history.push(new Revision(label, [this, previous, next, old, id, rebuild](bool redo) {
        int target = redo ? id : old;
        bool sheetsChanged = project.passage.size() != (redo ? next : previous).passage.size();
        project = redo ? next : previous;
        layerStates.removeIf([this](auto it) { return !project.maps.contains(it.key()); });
        bool switched = active != target;
        if (switched)
            soloLayer = -1;
        active = target;
        if (sheetsChanged)
            canvas->reset(true);
        refresh(rebuild || switched);
    }));
}
void Editor::commitMap(const Map &next, const QString &label) {
    if (next == map())
        return;
    Project p = project;
    p.maps[active] = next;
    commit(p, active, label, false);
}
void Editor::treeMenu(QPoint point) {
    auto *item = tree->itemAt(point);
    int id = item ? item->data(0, Qt::UserRole).toInt() : 0;
    QMenu menu;
    menu.addAction("New Map…", [this, id] { mapDialog(0, id); });
    if (id) {
        menu.addAction("Map Properties…", [this, id] { mapDialog(id, 0); });
        menu.addAction("Duplicate Map", [this, id] {
            Project p = project;
            if (p.maps.size() >= MaxMaps)
                return;
            int key = 1;
            while (p.maps.contains(key))
                ++key;
            auto m = p.maps.value(id);
            m.name += " Copy";
            p.maps.insert(key, m);
            commit(p, key, "Duplicate Map");
        });
        menu.addAction("Delete Map…", [this, id] { removeMap(id); });
    }
    menu.exec(tree->viewport()->mapToGlobal(point));
}
void Editor::mapDialog(int id, int parent) {
    if (!id && project.maps.size() >= MaxMaps) {
        QMessageBox::warning(this, "Maps", "Map limit reached.");
        return;
    }
    int key = id;
    if (!key) {
        key = 1;
        while (project.maps.contains(key))
            ++key;
    }
    Map m = id ? project.maps.value(id) : Map(QString("Map%1").arg(key, 3, 10, QChar('0')));
    if (!id)
        m.parent = parent;
    QDialog dlg(this);
    dlg.setWindowTitle(id ? "Map Properties" : "New Map");
    auto *outer = new QVBoxLayout(&dlg);
    auto *body = new QHBoxLayout;
    outer->addLayout(body);
    auto *layout = new QFormLayout;
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    body->addLayout(layout);
    QLineEdit name(m.name);
    QComboBox parents;
    parents.addItem(project.title, 0);
    for (auto it = project.maps.cbegin(); it != project.maps.cend(); ++it) {
        int ancestor = it.key();
        while (ancestor && ancestor != key)
            ancestor = project.maps.constFind(ancestor)->parent;
        if (!ancestor)
            parents.addItem(it->name, it.key());
    }
    parents.setCurrentIndex(parents.findData(m.parent));
    QSpinBox w, h;
    for (auto *spin : {&w, &h})
        spin->setRange(1, MaxExtent);
    w.setValue(m.size.width());
    h.setValue(m.size.height());
    layout->addRow("Name", &name);
    layout->addRow("Parent", &parents);
    auto *dimensions = new QHBoxLayout;
    dimensions->addWidget(&w);
    dimensions->addWidget(new QLabel("×"));
    dimensions->addWidget(&h);
    layout->addRow("Map size", dimensions);
    addMapEffects(layout, body, m, tiles, project, key);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(&buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    outer->addWidget(&buttons);
    while (dlg.exec() == QDialog::Accepted) {
        QSize size(w.value(), h.value());
        if (name.text().trimmed().isEmpty() || project.references(key, size)) {
            QMessageBox::warning(this, "Map Properties",
                                 "Enter a name and keep the player start and all map or prefab transfer "
                                 "destinations inside the map.");
            continue;
        }
        if ((size.width() < m.size.width() || size.height() < m.size.height()) &&
            QMessageBox::question(this, "Resize Map", "Crop all tiles and events outside the new bounds?") !=
                QMessageBox::Yes)
            continue;
        m.name = name.text().trimmed();
        m.parent = parents.currentData().toInt();
        if (size != m.size)
            m.resize(size);
        Project p = project;
        p.maps[key] = m;
        commit(p, key, id ? "Map Properties" : "New Map");
        break;
    }
}
void Editor::removeMap(int id) {
    if (project.references(id)) {
        QMessageBox::warning(
            this, "Delete Map",
            "Move the player start and remove map or prefab transfers to this map before deleting it.");
        return;
    }
    if (QMessageBox::question(this, "Delete Map",
                              "Delete “" + project.maps.value(id).name + "” and its events?") !=
        QMessageBox::Yes)
        return;
    Project p = project;
    int parent = p.maps.take(id).parent;
    for (auto &m : p.maps)
        if (m.parent == id)
            m.parent = parent;
    commit(p, parent ? parent : p.startMap, "Delete Map");
}
void Editor::editEvent(QPoint pos) {
    if (protectedLayers()[TileLayerCount])
        return;
    Map m = map();
    int cell = m.key(pos);
    Event e = m.events.value(cell);
    if (e.name.isEmpty())
        e.name = QString("EV%1").arg(m.events.size() + 1, 3, 10, QChar('0'));
    if (eventDialog(this, project, active, e)) {
        m.events[cell] = e;
        commitMap(m, "Edit Event");
    }
}
void Editor::load(Project next, QString path) {
    layerStates.clear();
    soloLayer = -1;
    project = std::move(next);
    file = path;
    active = project.startMap;
    history.clear();
    setWindowModified(false);
    canvas->reset(true);
    brush = {};
    palette->selection = {1, 0, 1, 1};
    chooseMode(0);
    chooseTool(Tool::Pencil);
    refresh(true);
    scroll->ensureVisible((project.start.x() + .5) * scale, (project.start.y() + .5) * scale);
}
bool Editor::open(const QString &path) {
    QString error;
    auto result = loadProject(path, error);
    if (!result) {
        QMessageBox::warning(this, "Open Project", error);
        return false;
    }
    load(std::move(*result), path);
    return true;
}
void Editor::openDatabase(QRect tilesetSelection) {
    Project p = project;
    if (databaseDialog(this, p, tiles, tilesetSelection))
        commit(p, active, "Database");
}
void Editor::openScripts() {
    editScripts(this, project, [this](QList<Script> scripts) {
        if (scripts == project.scripts)
            return;
        Project next = project;
        next.scripts = std::move(scripts);
        commit(std::move(next), active, "Edit Scripts", false);
    });
}
bool Editor::save(bool as) {
    QString path = file;
    if (path.isEmpty() || as) {
        path = QFileDialog::getSaveFileName(this, "Save Project",
                                            file.isEmpty() ? project.title + ".rpgw" : file, filter);
        if (path.isEmpty())
            return false;
        if (!path.endsWith(".rpgw", Qt::CaseInsensitive))
            path += ".rpgw";
    }
    QString error;
    if (!saveProject(project, path, error)) {
        QMessageBox::warning(this, "Save Project", error);
        return false;
    }
    file = path;
    history.setClean();
    statusBar()->showMessage("Project saved.", 2500);
    return true;
}
bool Editor::canDiscard() {
    if (history.isClean())
        return true;
    auto button = QMessageBox::question(this, "Save Changes", "Save changes to “" + project.title + "”?",
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                        QMessageBox::Save);
    return button == QMessageBox::Discard || (button == QMessageBox::Save && save());
}
void Editor::closeEvent(QCloseEvent *e) {
    if (canDiscard())
        e->accept();
    else
        e->ignore();
}
void Editor::exportImage() {
    auto path = QFileDialog::getSaveFileName(this, "Export Map", map().name + ".png", "PNG images (*.png)");
    if (path.isEmpty())
        return;
    if (!path.endsWith(".png", Qt::CaseInsensitive))
        path += ".png";
    QImage img(map().size * Tile, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    tiles.draw(p, map(), map().bounds(), Tile);
    p.end();
    if (!img.save(path, "PNG"))
        QMessageBox::warning(this, "Export Map", "Could not write the image.");
}
void Editor::testGame() {
    if (auto error = checkProjectScripts(project)) {
        QMessageBox::warning(this, "TypeScript", error.describe(project.scripts));
        return;
    }
    playtest(this, project);
}
} // namespace rpg
