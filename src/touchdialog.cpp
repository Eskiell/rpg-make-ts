#include "art.h"
#include "dialogs.h"
#include "package.h"
#include "touch.h"
#include <QtWidgets>

namespace rpg {
namespace {
class Preview final : public QWidget {
    QImage scene{640, 480, QImage::Format_RGB32};

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath mask;
        mask.addRoundedRect(rect(), 14, 14);
        p.setClipPath(mask);
        p.fillRect(rect(), QColor("#101b31"));
        QRect viewport({}, scene.size().scaled(size(), Qt::KeepAspectRatio));
        viewport.moveCenter(rect().center());
        p.drawImage(viewport, scene);
        drawTouchControls(p, rect(), controls);
    }

  public:
    TouchSettings controls;
    explicit Preview(const Project &game) {
        setFixedSize(600, 278);
        scene.fill(QColor("#14172b"));
        const auto it = game.maps.constFind(game.startMap);
        if (it == game.maps.cend())
            return;
        const auto &map = it.value();
        const QPoint corner(qBound(0, game.start.x() - 10, qMax(0, map.size.width() - 20)),
                            qBound(0, game.start.y() - 7, qMax(0, map.size.height() - 15)));
        const QRect area = QRect(corner, QSize(20, 15)).intersected(map.bounds());
        QPainter painter(&scene);
        painter.translate(-corner * Tile);
        const Tiles tiles(game);
        tiles.draw(painter, map, area, Tile, Tiles::Pass::Below);
        tiles.events(painter, map, Tile, false, game.start);
        painter.drawImage(QRect(game.start * Tile, QSize(Tile, Tile)), sprite(game.graphic));
        tiles.draw(painter, map, area, Tile, Tiles::Pass::Above);
    }
};
} // namespace

