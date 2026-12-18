#include "onlinecli.h"
#include "dialogs.h"
#include "online.h"
#include "package.h"
#include <QApplication>
#include <QMessageBox>
#include <QTextStream>
#include <QTimer>
#include <csignal>

namespace rpg {
namespace {
volatile std::sig_atomic_t stopRequested = 0;

void requestStop(int) {
    stopRequested = 1;
}

int fail(const QString &error) {
    QTextStream(stderr) << error << Qt::endl;
    return 1;
}

int serve(const QCommandLineParser &parser, const Project &project, quint16 port) {
    QHostAddress address;
    if (!address.setAddress(parser.value("bind")))
        return fail("--bind requires an IPv4 or IPv6 address.");
    const int limit = parser.value("max-players").toInt();
    if (limit < 1 || limit > 256)
        return fail("--max-players must be between 1 and 256.");
    const auto path = parser.isSet("world-dir") ? parser.value("world-dir") : worldDirectory(project);
    if (path.isEmpty())
        return fail("--world-dir requires a directory.");
    WorldServer server(project);
    QObject::connect(&server, &WorldServer::warning,
                     [](const QString &message) { QTextStream(stderr) << message << Qt::endl; });
    QString error;
    if (!server.listen(address, port, path, error, limit))
        return fail(error);

    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);
    QTimer shutdown;
    QObject::connect(&shutdown, &QTimer::timeout, [] {
        if (stopRequested)
            QCoreApplication::quit();
    });
    shutdown.start(100);
    const auto host = address.protocol() == QAbstractSocket::IPv6Protocol
                          ? QString("[%1]").arg(address.toString())
                          : address.toString();
    QTextStream(stdout) << "RPG Make TS server ready on " << host << ':' << server.port() << Qt::endl;
    int result = QCoreApplication::exec();
    server.stop();
    return result;
}

} // namespace

std::unique_ptr<QCoreApplication> gameApplication(int &argc, char **argv, QCommandLineParser &parser) {
    parser.addHelpOption();
    parser.addOptions({
        {"play", "Play offline."},
        {"online", "Open the multiplayer lobby."},
        {"join", "Connect directly to a world server (requires --name).", "host"},
        {"name", "Character name for --join.", "name"},
        {"avatar", "Character appearance for --join (1–3).", "number"},
        {"profile-dir", "Override the local character key folder for --join.", "folder"},
        {"server", "Run a dedicated world server without a graphical interface."},
        {"bind", "Server listen address (default 127.0.0.1).", "IP", "127.0.0.1"},
        {"port", QString("TCP port (default %1). Use 0 with --server for a free port.").arg(WorldPort),
         "port", QString::number(WorldPort)},
        {"world-dir", "Override the server's world storage folder.", "folder"},
        {"max-players", QString("Server player limit (1–256, default %1).").arg(DefaultPlayerLimit), "count",
         QString::number(DefaultPlayerLimit)},
    });

    // Detect the server before Qt tries to connect to a display.
    QStringList arguments;
    for (int i = 0; i < argc; ++i)
        arguments << QString::fromLocal8Bit(argv[i]);
    parser.parse(arguments);
    std::unique_ptr<QCoreApplication> app;
    if (parser.isSet("server"))
        app = std::make_unique<QCoreApplication>(argc, argv);
    else
        app = std::make_unique<QApplication>(argc, argv);
    parser.process(*app);

    const auto options = parser.optionNames();
    const bool server = parser.isSet("server"), join = parser.isSet("join");
    const int modes = server + join + parser.isSet("online") + parser.isSet("play") +
                      options.contains("export-game") + options.contains("export-release") +
                      options.contains("scripts");
    if (modes > 1)
        fail("Choose only one launch mode.");
    else if (!server && (parser.isSet("bind") || parser.isSet("world-dir") || parser.isSet("max-players")))
        fail("--bind, --world-dir and --max-players require --server.");
    else if (!join && (parser.isSet("name") || parser.isSet("avatar") || parser.isSet("profile-dir")))
        fail("--name, --avatar and --profile-dir require --join.");
    else if (!server && !join && parser.isSet("port"))
        fail("--port requires --server or --join.");
    else if (parser.positionalArguments().size() > 1)
        fail("Specify only one project.");
    else
        return app;
    return {};
}

int launchGame(const QCommandLineParser &parser, const QString &path) {
    const bool server = parser.isSet("server"),
               exporting = parser.isSet("export-game") || parser.isSet("export-release");
    bool ok;
    const int port = parser.value("port").toInt(&ok);
    if (!ok || port < (server ? 0 : 1) || port > 65535)
        return fail(server ? "--port must be between 0 and 65535." : "--port must be between 1 and 65535.");
    QString error;
    auto project = path.isEmpty() ? std::optional(Project::sample()) : loadProject(path, error);
    if (!project) {
        if (server || exporting)
            return fail(error);
        QMessageBox::critical(nullptr, "Play", error);
        return 1;
    }
    if (server && project->distribution.online)
        return fail("Online exports require the RPG Make TS Server account service. Use rpg-server.");
    if (server)
        return serve(parser, *project, port);
    if (parser.isSet("export-release"))
        return exportRelease(*project, parser.value("export-release"), error) ? 0 : fail(error);
    if (exporting)
        return packageGame(*project, parser.value("export-game"), error) ? 0 : fail(error);
    if (parser.isSet("join")) {
        OnlineOptions options;
        options.host = parser.value("join").trimmed();
        options.name = parser.value("name").trimmed();
        options.graphic = parser.isSet("avatar") ? parser.value("avatar").toInt() : project->graphic;
        options.profileDir = parser.value("profile-dir");
        options.port = port;
        if (options.host.isEmpty())
            return fail("--join requires a server address.");
        if (!validPlayerName(options.name))
            return fail("--name requires 1–16 letters, numbers, underscores or hyphens.");
        if (options.graphic < 1 || options.graphic > 3)
            return fail("--avatar must be 1, 2 or 3.");
        if (parser.isSet("profile-dir") && options.profileDir.isEmpty())
            return fail("--profile-dir requires a directory.");
        playOnline(nullptr, *project, options);
    } else if (parser.isSet("online"))
        multiplayerDialog(nullptr, *project);
    else
        playtest(nullptr, *project);
    return 0;
}
} // namespace rpg
