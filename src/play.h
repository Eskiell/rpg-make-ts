#pragma once
#include "art.h"
#include "scripts.h"
#include <QElapsedTimer>

namespace rpg {
void drawFrame(QPainter &p, const Project &project, const Tiles &tiles, const Frame &frame,
               double seconds = 0);

// Both local and server-generated frames use the same map effects and transitions.
class FrameRenderer {
    const Project &project;
    Tiles tiles;
    Frame frame;
    QElapsedTimer elapsed;
    int mapId = 0;
    QImage previous;
    QString transition;
    qint64 transitionStart = 0;
    int duration = 0;
    QImage snapshot() const;

  public:
    explicit FrameRenderer(const Project &project);
    void present(Frame next);
    bool transitioning() const;
    void paint(QPainter &p) const;
};
} // namespace rpg
