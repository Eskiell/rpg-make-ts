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
        return "Battle Processing   " + p.enemies[c.value].name;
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
    formPage()->addRow("Enemy", enemies);
    if (c.type == CommandType::Battle)
        enemies->setCurrentIndex(c.value);
    pages->addWidget(new QLabel("Restore the hero to full HP."));
    auto *script = phpEdit(pages);
    script->setPlaceholderText("message(\"Hello!\");");
    if (c.type == CommandType::Script) {
        script->setPlainText(c.text);
        message->clear();
    }
    auto *scriptPage = new QWidget;
    auto *scriptLayout = new QVBoxLayout(scriptPage);
    scriptLayout->setContentsMargins(0, 0, 0, 0);
    scriptLayout->addWidget(new QLabel("PHP event code"));
    scriptLayout->addWidget(script);
    auto *check = new QPushButton("Check Syntax");
    check->setAutoDefault(false);
    auto *status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    auto *bar = new QHBoxLayout;
    bar->addWidget(status, 1);
    bar->addWidget(check);
    scriptLayout->addLayout(bar);
    QObject::connect(script, &QPlainTextEdit::textChanged, status, &QLabel::clear);
    QObject::connect(check, &QPushButton::clicked, &dlg, [script, status] {
        auto error = checkScripts({Script{"Event", script->toPlainText()}});
        if (error) {
            status->setText(QString("Line %1   %2").arg(error.line).arg(error.message));
            auto block = script->document()->findBlockByNumber(qMin(error.line, script->blockCount()) - 1);
            script->setTextCursor(QTextCursor(block));
            script->setFocus();
        } else
            status->setText("Syntax OK");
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
class PassageView : public QWidget {
  public:
    Project &project;
    const Tiles &tiles;
    PassageView(Project &project, const Tiles &tiles) : project(project), tiles(tiles) {
        setFixedSize(tiles.image().size());
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(202, 201, 190));
        p.drawImage(0, 0, tiles.image());
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 1; i < project.passage.size(); ++i) {
            auto r = Tiles::source(i).adjusted(6, 6, -6, -6);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 210));
            p.drawRect(r);
            p.setPen(QPen(QColor(45, 52, 78), 2));
            if (project.passage[i] == Open)
                p.drawEllipse(r.adjusted(3, 3, -3, -3));
            else if (project.passage[i] == Block) {
                p.setPen(QPen(QColor(170, 45, 37), 3));
                r.adjust(4, 4, -4, -4);
                p.drawLine(r.topLeft(), r.bottomRight());
                p.drawLine(r.topRight(), r.bottomLeft());
            } else
                p.drawLine(r.left() + 4, r.center().y(), r.right() - 4, r.center().y());
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        int i = e->pos().y() / Tile * Columns + e->pos().x() / Tile;
        if (i)
            project.passage[i] = (project.passage[i] + (e->button() == Qt::LeftButton ? 1 : 2)) % 3;
        update();
    }
};
} // namespace
bool databaseDialog(QWidget *parent, Project &p, const Tiles &tiles) {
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
    auto *page = new QWidget;
    auto *side = new QHBoxLayout(page);
    auto *view = new QScrollArea;
    view->setWidget(new PassageView(p, tiles));
    view->setFixedWidth(290);
    side->addWidget(view);
    side->addWidget(new QLabel("Passage\n\nClick a tile to change its behavior.\n\n○   Walkable\n×   "
                               "Blocked\n–   Use the layer below"));
    tabs->addTab(page, "Tilesets");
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
