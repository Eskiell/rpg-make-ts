#include "dialogs.h"
#include <QtWidgets>

namespace rpg {
namespace {
QDialogButtonBox *buttons(QDialog &dlg, QBoxLayout *layout) {
    auto box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(box);
    return box;
}
QSpinBox *numberBox(int value, int low = 0, int high = 9999) {
    auto *spin = new QSpinBox;
    spin->setRange(low, high);
    spin->setValue(value);
    return spin;
}
QComboBox *graphics(int value, bool actor = false) {
    auto *combo = new QComboBox;
    QStringList labels = {"None", "Villager", "Adventurer", "Herbalist", "Chest", "Sign", "Slime"};
    for (int i = actor ? 1 : 0; i <= (actor ? 3 : 6); ++i)
        combo->addItem(QIcon(QPixmap::fromImage(sprite(i))), labels[i], i);
    combo->setIconSize({32, 32});
    combo->setCurrentIndex(combo->findData(value));
    return combo;
}
QString describe(const Project &p, const Command &c) {
    switch (c.type) {
    case CommandType::Message:
        return "Show Text   " + c.text.simplified();
    case CommandType::Transfer:
        return QString("Transfer Player   %1  (%2, %3)")
            .arg(p.maps.value(c.value).name)
            .arg(c.target.x())
            .arg(c.target.y());
    case CommandType::Switch:
        return QString("Control Switch   [%1] = %2").arg(c.value).arg(c.enabled ? "ON" : "OFF");
    case CommandType::Item:
        return "Give Item   " + p.items[c.value].name;
    case CommandType::Battle:
        return "Battle Processing   " + p.enemies[c.value].name +
               (c.enabled ? "   (shared online)" : "   (solo)");
    case CommandType::Recover:
        return "Recover All";
    case CommandType::Script:
        return "Script   " + c.text.simplified();
    }
    return {};
}
bool commandDialog(QWidget *parent, const Project &p, int map, Command &c) {
    QDialog dlg(parent);
    dlg.setWindowTitle("Event Command");
    dlg.setMinimumWidth(425);
    auto *layout = new QVBoxLayout(&dlg);
    auto *type = new QComboBox;
    type->addItems({"Show Text", "Transfer Player", "Control Switch", "Give Item", "Battle Processing",
                    "Recover All", "Script"});
    layout->addWidget(type);
    auto *pages = new QStackedWidget;
    layout->addWidget(pages);
    auto *message = new QPlainTextEdit(c.text);
    message->setPlaceholderText("Enter dialogue here…");
    pages->addWidget(message);
    auto formPage = [&] {
        auto *page = new QWidget;
        pages->addWidget(page);
        return new QFormLayout(page);
    };
    auto *destination = formPage();
    auto *maps = new QComboBox;
    for (auto it = p.maps.cbegin(); it != p.maps.cend(); ++it)
        maps->addItem(it->name, it.key());
    auto *x = numberBox(0), *y = numberBox(0);
    destination->addRow("Map", maps);
    destination->addRow("X", x);
    destination->addRow("Y", y);
    auto ranges = [&] {
        auto size = p.maps.constFind(maps->currentData().toInt())->size;
        x->setMaximum(size.width() - 1);
        y->setMaximum(size.height() - 1);
    };
    QObject::connect(maps, &QComboBox::currentIndexChanged, &dlg, ranges);
    maps->setCurrentIndex(maps->findData(c.type == CommandType::Transfer ? c.value : map));
    ranges();
    x->setValue(c.target.x());
    y->setValue(c.target.y());
    auto *switches = formPage();
    auto *index = numberBox(c.type == CommandType::Switch ? c.value : 1, 1, 99);
    auto *on = new QCheckBox("ON");
    on->setChecked(c.enabled);
    switches->addRow("Switch", index);
    switches->addRow("Operation", on);
    auto *items = new QComboBox;
    for (auto &i : p.items)
        items->addItem(i.name);
    formPage()->addRow("Item", items);
    if (c.type == CommandType::Item)
        items->setCurrentIndex(c.value);
    auto *enemies = new QComboBox;
    for (auto &e : p.enemies)
        enemies->addItem(e.name);
    auto *battle = formPage();
    battle->addRow("Enemy", enemies);
    auto *shared = new QCheckBox("Allow other players to join this battle");
    shared->setObjectName("sharedBattle");
    shared->setChecked(c.type != CommandType::Battle || c.enabled);
    shared->setToolTip("Players who trigger the same event online fight one enemy together. "
                       "Each keeps their own HP, inventory and reward.");
    battle->addRow("Multiplayer", shared);
    if (c.type == CommandType::Battle)
        enemies->setCurrentIndex(c.value);
    pages->addWidget(new QLabel("Restore the hero to full HP."));
    auto *script = tsEdit(pages);
    script->setPlaceholderText("message(\"Hello!\");");
    if (c.type == CommandType::Script) {
        script->setPlainText(c.text);
        message->clear();
    }
    auto *scriptPage = new QWidget;
    auto *scriptLayout = new QVBoxLayout(scriptPage);
    scriptLayout->setContentsMargins(0, 0, 0, 0);
    scriptLayout->addWidget(new QLabel("TypeScript event code"));
    scriptLayout->addWidget(script);
    auto *check = new QPushButton("Check Types");
    check->setAutoDefault(false);
    auto *status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    auto *bar = new QHBoxLayout;
    bar->addWidget(status, 1);
    bar->addWidget(check);
    scriptLayout->addLayout(bar);
    QObject::connect(script, &QPlainTextEdit::textChanged, status, &QLabel::clear);
    QObject::connect(check, &QPushButton::clicked, &dlg, [script, status, &p] {
        auto error = checkEventScript(p.scripts, script->toPlainText());
        if (error && error.section >= 0) {
            status->setText(error.describe(p.scripts));
        } else if (error) {
            status->setText(QString("Line %1   %2").arg(error.line).arg(error.message));
            auto block = script->document()->findBlockByNumber(qMin(error.line, script->blockCount()) - 1);
            script->setTextCursor(QTextCursor(block));
            script->setFocus();
        } else
            status->setText("TypeScript OK");
    });
    pages->addWidget(scriptPage);
    QObject::connect(type, &QComboBox::currentIndexChanged, pages, &QStackedWidget::setCurrentIndex);
    type->setCurrentIndex(int(c.type));
    buttons(dlg, layout);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    c = {};
    c.type = CommandType(type->currentIndex());
    switch (c.type) {
    case CommandType::Message:
        c.text = message->toPlainText();
        break;
    case CommandType::Transfer:
        c.value = maps->currentData().toInt();
        c.target = {x->value(), y->value()};
        break;
    case CommandType::Switch:
        c.value = index->value();
        c.enabled = on->isChecked();
        break;
    case CommandType::Item:
        c.value = items->currentIndex();
        break;
    case CommandType::Battle:
        c.value = enemies->currentIndex();
        c.enabled = shared->isChecked();
        break;
    case CommandType::Recover:
        break;
    case CommandType::Script:
        c.text = script->toPlainText();
        break;
    }
    return true;
}
} // namespace
bool eventDialog(QWidget *parent, const Project &project, int map, Event &e) {
    QDialog dlg(parent);
    dlg.setWindowTitle("Event Editor");
    dlg.resize(770, 430);
    auto *layout = new QVBoxLayout(&dlg);
    auto *name = new QLineEdit(e.name);
    auto *header = new QFormLayout;
    header->addRow("Name", name);
    layout->addLayout(header);
    auto *panels = new QHBoxLayout;
    layout->addLayout(panels, 1);
    auto *settings = new QGroupBox("Event");
    auto *props = new QFormLayout(settings);
    auto *graphic = graphics(e.graphic);
    auto *trigger = new QComboBox;
    trigger->addItems({"Action Button", "Player Touch"});
    trigger->setCurrentIndex(e.touch);
    auto *solid = new QCheckBox("Block movement");
    solid->setChecked(e.solid);
    auto *once = new QCheckBox("Run once");
    once->setChecked(e.once);
    auto *condition = numberBox(e.condition, 0, 99);
    condition->setSpecialValueText("None");
    props->addRow("Graphic", graphic);
    props->addRow("Trigger", trigger);
    props->addRow("Switch ON", condition);
    props->addRow(solid);
    props->addRow(once);
    panels->addWidget(settings);
    auto *commands = new QGroupBox("List of Event Commands");
    auto *content = new QVBoxLayout(commands);
    auto *list = new QListWidget;
    content->addWidget(list);
    auto *toolbar = new QHBoxLayout;
    content->addLayout(toolbar);
    panels->addWidget(commands, 1);
    auto refresh = [&](int row) {
        list->clear();
        for (auto &c : e.commands)
            list->addItem("◆  " + describe(project, c));
        list->addItem("◇");
        list->setCurrentRow(qBound(0, row, int(e.commands.size())));
    };
    auto edit = [&](bool insert) {
        int row = list->currentRow();
        if (row < 0)
            return;
        insert = insert || row >= e.commands.size();
        Command c = insert ? Command() : e.commands[row];
        if (!commandDialog(&dlg, project, map, c))
            return;
        if (insert)
            e.commands.insert(row, c);
        else
            e.commands[row] = c;
        refresh(row + 1);
    };
    auto button = [&](QString title, auto fn) {
        auto *b = new QPushButton(title);
        b->setAutoDefault(false);
        toolbar->addWidget(b);
        QObject::connect(b, &QPushButton::clicked, &dlg, fn);
    };
    button("Insert…", [&] { edit(true); });
    button("Edit…", [&] { edit(false); });
    button("Delete", [&] {
        int row = list->currentRow();
        if (row >= 0 && row < e.commands.size()) {
            e.commands.removeAt(row);
            refresh(row);
        }
    });
    for (int delta : {-1, 1})
        button(delta < 0 ? "↑" : "↓", [&, delta] {
            int row = list->currentRow();
            if (row >= 0 && row < e.commands.size() && row + delta >= 0 && row + delta < e.commands.size()) {
                e.commands.move(row, row + delta);
                refresh(row + delta);
            }
        });
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dlg, [&] { edit(false); });
    refresh(0);
    buttons(dlg, layout);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    if (!name->text().trimmed().isEmpty())
        e.name = name->text().trimmed();
    e.graphic = graphic->currentData().toInt();
    e.touch = trigger->currentIndex() == 1;
    e.solid = solid->isChecked();
    e.once = once->isChecked();
    e.condition = condition->value();
    return true;
}
namespace {
class TileRulesGrid : public QWidget {
    Project &project;
    const Tiles &tiles;
    QPoint origin;
    QRect selection;

