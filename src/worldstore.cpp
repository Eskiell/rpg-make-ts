#include "worldstore.h"
#include "worldwire.h"
#include <QDateTime>
#include <QFile>
#ifdef Q_OS_LINUX
#include <sys/file.h>
#else
#include <QLockFile>
#endif
#include <QRegularExpression>
#include <QUuid>
#ifdef RPG_WITH_POSTGRES
#include <libpq-fe.h>
#endif

namespace rpg {
namespace {
constexpr auto MaxRecord = wire::MaxSave + 4096;
constexpr auto MaxBackup = 128 * 1024 * 1024;
constexpr auto BackupFormat = "RPG Make TS World 1";

bool digestKey(const QString &key) {
    static const QRegularExpression pattern(R"(\A[0-9a-f]{64}\z)");
    return pattern.match(key).hasMatch();
}
bool accountKey(const QString &key) {
    return key.startsWith("account-") && digestKey(key.mid(8));
}
bool validKey(const QString &key) {
    return key == "world" || key == "admin" || digestKey(key) || accountKey(key);
}
bool loadFile(const QString &path, QByteArray &data, int limit) {
    const QFileInfo entry(path);
    if (!entry.isFile() || entry.isSymLink() || entry.size() > limit)
        return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    data = file.read(limit + 1);
    return data.size() == entry.size() && file.error() == QFileDevice::NoError;
}
} // namespace

struct WorldStore::Impl {
    QDir root, archive;
    QString world, prefix;
#ifdef Q_OS_LINUX
    // Containers routinely reuse both the hostname and PID after a crash. A kernel lock
    // is released on process exit and does not need stale PID detection.
    QFile lock;
    bool tryLock() {
        return !QFileInfo(lock).isSymLink() &&
               lock.open(QIODevice::ReadWrite, QFile::ReadOwner | QFile::WriteOwner) &&
               ::flock(lock.handle(), LOCK_EX | LOCK_NB) == 0;
    }
#else
    QLockFile lock;
    bool tryLock() {
        lock.setStaleLockTime(0);
        return lock.tryLock();
    }
#endif

    Impl(const QString &directory, const QString &worldId)
        : root(directory), archive(root.filePath("backups")), world(worldId),
          prefix("world-" + QString::fromLatin1(wire::digest(world.toUtf8()).left(16)) + "-"),
          lock(root.filePath("server.lock")) {}

#ifdef RPG_WITH_POSTGRES
    std::unique_ptr<PGconn, decltype(&PQfinish)> database{nullptr, PQfinish};
    using Result = std::unique_ptr<PGresult, decltype(&PQclear)>;

    Result query(const char *sql, std::initializer_list<QByteArray> parameters = {}) const {
        QList<const char *> values;
        for (const auto &param : parameters)
            values.append(param.constData());
        Result result(PQexecParams(database.get(), sql, int(values.size()), nullptr, values.constData(),
                                   nullptr, nullptr, 0),
                      PQclear);
        if (result && PQresultStatus(result.get()) != PGRES_COMMAND_OK &&
            PQresultStatus(result.get()) != PGRES_TUPLES_OK)
            result.reset();
        return result;
    }
    bool connectDatabase(const QString &connection) {
        // libpq understands both URI and keyword/value connection strings via dbname.
        // Never relay raw connection diagnostics (which may contain secret material) to the panel.
        const auto address = connection.toUtf8();
        const char *keys[] = {"dbname", "application_name", "client_encoding", "connect_timeout", nullptr};
        const char *values[] = {address.constData(), "RPG Make TS Server", "UTF8", "5", nullptr};
        database.reset(PQconnectdbParams(keys, values, 1));
        if (!database || PQstatus(database.get()) != CONNECTION_OK)
            return false;
        PQsetNoticeProcessor(database.get(), [](void *, const char *) {}, nullptr);
        if (!query("SET search_path TO pg_catalog") || !query("SET statement_timeout TO '10s'"))
            return false;
        // The connection owns this lock for its entire lifetime, including across backup transactions.
        const auto held = query(
            "SELECT pg_try_advisory_lock(hashtextextended('rpg_make_ts:' || $1::text, 0))", {world.toUtf8()});
        return held && PQntuples(held.get()) == 1 && PQgetvalue(held.get(), 0, 0)[0] == 't' &&
               query("CREATE TABLE IF NOT EXISTS public.rpg_make_ts_records ("
                     "world_id text NOT NULL, record_key text NOT NULL, data json NOT NULL,"
                     "PRIMARY KEY (world_id, record_key))");
    }
#endif

