#pragma once
#include "art.h"
#include "scripts.h"

namespace rpg {
void drawFrame(QPainter &p, const Project &project, const Tiles &tiles, const Frame &frame,
               double seconds = 0);
}
