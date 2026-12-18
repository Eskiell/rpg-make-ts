#pragma once
#include "scripts.h"
#include <QHostAddress>
#include <QObject>

namespace rpg {
constexpr quint16 WorldPort = 42770;
constexpr int DefaultPlayerLimit = 64;
struct OnlineOptions {
    QString host = "127.0.0.1";
    quint16 port = WorldPort;
    QString name;
    int graphic = 1;
    // Optional directory override for local character keys.
    QString profileDir;
    // Single-use ticket returned by the account service for online releases.
    QString ticket;
};

QString projectFingerprint(const Project &project);
bool validPlayerName(const QString &name);

#ifndef RPG_PLAYER_ONLY
QString worldDirectory(const Project &project);
void multiplayerDialog(QWidget *parent, const Project &project);
void previewLogin(QWidget *parent, const Project &project);

class WorldServer final : public QObject {
    Q_OBJECT
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    explicit WorldServer(const Project &project, QObject *parent = nullptr);
    ~WorldServer() override;
    bool listen(const QHostAddress &address, quint16 port, const QString &storageDir, QString &error,
                int maxPlayers = DefaultPlayerLimit, const QString &database = {});
    // Local control channel only. Never dispatched from a game connection.
    QJsonObject administer(const QJsonObject &request);
    QJsonObject account(const QJsonObject &request);
    quint16 port() const;
    int playerCount() const;
    bool storageHealthy() const;
    void stop();
  signals:
    void populationChanged(int count);
    void warning(const QString &message);
};
#endif

class WorldClient final : public QObject {
    Q_OBJECT
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    explicit WorldClient(const Project &project, QObject *parent = nullptr);
    ~WorldClient() override;
    void start(const OnlineOptions &options);
    void sendInput(const QStringList &pressed, const QStringList &held);
    void sendChat(const QString &text);
    void leave();
  signals:
    void joined();
    void frameReceived(const rpg::Frame &frame);
    void statusChanged(int mapId, int onlineCount, const QStringList &nearby);
    void chatReceived(const QString &name, const QString &text);
    void ended(const QString &reason);
};

void playPublishedGame(QWidget *parent, const Project &project);
void playOnline(QWidget *parent, const Project &project, const OnlineOptions &options);
} // namespace rpg
