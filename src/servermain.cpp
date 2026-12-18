#include "administration.h"
#include "worldwire.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QSocketNotifier>
#include <QTimer>
#include <csignal>
#include <cstdio>
#include <unistd.h>

namespace {
volatile std::sig_atomic_t stopping = 0;
void requestStop(int) {
    stopping = 1;
}
void reply(const QJsonObject &message) {
    const auto data = rpg::wire::encode(message);
    if (std::fwrite(data.constData(), 1, data.size(), stdout) != size_t(data.size()) || std::fflush(stdout))
        QCoreApplication::quit();
}
} // namespace

int main(int argc, char **argv) {
    using namespace rpg;
    QCoreApplication app(argc, argv);
    app.setApplicationName("RPG Make TS Server");
    QCommandLineParser options;
    options.setApplicationDescription("Host a persistent RPG Make TS game without a display.");
    options.addHelpOption();
    options.addOptions(
        {{"server", "Run the dedicated server (default)."},
         {"bind", "Game listen IP address.", "ip", "127.0.0.1"},
         {"port", "Game TCP port. Use 0 to select an available port.", "port", QString::number(WorldPort)},
         {"world-dir", "Directory for saves, logs and backups.", "directory"},
         {"max-players", "Player capacity, from 1 to 256.", "count", QString::number(DefaultPlayerLimit)},
         {"admin-stdio", "Read local dashboard commands from a private pipe on standard input."}});
    options.addPositionalArgument("project", "Optional game export or project. Defaults to The Willow Vale.",
                                  "[Game.rpgw]");
    options.process(app);
    const bool control = options.isSet("admin-stdio");
    auto fail = [control](const QString &message) {
        if (control)
            reply(failure(message));
        else
            qCritical().noquote() << message;
        return 1;
    };
    QHostAddress address;
    bool valid;
    const int port = options.value("port").toInt(&valid);
    if (!valid || port < 0 || port > 65535 || !address.setAddress(options.value("bind")))
        return fail("Invalid game address or port.");
    const auto paths = options.positionalArguments();
    if (paths.size() > 1)
        return fail("Specify only one project.");
    QString error;
    auto project = paths.isEmpty() ? std::optional(Project::sample()) : loadProject(paths[0], error);
    if (!project)
        return fail(error);
    const auto directory = options.isSet("world-dir") ? options.value("world-dir") : worldDirectory(*project);
    if (project->distribution.online && !control)
        return fail("Launch this online game through rpg-server to enable account registration and login.");
    WorldServer server(*project);
    QObject::connect(&server, &WorldServer::warning,
                     [](const QString &message) { qWarning().noquote() << message; });
    std::signal(SIGPIPE, SIG_IGN);
    std::signal(SIGTERM, requestStop);
    std::signal(SIGINT, requestStop);
    if (!server.listen(address, port, directory, error, options.value("max-players").toInt(),
                       qEnvironmentVariable("RPG_DATABASE_URL")))
        return fail(error);
    QTimer shutdown;
    QObject::connect(&shutdown, &QTimer::timeout, [] {
        if (stopping)
            QCoreApplication::quit();
    });
    shutdown.start(100);
    // Losing the database session also loses its advisory lock. Let the service manager
    // reopen the world and acquire a new lock before accepting any more players.
    QTimer storage;
    QObject::connect(&storage, &QTimer::timeout, [&server] {
        if (!server.storageHealthy()) {
            qCritical("Lost world storage. Stopping the server.");
            QCoreApplication::exit(1);
        }
    });
    storage.start(5000);
    // The web process is the only writer. The game socket has no admin messages.
    QByteArray buffer;
    std::unique_ptr<QSocketNotifier> input;
    if (control) {
        input = std::make_unique<QSocketNotifier>(STDIN_FILENO, QSocketNotifier::Read);
        QObject::connect(input.get(), &QSocketNotifier::activated, &app, [&] {
            char bytes[8192];
            const auto count = ::read(STDIN_FILENO, bytes, sizeof(bytes));
            if (count <= 0) {
                if (count < 0 && errno == EINTR)
                    return;
                app.quit();
                return;
            }
            buffer.append(bytes, count);
            qsizetype end;
            while ((end = buffer.indexOf('\n')) >= 0) {
                const auto request = QJsonDocument::fromJson(buffer.left(end)).object();
                buffer.remove(0, end + 1);
                reply(request["channel"] == "accounts" ? server.account(request)
                                                       : server.administer(request));
            }
            if (buffer.size() > 65536)
                app.quit();
        });
        reply({{"ok", true},
               {"port", server.port()},
               {"accounts", project->distribution.online},
               {"title", project->title},
               {"worldId", project->worldId}});
    } else {
        QTextStream(stdout) << "RPG Make TS server ready on " << address.toString() << ':' << server.port()
                            << Qt::endl;
    }
    const auto code = app.exec();
    server.stop();
    return code;
}
