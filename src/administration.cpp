#include "administration.h"
#include "worldwire.h"
#include <QDateTime>
#include <QFile>
#ifdef Q_OS_MACOS
#include <mach/mach.h>
#endif

namespace rpg {
namespace {
double memoryMiB() {
#ifdef Q_OS_LINUX
    QFile status("/proc/self/status");
    if (status.open(QFile::ReadOnly))
        for (const auto &row : status.readAll().split('\n'))
            if (row.startsWith("VmRSS:"))
                return row.simplified().split(' ').value(1).toDouble() / 1024.;
#elif defined(Q_OS_MACOS)
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t size = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &size) ==
        KERN_SUCCESS)
        return double(info.resident_size) / 1048576.;
#endif
    return 0;
}

bool readNames(const QJsonValue &value, QStringList &out) {
    if (!value.isArray())
        return false;
    for (const auto &item : value.toArray()) {
        const auto name = item.toString();
        if (!validPlayerName(name))
            return false;
        out.append(name);
    }
    return true;
}
} // namespace

QJsonObject success(const QString &message) {
    return {{"ok", true}, {"message", message}};
}
QJsonObject failure(const QString &message) {
    return {{"ok", false}, {"error", message}};
}
bool validRates(const QJsonObject &rates) {
    for (const auto &key : {"xp", "gold", "drop"}) {
        const double n = rates[key].toDouble(-1);
        if (!qIsFinite(n) || n < 0 || n > 100)
            return false;
    }
    const auto seconds = rates["respawn"].toInt(-1);
    return seconds >= 0 && seconds <= 86400;
}

bool Administration::load(const QString &directory) {
    QJsonObject record;
    if (!store.read("admin", record))
        return false;
    QStringList blocked, silenced;
    QJsonObject settings{{"gold", 1}, {"drop", 1}, {"xp", 1}, {"respawn", 0}};
    if (!record.isEmpty()) {
        settings = record["rates"].toObject();
        if (!validRates(settings) || !readNames(record["bans"], blocked) ||
            !readNames(record["mutes"], silenced))
            return false;
    }
    rates = settings;
    bans = blocked;
    mutes = silenced;
    const auto path = QDir(directory).filePath("server.log");
    if (logPath != path) {
        logPath = path;
        logs = {};
        QFile file(path);
        if (file.open(QFile::ReadOnly)) {
            if (file.size() > 128 * 1024)
                file.seek(file.size() - 128 * 1024);
            for (const auto &line : file.readAll().split('\n')) {
                const auto event = QJsonDocument::fromJson(line).object();
                if (event["message"].isString())
                    logs.append(event);
                if (logs.size() > 100)
                    logs.removeFirst();
            }
        }
    }
    cpuTime = std::clock();
    sample.start();
    return true;
}

bool Administration::update(const QStringList &banned, const QStringList &muted,
                            const QJsonObject &settings) {
    const QJsonObject data{{"rates", settings},
                           {"bans", QJsonArray::fromStringList(banned)},
                           {"mutes", QJsonArray::fromStringList(muted)}};
    if (wire::encode(data).size() > wire::MaxSave || !store.write("admin", data))
        return false;
    rates = settings;
    bans = banned;
    mutes = muted;
    return true;
}

void Administration::log(const QString &message, const QString &level) {
    const QJsonObject event{{"at", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
                            {"message", message.simplified().left(400)},
                            {"level", level}};
    logs.append(event);
    if (logs.size() > 100)
        logs.removeFirst();
    if (logPath.isEmpty())
        return;
    QFile file(logPath);
    if (file.size() >= 1024 * 1024) {
        const auto rotated = logPath + ".1";
        QFile::remove(rotated);
        QFile::rename(logPath, rotated);
    }
    if (file.open(QIODevice::WriteOnly | QIODevice::Append, QFile::ReadOwner | QFile::WriteOwner))
        file.write(wire::encode(event));
}

QJsonObject Administration::metrics() {
    const auto ms = sample.elapsed();
    if (ms >= 250) {
        const auto now = std::clock();
        usage = 100000.0 * (now - cpuTime) / (CLOCKS_PER_SEC * double(ms));
        cpuTime = now;
        sample.restart();
    }
    return {{"cpu", qRound(usage * 10) / 10.}, {"memory", qRound(memoryMiB() * 10) / 10.}};
}

// The server console has no shell or script execution path.
QJsonObject consoleCommand(const QString &line) {
    const auto words = line.simplified().split(' ');
    const auto verb = words.first().toLower();
    if (words.size() == 1 && QStringList{"help", "status", "players", "backup", "save"}.contains(verb))
        return {{"action", verb}};
    if (words.size() == 2 && QStringList{"kick", "mute", "unmute", "ban", "unban"}.contains(verb))
        return {{"action", verb}, {"name", words[1]}};
    if (verb == "broadcast" && words.size() >= 2)
        return {{"action", verb}, {"text", words.mid(1).join(' ')}};
    if (verb == "teleport" && words.size() == 5) {
        QJsonObject request{{"action", verb}, {"name", words[1]}};
        int i = 2;
        for (const auto &key : {"map", "x", "y"}) {
            bool ok;
            const auto value = words[i++].toInt(&ok);
            if (!ok)
                return {};
            request[key] = value;
        }
        return request;
    }
    return {};
}
} // namespace rpg
