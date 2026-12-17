#include "editor.h"
#include <QCheckBox>
#include <QGridLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainterPath>
#include <QToolButton>
#include <algorithm>

namespace rpg {
class LayerEye final : public QToolButton {
  public:
    explicit LayerEye(QToolButton *tab) : QToolButton(tab) {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
    }

  private:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool active = static_cast<QToolButton *>(parentWidget())->isChecked();
        const QColor ink = active ? Qt::white : isChecked() ? QColor("#385675") : QColor("#8e4747");
        if (!isEnabled())
            p.setOpacity(0.45);
        if (isEnabled() && (underMouse() || isDown() || hasFocus())) {
            QColor fill = ink;
            fill.setAlpha(isDown() ? 60 : 30);
            p.setPen(hasFocus() ? QPen(ink) : QPen(Qt::NoPen));
            p.setBrush(fill);
            p.drawRoundedRect(rect().adjusted(1, 2, -1, -2), 4, 4);
        }
        p.translate(width() / 2., height() / 2.);
        p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        QPainterPath eye;
        eye.moveTo(-8.5, 0);
        eye.cubicTo(-4, -7.5, 4, -7.5, 8.5, 0);
        eye.cubicTo(4, 7.5, -4, 7.5, -8.5, 0);
        p.drawPath(eye);
        if (isChecked()) {
            p.setBrush(ink);
            p.drawEllipse(QPointF(), 2, 2);
        } else {
            p.drawLine(-7, -7, 7, 7);
        }
    }
};

class LayerButton final : public QToolButton {
    const bool events;
    QString title, detail, compactDetail, key;
    QImage thumbnail;
    bool inspecting = false, shown = true;

    bool hitButton(const QPoint &pos) const override {
        return !eye->geometry().contains(pos) && QToolButton::hitButton(pos);
    }

    void resizeEvent(QResizeEvent *event) override {
        QToolButton::resizeEvent(event);
        const int eyeWidth = width() < 120 ? 24 : 28;
        eye->setGeometry(width() - eyeWidth - 2, 2, eyeWidth, height() - 4);
    }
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
        if (!eye->isChecked() && !active)
            p.setOpacity(0.6);
        int left = compact ? 5 : 9;
        if (events) {
            const int size = compact ? 16 : width() < 148 ? 20 : 32;
            QRect image(compact ? 3 : 6, (height() - size) / 2, size, size);
            if (inspecting) {
                for (int y = 0; y < size; y += 4)
                    for (int x = 0; x < size; x += 4)
                        p.fillRect(image.x() + x, image.y() + y, 4, 4,
                                   ((x + y) / 4) % 2 ? QColor("#e1e4e9") : QColor("#f6f7f9"));
                if (!thumbnail.isNull())
                    p.drawImage(image, thumbnail);
                p.setPen(QColor(0, 0, 0, 48));
                p.drawRect(image.adjusted(0, 0, -1, -1));
            } else {
                icon().paint(&p, image);
            }
            left = image.right() + (compact ? 4 : 6);
        }