    bool valid(const QString &key, const QJsonObject &record) const {
        if (record.isEmpty())
            return false;
        if (key == "world")
            return record["world"] == world && record["values"].isObject() &&
                   validWorldValues(record["values"].toObject());
        if (key == "admin")
            return true;
        const auto name = record["name"].toString();
        if (accountKey(key))
            return validPlayerName(name) &&
                   wire::digest(name.toCaseFolded().toUtf8()) == key.mid(8).toLatin1() &&
                   record["algorithm"] == "scrypt-v1" && digestKey(record["salt"].toString()) &&
                   digestKey(record["verifier"].toString());
        return digestKey(key) && validPlayerName(name) &&
               wire::digest(name.toCaseFolded().toUtf8()) == key.toLatin1() &&
               digestKey(record["keyHash"].toString()) && !record["save"].toObject().isEmpty();
    }

    bool read(const QString &key, QJsonObject &out) const {
        out = {};
        if (!validKey(key))
            return false;
        QByteArray bytes;
#ifdef RPG_WITH_POSTGRES
        if (database) {
            const auto result = query("SELECT data FROM public.rpg_make_ts_records "
                                      "WHERE world_id = $1 AND record_key = $2",
                                      {world.toUtf8(), key.toUtf8()});
            if (!result)
                return false;
            if (!PQntuples(result.get()))
                return true;
            if (PQgetlength(result.get(), 0, 0) > MaxRecord)
                return false;
            bytes = PQgetvalue(result.get(), 0, 0);
        } else
#endif
        {
            const auto path = root.filePath(key + ".json");
            if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink())
                return true;
            if (!loadFile(path, bytes, MaxRecord))
                return false;
        }
        const auto record = QJsonDocument::fromJson(bytes).object();
        if (!valid(key, record))
            return false;
        out = record;
        return true;
    }

    bool write(const QString &key, const QJsonObject &record) {
        if (!valid(key, record))
            return false;
        const auto bytes = wire::encode(record);
        if (bytes.size() > MaxRecord)
            return false;
#ifdef RPG_WITH_POSTGRES
        if (database)
            return bool(query("INSERT INTO public.rpg_make_ts_records (world_id, record_key, data) "
                              "VALUES ($1, $2, $3) ON CONFLICT (world_id, record_key) "
                              "DO UPDATE SET data = EXCLUDED.data",
                              {world.toUtf8(), key.toUtf8(), bytes}));
#endif
        const auto path = root.filePath(key + ".json");
        return !QFileInfo(path).isSymLink() && wire::writeFile(path, bytes);
    }

    bool list(QStringList &keys) const {
#ifdef RPG_WITH_POSTGRES
        if (database) {
            const auto rows = query("SELECT record_key FROM public.rpg_make_ts_records "
                                    "WHERE world_id = $1 ORDER BY record_key",
                                    {world.toUtf8()});
            if (!rows)
                return false;
            for (int i = 0; i < PQntuples(rows.get()); ++i) {
                const auto key = QString::fromUtf8(PQgetvalue(rows.get(), i, 0));
                if (!validKey(key))
                    return false;
                keys.append(key);
            }
            return true;
        }
#endif
        if (!root.isReadable())
            return false;
        for (const auto &entry :
             root.entryInfoList({"*.json"}, QDir::Files | QDir::System | QDir::CaseSensitive, QDir::Name)) {
            if (!validKey(entry.completeBaseName()))
                continue;
            if (entry.isSymLink() || !entry.isFile())
                return false;
            keys.append(entry.completeBaseName());
        }
        return true;
    }

