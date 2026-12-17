#pragma once
#include "online.h"
#include <QDir>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTcpSocket>

namespace rpg::wire {
constexpr int Protocol = 1;
constexpr int MaxCommand = 4096;
constexpr int MaxFrame = 1024 * 1024;
constexpr int MaxSave = 256 * 1024;
constexpr int MaxChat = 240;
constexpr int Timeout = 20000;

inline QByteArray encode(const QJsonObject &message) {
    return QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n';
}
inline QString storageRoot() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
        .filePath("RPG Make TS");
}
QByteArray digest(const QByteArray &data);
bool writeFile(const QString &path, const QByteArray &data);
} // namespace rpg::wire
