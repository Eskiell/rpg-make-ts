#pragma once
#include "project.h"

class QWidget;
namespace rpg {
struct ClientPlatform {
    QString id, label, directory;
    bool native = false;
    bool available() const { return !directory.isEmpty(); }
};
QList<ClientPlatform> clientPlatforms();
QString platformFolder();
QString defaultAppId(const Project &project);
bool touchDialog(QWidget *parent, Project &project);
QString distributionError(const Distribution &settings);
bool exportRelease(const Project &project, const QString &folder, QString &error);
bool exportDialog(QWidget *parent, Project &project, const QString &projectPath);
} // namespace rpg
