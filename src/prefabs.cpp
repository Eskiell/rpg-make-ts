#include "editor.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>

namespace rpg {
namespace {
class PrefabPreview final : public QWidget {
    const Tiles &tiles;
    std::optional<Map> patch;
    LayerMask include;

  public:
    explicit PrefabPreview(const Tiles &source) : tiles(source) {
        setMinimumSize(288, 208);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
    void display(const Map &map, LayerMask mask) {
        patch = map;
        include = mask;
        update();
    }
    void clear() {
        patch.reset();
        update();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#323d50"));
        if (!patch) {
            p.setPen(Qt::white);
            p.drawText(rect().adjusted(18, 18, -18, -18), Qt::AlignCenter | Qt::TextWordWrap,
                       "Select an area with S, then choose Save Selection as Prefab.");
            return;
        }
        const QSize size = patch->size * Tile;
        const double ratio = std::min({2., (width() - 24.) / size.width(), (height() - 24.) / size.height()});
        p.translate((width() - size.width() * ratio) / 2, (height() - size.height() * ratio) / 2);
        p.scale(ratio, ratio);
        const auto area = patch->bounds();
        for (int y = 0; y < patch->size.height(); ++y)
            for (int x = 0; x < patch->size.width(); ++x)
                p.fillRect(x * Tile, y * Tile, Tile, Tile,
                           (x + y) % 2 ? QColor("#48566c") : QColor("#526078"));
        tiles.draw(p, *patch, area, Tile, Tiles::Pass::All, -1, ~include);
        if (include[TileLayerCount])
            tiles.events(p, *patch, Tile, true, {-1, -1});
    }
};

bool availableName(const Project &project, const QString &name, int except = -1) {
    if (name.isEmpty() || name.size() > 64)
        return false;
    for (int i = 0; i < project.prefabs.size(); ++i)
        if (i != except && project.prefabs[i].name.toCaseFolded() == name.toCaseFolded())
            return false;
    return true;
}

QString description(const Map &patch, LayerMask layers) {
    const int events = layers[TileLayerCount] ? patch.events.size() : 0;
    layers.reset(TileLayerCount);
    QString count = layers.count() == 1 ? "1 layer" : QString("%1 layers").arg(layers.count());
    QString eventCount = events == 1 ? "1 event" : QString("%1 events").arg(events);
    return QString("%1 × %2    •    %3    •    %4")
        .arg(patch.size.width())
        .arg(patch.size.height())
        .arg(count, eventCount);
}

QString placementError(Placement state) {
    switch (state) {
    case Placement::Outside:
        return "Keep the whole prefab inside the map.";
    case Placement::EventConflict:
        return "An event already occupies a destination cell.";
    case Placement::Protected:
        return "Show and unlock at least one prefab layer.";
    case Placement::Ready:
        return {};
    }
    return {};
}
} // namespace

void Editor::savePrefab() {
    if (editingEvents() || canvas->selection.isEmpty()) {
        chooseTool(Tool::Select);
        statusBar()->showMessage(
            "Drag over the area to save, then right-click and choose Save Selection as Prefab.", 6000);
        return;
    }
    if (project.prefabs.size() >= MaxPrefabs) {
        QMessageBox::information(this, "Prefabs", "The prefab library is full.");
        return;
    }
    const auto area = canvas->selection;
    const auto source = map().extract(area, ~hiddenLayers());
    const auto content = source.contentLayers();
    if (content.none()) {
        statusBar()->showMessage("The selection has no visible tiles or events.", 4000);
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle("Save Selection as Prefab");
    auto *outer = new QVBoxLayout(&dialog);
    auto *name = new QLineEdit;
    name->setObjectName("prefabName");
    name->setMaxLength(64);
    name->setPlaceholderText("Prefab name");
    auto *form = new QFormLayout;
    form->addRow("Name", name);
    outer->addLayout(form);
    auto *row = new QHBoxLayout;
    auto *preview = new PrefabPreview(tiles);
    auto *options = new QVBoxLayout;
    options->addWidget(new QLabel("<b>Include</b>"));
    row->addWidget(preview, 1);
    row->addLayout(options);
    outer->addLayout(row);
    auto *info = new QLabel;
    outer->addWidget(info);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    outer->addWidget(buttons);
    LayerMask include = content;
    auto updatePreview = [&] {
        preview->display(source, include);
        const auto title = name->text().trimmed();
        const bool valid = availableName(project, title);
        info->setText(!title.isEmpty() && !valid ? "This name is already in use."
                                                 : description(source, include));
        buttons->button(QDialogButtonBox::Save)->setEnabled(valid && include.any());
    };
    for (int i = 0; i <= TileLayerCount; ++i) {
        auto label = modes[i]->text();
        if (i < TileLayerCount && !map().layerNames[i].isEmpty())
            label = QString("%1 · %2").arg(i + 1).arg(map().layerNames[i]);
        auto *check = new QCheckBox(fontMetrics().elidedText(label, Qt::ElideRight, 185).replace("&", "&&"));
        check->setObjectName(QString("prefabLayer%1").arg(i));
        check->setEnabled(content[i]);
        check->setChecked(content[i]);
        options->addWidget(check);
        connect(check, &QCheckBox::toggled, &dialog, [&, i](bool on) {
            include[i] = on;
            updatePreview();
        });
    }
    options->addStretch();
    connect(name, &QLineEdit::textChanged, &dialog, updatePreview);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    updatePreview();
    if (dialog.exec() != QDialog::Accepted || !include.any() ||
        !availableName(project, name->text().trimmed()))
        return;
    Project next = project;
    auto patch = map().extract(area, include);
    patch.name = name->text().trimmed();
    next.prefabs.append(patch);
    commit(next, active, "Save Prefab", false);
    statusBar()->showMessage("Prefab saved. Press B to place it from the library.", 4000);
}

void Editor::openPrefabs() {
    QDialog dialog(this);
    dialog.setWindowTitle("Prefab Library");
    dialog.resize(600, 368);
    auto *outer = new QVBoxLayout(&dialog);
    auto *row = new QHBoxLayout;
    auto *list = new QListWidget;
    list->setStyleSheet("QListWidget::item { padding: 6px 4px; }");
    list->setObjectName("prefabList");
    list->setMinimumWidth(150);
    list->setAlternatingRowColors(true);
    auto *preview = new PrefabPreview(tiles);
    auto *info = new QLabel;
    info->setAlignment(Qt::AlignCenter);
    auto *right = new QVBoxLayout;
    right->addWidget(preview, 1);
    right->addWidget(info);
    row->addWidget(list, 2);
    row->addLayout(right, 3);
    outer->addLayout(row, 1);
    auto *actions = new QHBoxLayout;
    auto *rename = new QPushButton("Rename…");
    auto *remove = new QPushButton("Delete…");
    rename->setObjectName("renamePrefab");
    remove->setObjectName("deletePrefab");
    auto *close = new QPushButton("Close");
    auto *place = new QPushButton("Place");
    place->setObjectName("placePrefab");
    place->setDefault(true);
    actions->addWidget(rename);
    actions->addWidget(remove);
    actions->addStretch();
    actions->addWidget(close);
    actions->addWidget(place);
    outer->addLayout(actions);
    auto showItem = [&](int index) {
        bool valid = index >= 0 && index < project.prefabs.size();
        for (auto *button : {rename, remove, place})
            button->setEnabled(valid);
        if (!valid) {
            preview->clear();
            info->setText("No prefabs yet");
            return;
        }
        const auto &patch = project.prefabs.at(index);
        auto layers = patch.contentLayers();
        preview->display(patch, layers);
        info->setText(description(patch, layers));
    };
    auto reload = [&](int index) {
        list->clear();
        for (const auto &patch : std::as_const(project.prefabs))
            list->addItem(patch.name);
        list->setCurrentRow(qMin(index, list->count() - 1));
        showItem(list->currentRow());
    };
    connect(list, &QListWidget::currentRowChanged, &dialog, showItem);
    connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    connect(place, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(rename, &QPushButton::clicked, &dialog, [&] {
        const int i = list->currentRow();
        if (i < 0)
            return;
        const auto old = project.prefabs.at(i).name;
        bool ok;
        auto name =
            QInputDialog::getText(&dialog, "Rename Prefab", "Name", QLineEdit::Normal, old, &ok).trimmed();
        if (!ok || name == old)
            return;
        if (!availableName(project, name, i)) {
            QMessageBox::warning(&dialog, "Prefab Library", "Use a unique name with 1 to 64 characters.");
            return;
        }
        Project next = project;
        next.prefabs[i].name = name;
        commit(next, active, "Rename Prefab", false);
        reload(i);
    });
    connect(remove, &QPushButton::clicked, &dialog, [&] {
        const int i = list->currentRow();
        if (i < 0 || QMessageBox::question(
                         &dialog, "Delete Prefab",
                         "Remove this prefab from the library? Placed copies will remain on the maps.") !=
                         QMessageBox::Yes)
            return;
        Project next = project;
        next.prefabs.removeAt(i);
        commit(next, active, "Delete Prefab", false);
        reload(i);
    });
    reload(project.prefabs.size() - 1);
    if (dialog.exec() == QDialog::Accepted && list->currentRow() >= 0)
        canvas->beginPrefab(list->currentRow());
}

void Canvas::beginPrefab(int index) {
    reset();
    editor.statusBar()->clearMessage();
    prefabIndex = index;
    prefabLayers = editor.project.prefabs.at(index).contentLayers();
    setFocus();
    editor.updateInfo();
}

QString Canvas::prefabHint() const {
    if (prefabIndex < 0)
        return {};
    const auto &patch = editor.project.prefabs.at(prefabIndex);
    const auto include = prefabLayers & ~editor.protectedLayers();
    if (editor.map().bounds().contains(cursorCell)) {
        auto error = placementError(editor.map().canPlace(patch, cursorCell, include));
        if (!error.isEmpty())
            return error;
    }
    return patch.name +
           (include == prefabLayers ? "    •    Click to place"
                                    : "    •    Hidden or locked layers skipped") +
           "    •    Esc to finish";
}

void Canvas::drawPrefab(QPainter &p, QRect area) {
    const auto &patch = editor.project.prefabs.at(prefabIndex);
    const auto include = prefabLayers & ~editor.protectedLayers();
    const auto ready = editor.map().canPlace(patch, cursorCell, include) == Placement::Ready;
    const int s = editor.scale;
    p.save();
    p.translate(cursorCell * s);
    const QRect bounds(QPoint(), patch.size * s);
    editor.tiles.draw(p, patch, area.translated(-cursorCell), s, Tiles::Pass::All, -1, ~include);
    if (include[TileLayerCount])
        editor.tiles.events(p, patch, s, true, {-1, -1});
    const QColor ink(ready ? "#18aa85" : "#ef4556");
    p.fillRect(bounds, QColor(ink.red(), ink.green(), ink.blue(), ready ? 36 : 96));
    p.setPen(QPen(ink, 2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(bounds.adjusted(1, 1, -1, -1));
    p.restore();
}

void Canvas::placePrefab(QPoint at) {
    const auto &patch = editor.project.prefabs.at(prefabIndex);
    const auto include = prefabLayers & ~editor.protectedLayers();
    Map next = editor.map();
    const auto result = next.place(patch, at, include);
    if (result != Placement::Ready)
        return;
    const int index = prefabIndex;
    editor.commitMap(next, "Place Prefab");
    beginPrefab(index);
}
} // namespace rpg