bool touchDialog(QWidget *parent, Project &project) {
    QDialog dialog(parent);
    dialog.setObjectName("touchDialog");
    dialog.setWindowTitle("Touch Controls");
    dialog.setStyleSheet(R"(
        QDialog#touchDialog { background: #f7f9fc; }
        QLabel { color: #1b2d45; font-size: 13px; }
        QComboBox, QPushButton { background: white; color: #1b2d45; border: 1px solid #bbc9d9;
                                 border-radius: 5px; padding: 6px 10px; font-size: 13px; }
        QPushButton:hover { background: #edf4fc; }
        QPushButton:default { color: white; background: #235fac; border-color: #195395; }
        QPushButton:disabled { color: #66798f; background: #e1e7ef; }
    )");
    auto *root = new QVBoxLayout(&dialog);
    root->setContentsMargins(20, 16, 20, 16);
    root->setSpacing(12);
    root->setSizeConstraint(QLayout::SetFixedSize);
    auto *heading = new QLabel("Touch controls");
    heading->setStyleSheet("font-size: 19px; font-weight: 600");
    auto *bar = new QHBoxLayout;
    bar->addWidget(heading, 1);
    auto *test = new QPushButton("Playtest…");
    test->setObjectName("testTouch");
    test->setAutoDefault(false);
    bar->addWidget(test);
    root->addLayout(bar);
    auto *preview = new Preview(project);
    root->addWidget(preview);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    auto *movement = new QComboBox;
    movement->setObjectName("touchMovement");
    movement->addItems({"Joystick", "D-pad"});
    auto *side = new QComboBox;
    side->setObjectName("touchSide");
    side->addItems({"Left", "Right"});
    grid->addWidget(new QLabel("Movement"), 0, 0);
    grid->addWidget(movement, 0, 1);
    grid->addWidget(new QLabel("Movement side"), 0, 2);
    grid->addWidget(side, 0, 3, 1, 2);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 1);
    auto slider = [&](int row, const QString &title, const QString &id, int min, int max) {
        auto *slider = new QSlider(Qt::Horizontal);
        slider->setObjectName(id);
        slider->setAccessibleName(title);
        slider->setRange(min, max);
        auto *value = new QLabel;
        value->setMinimumWidth(48);
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto show = [value, row](int n) { value->setText(QString::number(n) + (row == 3 ? " pt" : "%")); };
        QObject::connect(slider, &QSlider::valueChanged, value, show);
        show(slider->value());
        grid->addWidget(new QLabel(title), row, 0);
        grid->addWidget(slider, row, 1, 1, 3);
        grid->addWidget(value, row, 4);
        return slider;
    };
    auto *size = slider(1, "Size", "touchSize", 75, 135);
    auto *opacity = slider(2, "Opacity", "touchOpacity", 25, 100);
    auto *inset = slider(3, "Edge inset", "touchInset", 0, 48);
    root->addLayout(grid);
    auto *buttons = new QHBoxLayout;
    auto binding = [&](const QString &name, const QString &id) {
        auto *box = new QComboBox;
        box->setObjectName(id);
        box->setAccessibleName(name);
        box->addItem("Space", "space");
        box->addItem("Escape", "esc");
        box->addItem("Return", "return");
        box->addItem("Enter", "enter");
        for (const auto c : QString("abcdefghijklmnopqrstuvwxyz0123456789"))
            box->addItem(QString(c).toUpper(), QString(c));
        buttons->addWidget(new QLabel(name));
        buttons->addWidget(box, 1);
        return box;
    };
    auto *action = binding("A", "touchAction");
    auto *cancel = binding("B", "touchCancel");
    auto *menu = binding("Menu", "touchMenu");
    root->addLayout(buttons);
    auto *hint = new QLabel;
    root->addWidget(hint);
    auto *actions = new QDialogButtonBox(QDialogButtonBox::RestoreDefaults | QDialogButtonBox::Cancel |
                                         QDialogButtonBox::Ok);
    auto *apply = actions->button(QDialogButtonBox::Ok);
    actions->button(QDialogButtonBox::RestoreDefaults)->setAutoDefault(false);
    actions->button(QDialogButtonBox::Cancel)->setAutoDefault(false);
    apply->setText("Apply");
    apply->setDefault(true);
    root->addWidget(actions);
    auto refresh = [&] {
        auto &t = preview->controls;
        t = {side->currentIndex() == 1,
             movement->currentIndex() == 1,
             size->value(),
             opacity->value(),
             inset->value(),
             action->currentData().toString(),
             cancel->currentData().toString(),
             menu->currentData().toString()};
        preview->update();
        apply->setEnabled(t.valid());
        test->setEnabled(t.valid());
        hint->setStyleSheet(t.valid() ? "color: #4b607a" : "color: #ae372c");
        hint->setText(t.valid()
                          ? "Buttons send these keys to your TypeScript scripts. Click Playtest to try them."
                          : "Choose a different key for each button.");
    };
    const auto populate = [&](const TouchSettings &t) {
        movement->setCurrentIndex(t.dpad);
        side->setCurrentIndex(t.leftHanded);
        size->setValue(t.size);
        opacity->setValue(t.opacity);
        inset->setValue(t.inset);
        action->setCurrentIndex(action->findData(t.action));
        cancel->setCurrentIndex(cancel->findData(t.cancel));
        menu->setCurrentIndex(menu->findData(t.menu));
        refresh();
    };
    for (auto *box : {movement, side, action, cancel, menu})
        QObject::connect(box, &QComboBox::currentIndexChanged, &dialog, refresh);
    for (auto *field : {size, opacity, inset})
        QObject::connect(field, &QSlider::valueChanged, &dialog, refresh);
    QObject::connect(actions->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, &dialog,
                     [&] { populate({}); });
    QObject::connect(actions, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(actions, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(test, &QPushButton::clicked, &dialog, [&] {
        Project sample = project;
        sample.distribution.platform = "ios";
        sample.distribution.touch = preview->controls;
        playtest(&dialog, sample);
    });
    populate(project.distribution.touch);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    project.distribution.touch = preview->controls;
    return true;
}
} // namespace rpg