    bool validArchiveName(const QString &name) const {
        static const QRegularExpression suffix(R"(\A[0-9]{8}-[0-9]{6}-[0-9]{3}-[0-9a-f]{12}\.json\z)");
        return name.startsWith(prefix) && suffix.match(name.mid(prefix.size())).hasMatch();
    }
    bool loadArchive(const QString &name, QJsonObject &records) const {
        QByteArray bytes;
        if (!validArchiveName(name) || QFileInfo(archive.path()).isSymLink() ||
            !loadFile(archive.filePath(name), bytes, MaxBackup))
            return false;
        const auto snapshot = QJsonDocument::fromJson(bytes).object();
        records = snapshot["records"].toObject();
        if (snapshot["format"] != BackupFormat || snapshot["world"] != world || !records.contains("world") ||
            snapshot["sha256"] != QString::fromLatin1(wire::digest(wire::encode(records))))
            return false;
        for (auto it = records.constBegin(); it != records.constEnd(); ++it) {
            const auto record = it.value().toObject();
            if (!valid(it.key(), record) || wire::encode(record).size() > MaxRecord)
                return false;
        }
        return true;
    }

    // File restores use a rollback journal. A process interrupted before removing the journal
    // replays its pre-restore backup under the directory lock before accepting any clients.
    QString journal() const { return root.filePath(".restore-pending"); }
    bool replaceFiles(const QJsonObject &records) {
        QStringList old;
        if (!list(old))
            return false;
        for (auto it = records.begin(); it != records.end(); ++it)
            if (!write(it.key(), it.value().toObject()))
                return false;
        for (const auto &key : old)
            if (!records.contains(key) && !QFile::remove(root.filePath(key + ".json")))
                return false;
        return true;
    }
    bool recover() {
        QByteArray name;
        QJsonObject original;
        return loadFile(journal(), name, 128) && loadArchive(QString::fromLatin1(name), original) &&
               replaceFiles(original) && QFile::remove(journal());
    }
};

WorldStore::WorldStore() = default;
WorldStore::~WorldStore() = default;

bool WorldStore::open(const QString &directory, const QString &worldId, const QString &connection,
                      QString &error) {
    error.clear();
    if (impl || directory.isEmpty() || worldId.isEmpty() || worldId.contains(QChar::Null)) {
        error = "Choose a world directory and world ID before opening the store.";
        return false;
    }
    auto store = std::make_unique<Impl>(directory, worldId);
    if (!store->root.mkpath(".") || !store->tryLock()) {
        error = "The world directory is busy or unavailable.";
        return false;
    }
    // A missing database setting must not silently start a new file-backed world.
    const auto marker = store->root.filePath(".postgres-world");
    const bool bound = QFileInfo::exists(marker) || QFileInfo(marker).isSymLink();
    if (bound) {
        QByteArray previous;
        if (connection.isEmpty() || !loadFile(marker, previous, 256) || previous != worldId.toUtf8()) {
            error = "This directory belongs to a PostgreSQL world. Check the database and project.";
            return false;
        }
    }
    if (!connection.isEmpty()) {
#ifdef RPG_WITH_POSTGRES
        QStringList files;
        if (!store->list(files) || !files.isEmpty() || QFileInfo::exists(store->journal())) {
            error =
                "Use a separate PostgreSQL directory and restore a backup to migrate existing JSON saves.";
            return false;
        }
        if (!store->connectDatabase(connection)) {
            error = "Cannot open the PostgreSQL world. Check connectivity, database permissions and other "
                    "servers.";
            return false;
        }
#else
        error = "This server was built without PostgreSQL support.";
        return false;
#endif
    } else if (QFileInfo::exists(store->journal()) && !store->recover()) {
        error = "Cannot recover the interrupted world restore.";
        return false;
    }
    QJsonObject record;
    if (!store->read("world", record)) {
        error = "This world contains invalid data or belongs to another game.";
        return false;
    }
    if (!connection.isEmpty() && !bound && !wire::writeFile(marker, worldId.toUtf8())) {
        error = "Cannot record the PostgreSQL world ID in this directory.";
        return false;
    }
    impl = std::move(store);
    return true;
}
void WorldStore::close() {
    impl.reset();
}
bool WorldStore::isOpen() const {
    return bool(impl);
}
bool WorldStore::healthy() const {
#ifdef RPG_WITH_POSTGRES
    if (impl && impl->database)
        return bool(impl->query("SELECT 1"));
#endif
    return isOpen();
}
QString WorldStore::backend() const {
#ifdef RPG_WITH_POSTGRES
    if (impl && impl->database)
        return "PostgreSQL";
#endif
    return "JSON";
}
bool WorldStore::read(const QString &key, QJsonObject &out) const {
    out = {};
    return impl && impl->read(key, out);
}
bool WorldStore::write(const QString &key, const QJsonObject &record) {
    return impl && impl->write(key, record);
}
QStringList WorldStore::keys() const {
    QStringList result;
    return impl && impl->list(result) ? result : QStringList{};
}

