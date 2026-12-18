#pragma once
#include "worldstore.h"
#include <QElapsedTimer>
#include <ctime>

namespace rpg {
struct Administration {
    WorldStore store;
    QStringList bans, mutes;
    QJsonObject rates;
    QJsonArray logs;
    QString logPath;
    QElapsedTimer sample;
    std::clock_t cpuTime = 0;
    double usage = 0;
    bool load(const QString &directory);
    bool update(const QStringList &banned, const QStringList &muted, const QJsonObject &settings);
    void log(const QString &message, const QString &level = "info");
    QJsonObject metrics();
};
bool validRates(const QJsonObject &rates);
QJsonObject consoleCommand(const QString &line);
QJsonObject success(const QString &message);
QJsonObject failure(const QString &message);
} // namespace rpg