        const int available = eye->x() - left - 1;
        auto font = p.font();
        font.setPixelSize(compact ? 11 : 13);
        font.setBold(true);
        p.setFont(font);
        if (p.fontMetrics().horizontalAdvance(title) > available && (!compact || events)) {
            font.setPixelSize(compact ? 10 : 11);
            p.setFont(font);
        }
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
        QString text = detail;
        if (!events && p.fontMetrics().horizontalAdvance(text) > detailWidth)
            text = compactDetail;
        p.drawText(left, 23, detailWidth, 17, Qt::AlignVCenter,
                   p.fontMetrics().elidedText(text, Qt::ElideRight, detailWidth));
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && rename && hitButton(event->pos())) {
            setDown(false);
            rename();
        } else {
            QToolButton::mouseDoubleClickEvent(event);
        }
    }

  public:
    LayerEye *const eye = new LayerEye(this);
    std::function<void()> rename;
    LayerButton(QAction *mode, bool isEvents) : events(isEvents) {
        setDefaultAction(mode);
        setFocusPolicy(Qt::NoFocus);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setFixedHeight(44);
        setIconSize({28, 28});
        key = mode->shortcut().toString(QKeySequence::NativeText);
    }
    void display(const QString &label, bool visible, bool canToggle) {
        if (title != label || shown != visible || eye->isEnabled() != canToggle) {
            title = label;
            shown = visible;
            setAccessibleName(title);
            eye->setAccessibleName("Show " + title);
            eye->setChecked(visible);
            eye->setEnabled(canToggle);
            eye->setToolTip(
                canToggle ? QString("<qt>%1 %2</qt>").arg(visible ? "Hide" : "Show", title.toHtmlEscaped())
                          : "Hidden by Hide above (H)");
            defaultAction()->setToolTip("<qt>" + title.toHtmlEscaped() + " (" + key + ")" +
                                        (rename ? "<br>Double-click to rename this layer" : "") + "</qt>");
        }
        setAccessibleDescription(detail);
        update();
    }
    void setTileInfo(int count, int id) {
        detail = count == 1 ? "1 tile" : QString("%1 tiles").arg(count);
        compactDetail = QString::number(count);
        if (id) {
            detail += QString(" · Tile %1").arg(id);
            compactDetail += QString(" · #%1").arg(id);
        }
    }
    void setEventInfo(const QString &info, bool overMap, const QImage &image) {
        detail = info;
        inspecting = overMap;
        thumbnail = image;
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
        auto *button = new LayerButton(modes[i], i == TileLayerCount);
        connect(button->eye, &QToolButton::clicked, this,
                [this, i](bool visible) { setLayerVisible(i, visible); });
        button->setObjectName(i == TileLayerCount ? "eventsTab" : QString("layerTab%1").arg(i + 1));
        if (i < TileLayerCount)
            button->rename = [this, i] { renameLayer(i); };
        strip->addWidget(button, 1);
        layerButtons.append(button);
    }
    layout->addLayout(strip, 0, 1);
}

LayerMask Editor::hiddenLayers() const {
    auto hidden = hiddenByMap.value(active);
    if (hideHigher->isChecked())
        for (int i = mode + 1; i <= TileLayerCount; ++i)
            hidden.set(i);
    return hidden;
}

void Editor::setLayerVisible(int index, bool visible) {
    hiddenByMap[active].set(index, !visible);
    if (index == mode && !visible)
        canvas->reset();
    updateInfo();
    canvas->update();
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

void Editor::updateTileCounts() {
    const auto &m = map();
    for (int i = 0; i < TileLayerCount; ++i) {
        const auto &plane = m.layers[i];
        tileCounts[i] = plane.size() - std::count(plane.cbegin(), plane.cend(), 0);
    }
}

void Editor::updateLayerBar() {
    const auto hidden = hiddenLayers();
    for (auto *action : {cut, copy, paste, erase})
        action->setEnabled(!hidden[mode]);
    const auto cursor = hidden[mode] ? Qt::ForbiddenCursor : Qt::CrossCursor;
    if (canvas->cursor().shape() != cursor)
        canvas->setCursor(cursor);
    const auto &m = map();
    const auto cell = canvas->cursorCell;
    const bool overMap = m.bounds().contains(cell);
    for (int i = 0; i < layerButtons.size(); ++i) {
        QString title = modes[i]->text();
        auto *button = layerButtons[i];
        if (i == TileLayerCount) {
            QString detail;
            QImage thumbnail;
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
            button->setEventInfo(detail, overMap, thumbnail);
        } else {
            if (!m.layerNames[i].isEmpty())
                title = QString("%1 · %2").arg(i + 1).arg(m.layerNames[i]);
            button->setTileInfo(tileCounts[i], overMap ? m.tile(i, cell) : 0);
        }
        button->display(title, !hidden[i], !hideHigher->isChecked() || i <= mode);
    }
}
} // namespace rpg