bool WorldStore::backup(QString &nameOrError) {
    nameOrError = "Cannot read a complete world for backup.";
    QStringList keys;
    if (!impl || !impl->list(keys) || !keys.contains("world"))
        return false;
    QJsonObject records;
    qint64 bytes = 0;
    for (const auto &key : keys) {
        QJsonObject record;
        if (!read(key, record) || record.isEmpty())
            return false;
        bytes += key.size() + wire::encode(record).size() + 4;
        if (bytes > MaxBackup) {
            nameOrError = "The backup exceeds 128 MiB.";
            return false;
        }
        records.insert(key, record);
    }
    const auto now = QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz");
    const auto name =
        impl->prefix + now + "-" + QUuid::createUuid().toString(QUuid::Id128).left(12) + ".json";
    const auto checksum = QString::fromLatin1(wire::digest(wire::encode(records)));
    const auto data = wire::encode(
        {{"format", BackupFormat}, {"world", impl->world}, {"records", records}, {"sha256", checksum}});
    const auto path = impl->archive.path();
    if (data.size() > MaxBackup || QFileInfo(path).isSymLink() || !impl->archive.mkpath(".") ||
        !QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner) ||
        !wire::writeFile(impl->archive.filePath(name), data)) {
        nameOrError = "Cannot create a private backup in this world directory.";
        return false;
    }
    nameOrError = name;
    return true;
}
QJsonArray WorldStore::backups() const {
    QJsonArray list;
    if (!impl || QFileInfo(impl->archive.path()).isSymLink())
        return list;
    const auto entries =
        impl->archive.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name | QDir::Reversed);
    for (const auto &entry : entries) {
        if (impl->validArchiveName(entry.fileName()))
            list.append(QJsonObject{{"name", entry.fileName()},
                                    {"at", entry.lastModified().toUTC().toString(Qt::ISODateWithMs)},
                                    {"size", entry.size()}});
    }
    return list;
}
bool WorldStore::restore(const QString &name, QString &error) {
    QJsonObject records;
    if (!impl || !impl->loadArchive(name, records)) {
        error = "Invalid, damaged or incompatible world backup.";
        return false;
    }
    QString previous;
    if (!backup(previous)) {
        error = "Cannot back up the current world before restoring.";
        return false;
    }
    error.clear();
#ifdef RPG_WITH_POSTGRES
    if (impl->database) {
        const auto id = impl->world.toUtf8();
        if (impl->query("BEGIN") &&
            impl->query("DELETE FROM public.rpg_make_ts_records WHERE world_id = $1", {id}) &&
            impl->query("INSERT INTO public.rpg_make_ts_records (world_id, record_key, data) "
                        "SELECT $1, key, value FROM json_each($2::json)",
                        {id, wire::encode(records)}) &&
            impl->query("COMMIT"))
            return true;
        impl->query("ROLLBACK");
        error = "PostgreSQL could not restore the selected world backup.";
        return false;
    }
#endif
    if (!wire::writeFile(impl->journal(), previous.toLatin1())) {
        error = "Cannot create the world restore journal.";
        return false;
    }
    if (impl->replaceFiles(records) && QFile::remove(impl->journal()))
        return true;
    if (!impl->recover()) {
        close();
        error = "Restore interrupted. Resolve the storage issue and reopen the world for recovery.";
    } else {
        error = "Restore failed. The previous world was recovered.";
    }
    return false;
}
} // namespace rpg