    QPoint cell(QPoint pos) const {
        return {qBound(0, pos.x(), width() - 1) / Tile, qBound(0, pos.y(), height() - 1) / Tile};
    }
    void select(QPoint end) {
        selection = cellRange(origin, end);
        changed();
        update();
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) {
            origin = cell(e->pos());
            select(origin);
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (e->buttons() & Qt::LeftButton)
            select(cell(e->pos()));
    }
    void paintEvent(QPaintEvent *event) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#e1e3e5"));
        p.drawImage(0, 0, tiles.image());
        p.setRenderHint(QPainter::Antialiasing);
        int first = qMax(1, event->rect().top() / Tile * Columns);
        int end = qMin(int(project.passage.size()), (event->rect().bottom() / Tile + 1) * Columns);
        for (int i = first; i < end; ++i) {
            const auto tile = Tiles::source(i);
            p.setPen(QColor(0, 0, 0, 45));
            p.setBrush(Qt::NoBrush);
            p.drawRect(tile);
            const auto r = QRect(tile.topLeft() + QPoint(2, 2), QSize(13, 13));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 230));
            p.drawRoundedRect(r, 3, 3);
            const auto mark = r.adjusted(3, 3, -3, -3);
            p.setBrush(Qt::NoBrush);
            if (project.passage[i] == Open) {
                p.setPen(QPen(QColor("#14744b"), 2));
                p.drawEllipse(mark);
            } else if (project.passage[i] == Block) {
                p.setPen(QPen(QColor("#b7292c"), 2));
                p.drawLine(mark.topLeft(), mark.bottomRight());
                p.drawLine(mark.topRight(), mark.bottomLeft());
            } else {
                p.setPen(QPen(QColor("#4b5662"), 2));
                p.drawLine(mark.left(), mark.center().y(), mark.right(), mark.center().y());
            }
            if (project.aboveCharacters.contains(i)) {
                auto arrow = r.translated(15, 0);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor("#2059ae"));
                p.drawRoundedRect(arrow, 3, 3);
                p.setPen(QPen(Qt::white, 1.6));
                auto tip = arrow.center() - QPoint(0, 3);
                p.drawLine(tip, tip + QPoint(0, 7));
                p.drawLine(tip, tip + QPoint(-3, 3));
                p.drawLine(tip, tip + QPoint(3, 3));
            }
        }
        const QRect box(selection.topLeft() * Tile, selection.size() * Tile);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, 3));
        p.drawRect(box.adjusted(1, 1, -2, -2));
        p.setPen(QPen(QColor("#1257c2"), 2));
        p.drawRect(box.adjusted(2, 2, -2, -2));
    }

  public:
    std::function<void()> changed;
    TileRulesGrid(Project &p, const Tiles &tiles, QRect initial)
        : project(p), tiles(tiles), selection(initial) {
        setObjectName("tileRulesGrid");
        setFixedSize(tiles.image().size());
        setCursor(Qt::CrossCursor);
    }
    QList<int> selectedTiles() const {
        QList<int> ids;
        for (int y = selection.top(); y <= selection.bottom(); ++y)
            for (int x = selection.left(); x <= selection.right(); ++x)
                if (int id = y * Columns + x)
                    ids.append(id);
        return ids;
    }
    QPixmap preview() const {
        QPixmap image(10 * Tile, 3 * Tile);
        QPainter painter(&image);
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 10; ++x)
                tiles.drawTile(painter, {x, y}, 1, Tile);

        // Show the whole tree when editing just its canopy or trunk.
        QRect region = selection;
        const QRect tree(selection.left() / 2 * 2, TreeTop / Columns, 2, 3);
        if (tree.contains(selection))
            region = tree;
        region.setHeight(qMin(region.height(), 3));
        const QPoint offset((10 - region.width()) / 2, (3 - region.height()) / 2);
        auto draw = [&](bool above) {
            for (int y = region.top(); y <= region.bottom(); ++y)
                for (int x = region.left(); x <= region.right(); ++x) {
                    int id = y * Columns + x;
                    if (project.aboveCharacters.contains(id) == above)
                        tiles.drawTile(painter, offset + QPoint(x, y) - region.topLeft(), id, Tile);
                }
        };
        draw(false);
        const auto at = offset + selection.topLeft() - region.topLeft();
        painter.drawImage(at * Tile - QPoint(10, 0), sprite(project.graphic, 2));
        draw(true);
        return image;
    }
};

