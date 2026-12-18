#pragma once
#include "project.h"
#include <QHash>
#include <QObject>

class QPainter;
class QWidget;

namespace rpg {
class FrameRenderer;

bool isMobile(const Project &project);
QString touchPrompt(QString text, const TouchSettings &settings);
void drawTouchControls(QPainter &painter, const QRect &area, const TouchSettings &settings);

// Keep touch keys separate from physical keys so releasing one never cancels the other.
class TouchControls final : public QObject {
    QWidget *canvas;
    TouchSettings settings;
    QHash<int, int> contacts;
    QPointF stick;
    QStringList pressed;

    QRect safeArea() const;
    void point(int id, QPointF position, bool begin);
    void release(int id);
    bool eventFilter(QObject *, QEvent *) override;

  public:
    TouchControls(QWidget *view, const Project &project);
    void paint(QPainter &painter, const FrameRenderer &renderer) const;
    QStringList takePressed();
    QStringList held() const;
    void clear();
};
} // namespace rpg
