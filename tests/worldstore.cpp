#include "worldstore.h"
#include "worldwire.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QTemporaryDir>
#include <QTextStream>
#include <QUuid>
#include <stdexcept>

using namespace rpg;

namespace {
#define CHECK(...)                                                                                           \
    do {                                                                                                     \
        if (!(__VA_ARGS__))                                                                                  \
            throw std::runtime_error("World store test failed at line " + std::to_string(__LINE__) +         \
                                     " => " #__VA_ARGS__);                                                   \
    } while (false)

QString characterKey(const QString &name) {
    return QString::fromLatin1(wire::digest(name.toCaseFolded().toUtf8()));
}
QJsonObject character(const QString &name, int gold) {
    return {{"name", name},
            {"keyHash", QString::fromLatin1(wire::digest(QUuid::createUuid().toRfc4122()))},
            {"save", QJsonObject{{"gold", gold}, {"map", 1}}}};
}

void exercise(const QString &connection) {
    QTemporaryDir dir, alternate;
    CHECK(dir.isValid() && alternate.isValid());
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto otherId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const bool sql = !connection.isEmpty();
    WorldStore store, other;
    QString error;
    CHECK(store.open(dir.path(), id, connection, error));
    CHECK(store.healthy());
    CHECK(store.backend() == (sql ? "PostgreSQL" : "JSON"));
    CHECK(!other.open(dir.path(), id, connection, error));
    if (sql)
        CHECK(!other.open(alternate.path(), id, connection, error)); // Independent directory, same DB.

    QJsonObject out;
    const QJsonObject world{{"world", id}, {"values", QJsonObject{{"2", 3.5}}}};
    const QJsonObject admin{{"muted", QJsonArray{"Vale"}}};
    const auto player = character("Lúcia", 17);
    const auto key = characterKey("Lúcia");
    CHECK(store.read("world", out) && out.isEmpty());
    CHECK(!store.read("../world", out));
    CHECK(!store.write("../admin", admin));
    CHECK(!store.write("world", {{"world", otherId}, {"values", QJsonObject{}}}));
    CHECK(!store.write("world", {{"world", id}, {"values", QJsonObject{{"1000", 2}}}}));
    CHECK(store.write("world", world) && store.write("admin", admin));
    CHECK(!store.write(characterKey("Vale"), player));
    CHECK(store.write(key, player));
    CHECK(!store.write("admin", {{"large", QString(wire::MaxSave + 4097, 'x')}}));
    store.close();
    CHECK(!store.isOpen() && !store.healthy() && !store.read(key, out));
    CHECK(!other.open(dir.path(), otherId, connection, error));
    if (sql)
        CHECK(!other.open(dir.path(), id, {}, error)); // Dropping the DB setting cannot start a new world.
    CHECK(store.open(dir.path(), id, connection, error));
    CHECK(store.keys().size() == 3 && store.keys().contains(key));
    CHECK(store.read("world", out) && out == world);
    CHECK(store.read(key, out) && out == player);
    CHECK(store.read("admin", out) && out == admin);

    QString snapshot;
    CHECK(store.backups().isEmpty() && store.backup(snapshot));
    const auto list = store.backups();
    CHECK(list.size() == 1);
    const auto entry = list.at(0).toObject();
    CHECK(entry["name"] == snapshot && entry["size"].toInteger() > 0);
    CHECK(QDateTime::fromString(entry["at"].toString(), Qt::ISODateWithMs).isValid());
    const auto path = dir.filePath("backups/" + snapshot);
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
#ifdef Q_OS_UNIX
    CHECK(!(file.permissions() &
            (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther)));
#endif
    const auto original = file.readAll();
    file.close();
    const auto extra = characterKey("Vale");
    CHECK(store.write(extra, character("Vale", 24)));
    CHECK(store.write(key, character("Lúcia", 90)));
    CHECK(store.write("world", {{"world", id}, {"values", QJsonObject{}}}));
    CHECK(store.write("admin", {{"muted", QJsonArray{}}}));

    CHECK(!store.restore("../backups/" + snapshot, error));
    auto damaged = QJsonDocument::fromJson(original).object();
    damaged["world"] = otherId;
    CHECK(wire::writeFile(path, wire::encode(damaged)));
    CHECK(!store.restore(snapshot, error));
    damaged["world"] = id;
    auto records = damaged["records"].toObject();
    records.remove(key); // Valid JSON and world ID, wrong checksum.
    damaged["records"] = records;
    CHECK(wire::writeFile(path, wire::encode(damaged)));
    CHECK(!store.restore(snapshot, error) && store.backups().size() == 1);
    CHECK(store.read(extra, out) && out["name"] == "Vale");
    CHECK(wire::writeFile(path, original));
    CHECK(store.restore(snapshot, error));
    CHECK(store.backups().size() == 2);
    CHECK(store.read("world", out) && out == world);
    CHECK(store.read("admin", out) && out == admin);
    CHECK(store.read(key, out) && out == player);
    CHECK(store.read(extra, out) && out.isEmpty());

    if (!sql) {
        // Simulate interruption between replacing a character and committing a file restore.
        CHECK(store.write(extra, character("Vale", 25)));
        store.close();
        CHECK(wire::writeFile(dir.filePath(".restore-pending"), snapshot.toLatin1()));
        CHECK(store.open(dir.path(), id, {}, error));
        CHECK(!QFile::exists(dir.filePath(".restore-pending")));
        CHECK(store.read(extra, out) && out.isEmpty());
        CHECK(store.read(key, out) && out == player);
        store.close();
        const auto db = qEnvironmentVariable("RPG_TEST_DATABASE_URL");
        if (!db.isEmpty())
            CHECK(!store.open(dir.path(), id, db, error));
    }
    QTextStream(stdout) << (sql ? "PostgreSQL" : "JSON") << " world storage tests passed." << Qt::endl;
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication application(argc, argv);
    try {
        exercise({});
        // Opt in only for a disposable test database. Each test run uses a new UUID.
        const auto connection = qEnvironmentVariable("RPG_TEST_DATABASE_URL");
        if (!connection.isEmpty())
            exercise(connection);
    } catch (const std::exception &failure) {
        QTextStream(stderr) << failure.what() << Qt::endl;
        return 1;
    }
    return 0;
}