QWidget *tilesetPage(Project &p, const Tiles &tiles, QRect initial) {
    auto *page = new QWidget;
    auto *side = new QHBoxLayout(page);
    auto *view = new QScrollArea;
    auto *grid = new TileRulesGrid(p, tiles, initial);
    view->setWidget(grid);
    view->setFixedWidth(Columns * Tile + view->verticalScrollBar()->sizeHint().width() +
                        2 * view->frameWidth());
    side->addWidget(view);
    auto *panel = new QVBoxLayout;
    panel->setContentsMargins(10, 4, 6, 4);
    panel->setSpacing(10);
    side->addLayout(panel, 1);
    auto *heading = new QLabel;
    auto font = heading->font();
    font.setBold(true);
    font.setPointSize(font.pointSize() + 2);
    heading->setFont(font);
    panel->addWidget(heading);
    auto note = [panel](QString text) {
        auto *label = new QLabel(text);
        label->setWordWrap(true);
        panel->addWidget(label);
    };
    note("Click a tile or drag across a group. Changes apply to every use of these tiles on all maps.");
    auto *group = new QGroupBox("Tile settings");
    auto *form = new QFormLayout(group);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *passage = new QComboBox;
    passage->setObjectName("tilePassage");
    passage->addItems({"○  Walkable", "×  Blocked", "–  Use layer below"});
    auto *order = new QComboBox;
    order->setObjectName("tileOrder");
    order->addItems({"Below characters", "↑  Above characters"});
    for (auto *combo : {passage, order})
        combo->setPlaceholderText("Mixed");
    form->addRow("Passage", passage);
    form->addRow("Draw order", order);
    panel->addWidget(group);
    auto *presets = new QHBoxLayout;
    auto *behind = new QPushButton("Walk behind");
    behind->setObjectName("walkBehind");
    auto *base = new QPushButton("Solid base");
    base->setObjectName("solidBase");
    presets->addWidget(behind);
    presets->addWidget(base);
    panel->addLayout(presets);
    note("<b>Walk behind</b> draws the tile above characters. The ground underneath decides whether they can "
         "pass.");
    note("<b>Solid base</b> blocks movement at the trunk or the foot of a wall.");
    panel->addStretch();
    auto *preview = new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    panel->addWidget(preview);
    note("The blue arrow marks tiles drawn above characters.");

    grid->changed = [=, &p] {
        const auto ids = grid->selectedTiles();
        preview->setPixmap(grid->preview());
        group->setEnabled(!ids.isEmpty());
        behind->setEnabled(!ids.isEmpty());
        base->setEnabled(!ids.isEmpty());
        heading->setText(ids.isEmpty()     ? "Transparent tile"
                         : ids.size() == 1 ? QString("Tile %1").arg(ids.first())
                                           : QString("%1 tiles selected").arg(ids.size()));
        int rule = ids.isEmpty() ? -1 : p.passage[ids.first()];
        int above = ids.isEmpty() ? -1 : int(p.aboveCharacters.contains(ids.first()));
        for (int id : ids) {
            if (rule != p.passage[id])
                rule = -1;
            if (above != int(p.aboveCharacters.contains(id)))
                above = -1;
        }
        const QSignalBlocker blockPassage(passage), blockOrder(order);
        passage->setCurrentIndex(rule);
        order->setCurrentIndex(above);
    };
    auto apply = [grid, &p](int rule, int above) {
        for (int id : grid->selectedTiles()) {
            if (rule >= 0)
                p.passage[id] = rule;
            if (above == 1)
                p.aboveCharacters.insert(id);
            else if (above == 0)
                p.aboveCharacters.remove(id);
        }
        grid->changed();
        grid->update();
    };
    QObject::connect(passage, &QComboBox::currentIndexChanged, page, [apply](int i) { apply(i, -1); });
    QObject::connect(order, &QComboBox::currentIndexChanged, page, [apply](int i) { apply(-1, i); });
    QObject::connect(behind, &QPushButton::clicked, page, [apply] { apply(Inherit, 1); });
    QObject::connect(base, &QPushButton::clicked, page, [apply] { apply(Block, 0); });
    grid->changed();
    QTimer::singleShot(0, view, [view, initial] {
        view->ensureVisible(initial.center().x() * Tile, initial.center().y() * Tile, Tile, Tile);
    });
    return page;
}
} // namespace
bool databaseDialog(QWidget *parent, Project &p, const Tiles &tiles, QRect tilesetSelection) {
    QDialog dlg(parent);
    dlg.setWindowTitle("Database");
    dlg.resize(710, 540);
    auto *layout = new QVBoxLayout(&dlg);
    auto *tabs = new QTabWidget;
    layout->addWidget(tabs);
    auto *actors = new QWidget;
    tabs->addTab(actors, "Actors");
    auto *props = new QFormLayout(actors);
    auto *hero = new QLineEdit(p.hero);
    auto *hp = numberBox(p.hp, 1), *attack = numberBox(p.attack, 1);
    auto *graphic = graphics(p.graphic, true);
    props->addRow("Hero name", hero);
    props->addRow("Graphic", graphic);
    props->addRow("Max HP", hp);
    props->addRow("Attack", attack);
    auto addRow = [](QTableWidget *table, QString title, QList<int> values) {
        int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(title));
        for (int col = 0; col < values.size(); ++col)
            table->setCellWidget(row, col + 1,
                                 numberBox(values[col], table->columnCount() == 4 && col < 2 ? 1 : 0));
    };
    auto records = [&](QString title, QStringList labels) {
        auto *page = new QWidget;
        auto *v = new QVBoxLayout(page);
        auto *table = new QTableWidget(0, labels.size());
        table->setHorizontalHeaderLabels(labels);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        v->addWidget(table);
        auto *add = new QPushButton("Add Record");
        v->addWidget(add);
        QObject::connect(add, &QPushButton::clicked, &dlg, [table, addRow] {
            addRow(table, "New record", QList<int>(table->columnCount() - 1, 1));
            table->scrollToBottom();
        });
        tabs->addTab(page, title);
        return table;
    };
    auto *items = records("Items", {"Name", "Restore HP"});
    for (auto &i : p.items)
        addRow(items, i.name, {i.healing});
    auto *enemies = records("Enemies", {"Name", "Max HP", "Attack", "Gold"});
    for (auto &e : p.enemies)
        addRow(enemies, e.name, {e.hp, e.attack, e.reward});
    const int tilesTab = tabs->addTab(
        tilesetPage(p, tiles,
                    tilesetSelection.isEmpty() ? QRect(0, TreeTop / Columns, 2, 2) : tilesetSelection),
        "Tilesets");
    if (!tilesetSelection.isEmpty())
        tabs->setCurrentIndex(tilesTab);
    buttons(dlg, layout);
    while (dlg.exec() == QDialog::Accepted) {
        bool valid = !hero->text().trimmed().isEmpty();
        for (auto table : {items, enemies})
            for (int i = 0; i < table->rowCount(); ++i)
                valid &= !table->item(i, 0)->text().trimmed().isEmpty();
        if (!valid) {
            QMessageBox::warning(&dlg, "Database", "All names are required.");
            continue;
        }
        p.hero = hero->text().trimmed();
        p.graphic = graphic->currentData().toInt();
        p.hp = hp->value();
        p.attack = attack->value();
        auto val = [](QTableWidget *table, int row, int col) {
            return static_cast<QSpinBox *>(table->cellWidget(row, col))->value();
        };
        p.items.clear();
        p.enemies.clear();
        for (int i = 0; i < items->rowCount(); ++i)
            p.items.append({items->item(i, 0)->text(), val(items, i, 1)});
        for (int i = 0; i < enemies->rowCount(); ++i)
            p.enemies.append(
                {enemies->item(i, 0)->text(), val(enemies, i, 1), val(enemies, i, 2), val(enemies, i, 3)});
        return true;
    }
    return false;
}
bool resourcesDialog(QWidget *parent, Project &p) {
    QDialog dlg(parent);
    dlg.setWindowTitle("Material Manager");
    dlg.resize(600, 520);
    auto *layout = new QVBoxLayout(&dlg);
    auto *body = new QHBoxLayout;
    layout->addLayout(body, 1);
    auto *list = new QListWidget;
    list->addItem("Village");
    for (auto &s : p.sheets)
        list->addItem(s.name);
    body->addWidget(list);
    auto *view = new QScrollArea;
    auto *preview = new QLabel;
    view->setWidget(preview);
    view->setFixedWidth(290);
    body->addWidget(view);
    layout->addWidget(
        new QLabel("Tilesets use 32 × 32 tiles, eight columns wide. Imports are stored in the project."));
    auto *actions = new QHBoxLayout;
    layout->addLayout(actions);
    auto *importButton = new QPushButton("Import PNG…");
    auto *exportButton = new QPushButton("Export PNG…");
    actions->addWidget(importButton);
    actions->addWidget(exportButton);
    QObject::connect(list, &QListWidget::currentRowChanged, &dlg, [&](int i) {
        if (i < 0)
            return;
        auto img = i ? p.sheets[i - 1].image : villageTiles();
        preview->setPixmap(QPixmap::fromImage(img));
        preview->setFixedSize(img.size());
    });
    list->setCurrentRow(0);
    auto count = p.sheets.size();
    QObject::connect(importButton, &QPushButton::clicked, &dlg, [&] {
        QString path = QFileDialog::getOpenFileName(&dlg, "Import Tileset", {}, "PNG images (*.png)");
        if (path.isEmpty())
            return;
        QString name = QFileInfo(path).completeBaseName().trimmed();
        QImageReader reader(path, "png");
        if (name.isEmpty() || reader.size().width() != 256 || reader.size().height() > MaxRows * Tile ||
            !p.addSheet(name, reader.read())) {
            QMessageBox::warning(
                &dlg, "Import Tileset",
                QString("Choose a 256-pixel-wide PNG with whole 32-pixel rows. %1 rows available.")
                    .arg(MaxRows - p.passage.size() / Columns));
            return;
        }
        list->addItem(name);
        list->setCurrentRow(list->count() - 1);
    });
    QObject::connect(exportButton, &QPushButton::clicked, &dlg, [&] {
        auto path = QFileDialog::getSaveFileName(&dlg, "Export Tileset", list->currentItem()->text() + ".png",
                                                 "PNG images (*.png)");
        if (!path.isEmpty() && !preview->pixmap().save(path, "PNG"))
            QMessageBox::warning(&dlg, "Export", "Could not save the image.");
    });
    buttons(dlg, layout);
    return dlg.exec() == QDialog::Accepted && p.sheets.size() != count;
}
} // namespace rpg
