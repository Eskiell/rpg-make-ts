#include "editor.h"
#include <QCheckBox>
#include <QGridLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMouseEvent>
#include <QToolButton>
#include <algorithm>

namespace rpg {
class LayerButton final : public QToolButton {
    QString title, detail, key;
    QImage thumbnail;
    bool inspecting = false;

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const bool active = isChecked();
        const QColor background = active         ? QColor("#316ac5")
                                  : underMouse() ? QColor("#e5effb")
                                                 : QColor("#fafafa");
        p.setPen(active ? QColor("#20539a") : QColor("#b9bec6"));
        p.setBrush(background);
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 3, 3);
        p.setBrush(Qt::NoBrush);

        const bool compact = width() < 110;
        const int size = compact ? 20 : 32;
        QRect image(6, (height() - size) / 2, size, size);
        if (!inspecting) {
            icon().paint(&p, image);
        } else {
            for (int y = 0; y < size; y += 4)
                for (int x = 0; x < size; x += 4)
                    p.fillRect(image.x() + x, image.y() + y, 4, 4,
                               ((x + y) / 4) % 2 ? QColor("#e1e4e9") : QColor("#f6f7f9"));
            if (!thumbnail.isNull())
                p.drawImage(image, thumbnail);
            p.setPen(QColor(0, 0, 0, 48));
            p.drawRect(image.adjusted(0, 0, -1, -1));
        }

        const int left = image.right() + 6;
        const int available = width() - left - 5;
        auto font = p.font();
        font.setPixelSize(compact ? 11 : 13);
        font.setBold(true);
        p.setFont(font);
        p.setPen(active ? Qt::white : QColor("#172a44"));
        p.drawText(left, 4, available, 19, Qt::AlignVCenter,
                   p.fontMetrics().elidedText(title, Qt::ElideRight, available));
        font.setPixelSize(11);
        font.setBold(false);
        p.setFont(font);
        p.setPen(active ? QColor("#e5f0ff") : QColor("#4e6176"));
        int detailWidth = available;
        const int keyWidth = p.fontMetrics().horizontalAdvance(key);
        if (available >= keyWidth + p.fontMetrics().horizontalAdvance(detail) + 10) {
            p.drawText(left, 23, available, 17, Qt::AlignRight | Qt::AlignVCenter, key);
            detailWidth -= keyWidth + 6;
        }
        p.drawText(left, 23, detailWidth, 17, Qt::AlignVCenter,
                   p.fontMetrics().elidedText(detail, Qt::ElideRight, detailWidth));
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && rename) {
            setDown(false);
            rename();
        } else {
            QToolButton::mouseDoubleClickEvent(event);
        }
    }

  public:
    std::function<void()> rename;
    explicit LayerButton(QAction *mode) {
        setDefaultAction(mode);
        setFocusPolicy(Qt::NoFocus);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setFixedHeight(44);
        setIconSize({28, 28});
        key = mode->shortcut().toString(QKeySequence::NativeText);
    }
    void display(const QString &label, const QString &info, bool overMap, const QImage &image) {
        if (title != label) {
            title = label;
            setAccessibleName(title);
            defaultAction()->setToolTip("<qt>" + title.toHtmlEscaped() + " (" + key + ")" +
                                        (rename ? "<br>Double-click to rename this layer" : "") + "</qt>");
        }
        detail = info;
        inspecting = overMap;
        thumbnail = image;
        setAccessibleDescription(detail);
        update();
    }
};

void Editor::createLayerBar(QGridLayout *layout) {
    auto *options = new QHBoxLayout;
    auto addOption = [&](QAction *action, QString label, QString name) {
        auto *box = new QCheckBox(label);
        box->setObjectName(name);
        box->setToolTip(action->toolTip());
        box->setChecked(action->isChecked());
        connect(box, &QCheckBox::clicked, action, &QAction::trigger);
        connect(action, &QAction::toggled, box, &QCheckBox::setChecked);
        connect(modes.last(), &QAction::toggled, action, &QAction::setDisabled);
        connect(action, &QAction::enabledChanged, box, &QCheckBox::setEnabled);
        options->addWidget(box, 0, Qt::AlignCenter);
    };
    addOption(dim, "Dim others (D)", "dimOthers");
    addOption(hideHigher, "Hide above (H)", "hideAbove");
    layout->addLayout(options, 0, 0);

    auto *strip = new QHBoxLayout;
    strip->setSpacing(3);
    for (int i = 0; i < modes.size(); ++i) {
        auto *button = new LayerButton(modes[i]);
        button->setObjectName(i == TileLayerCount ? "eventsTab" : QString("layerTab%1").arg(i + 1));
        if (i < TileLayerCount)
            button->rename = [this, i] { renameLayer(i); };
        strip->addWidget(button, 1);
        layerButtons.append(button);
    }
    layout->addLayout(strip, 0, 1);
}

void Editor::renameLayer(int index) {
    if (index < 0 || index >= TileLayerCount)
        return;
    QInputDialog dialog(this);
    dialog.setWindowTitle("Rename Layer");
    dialog.setLabelText(QString("Layer %1 name on this map (leave blank to reset)").arg(index + 1));
    dialog.setTextValue(map().layerNames[index]);
    if (auto *input = dialog.findChild<QLineEdit *>())
        input->setMaxLength(64);
    if (dialog.exec() != QDialog::Accepted)
        return;
    Map next = map();
    next.layerNames[index] = dialog.textValue().left(64).trimmed();
    commitMap(next, "Rename Layer");
}

void Editor::updateLayerBar() {
    const auto &m = map();
    const auto cell = canvas->cursorCell;
    const bool overMap = m.bounds().contains(cell);
    for (int i = 0; i < layerButtons.size(); ++i) {
        QString title = modes[i]->text();
        QString detail;
        QImage thumbnail;
        if (i == TileLayerCount) {
            if (!overMap) {
                const int count = m.events.size();
                detail = count == 1 ? "1 event" : QString("%1 events").arg(count);
            } else if (auto it = m.events.constFind(m.key(cell)); it != m.events.cend()) {
                detail = it->name;
                if (it->graphic)
                    thumbnail = sprite(it->graphic);
            } else if (active == project.startMap && cell == project.start) {
                detail = "Start";
                thumbnail = sprite(project.graphic);
            } else {
                detail = "Empty";
            }
        } else {
            if (!m.layerNames[i].isEmpty())
                title = QString("%1 · %2").arg(i + 1).arg(m.layerNames[i]);
            if (overMap) {
                int id = m.tile(i, cell);
                detail = id ? QString("Tile %1").arg(id) : "Empty";
                if (id)
                    thumbnail = tiles.image().copy(Tiles::source(id));
            } else {
                const auto &plane = m.layers[i];
                int count = plane.size() - std::count(plane.cbegin(), plane.cend(), 0);
                detail = count == 0 ? "Empty layer" : count == 1 ? "1 tile" : QString("%1 tiles").arg(count);
            }
        }
        layerButtons[i]->display(title, detail, overMap, thumbnail);
    }
}
} // namespace rpg
