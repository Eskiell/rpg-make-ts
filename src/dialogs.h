#pragma once
#include "art.h"
#include "scripts.h"
#include <QDialog>

namespace rpg {
bool eventDialog(QWidget *parent, const Project &project, int map, Event &event);
bool databaseDialog(QWidget *parent, Project &project, const Tiles &tiles, QRect tilesetSelection = {});
bool resourcesDialog(QWidget *parent, Project &project);
ScriptError playtest(QWidget *parent, const Project &project);
} // namespace rpg
