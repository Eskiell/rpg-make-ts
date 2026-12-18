#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <memory>

namespace rpg {
// One store per world server. All operations run on the server's event loop.
class WorldStore {
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    WorldStore();
    ~WorldStore();
    bool open(const QString &directory, const QString &worldId, const QString &connection, QString &error);
    void close();
    bool isOpen() const;
    bool healthy() const;
    QString backend() const;

    // Keys are world, admin or a character's SHA-256 name digest, without a file extension.
    // A missing key reads successfully as an empty object. Corrupt records fail the read.
    bool read(const QString &key, QJsonObject &out) const;
    bool write(const QString &key, const QJsonObject &record);
    QStringList keys() const;

    bool backup(QString &nameOrError);
    QJsonArray backups() const;
    // The caller must disconnect players first and reload the in-memory state after restoring.
    bool restore(const QString &name, QString &error);
};
} // namespace rpg
