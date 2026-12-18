#include "package.h"
#include "art.h"
#include "scripts.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QUrl>
#include <algorithm>
#include <filesystem>

namespace rpg {
namespace fs = std::filesystem;
namespace {
QString hostPlatform() {
#ifdef Q_OS_MACOS
    return "macos-" + QSysInfo::buildCpuArchitecture();
#elif defined(Q_OS_WIN)
    return "windows-" + QSysInfo::buildCpuArchitecture();
#else
    return "linux-" + QSysInfo::buildCpuArchitecture();
#endif
}

QString executable(const QString &id) {
    if (id.startsWith("macos-"))
        return "RPGPlayer.app";
    return id.startsWith("windows-") ? "RPGPlayer.exe" : "RPGPlayer";
}

QString nativePlayer() {
    QDir dir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
    if (dir.exists("../Helpers/RPGPlayer.app"))
        dir.cd("../Helpers");
    else if (dir.dirName() == "MacOS")
        dir.cd("../../..");
#endif
    return dir.exists(executable(hostPlatform())) ? dir.absolutePath() : QString();
}

QString platformTemplate(const QString &id) {
    const QDir app(QCoreApplication::applicationDirPath());
    QStringList locations{platformFolder(), app.filePath("platforms")};
#ifdef Q_OS_MACOS
    locations << app.filePath("../Resources/platforms") << app.filePath("../../../platforms");
#endif
    for (const auto &base : locations) {
        QDir dir(base + "/" + id);
        QFile metadata(dir.filePath("runtime.json"));
        if (!metadata.open(QFile::ReadOnly) || metadata.size() > 4096)
            continue;
        const auto info = QJsonDocument::fromJson(metadata.readAll()).object();
        if (info["platform"] != id || info["version"] != RPG_VERSION || !dir.exists(executable(id)))
            continue;
        if (id.startsWith("windows-") &&
            (!dir.exists("Qt6Core.dll") || !dir.exists("Qt6Gui.dll") || !dir.exists("Qt6Widgets.dll") ||
             !dir.exists("Qt6Network.dll") || !dir.exists("platforms/qwindows.dll") ||
             (!dir.exists("tls/qschannelbackend.dll") && !dir.exists("tls/qopensslbackend.dll"))))
            continue;
        if (id.startsWith("linux-") &&
            (!dir.exists("plugins/platforms/libqxcb.so") || !dir.exists("plugins/tls/libqopensslbackend.so")))
            continue;
        return dir.absolutePath();
    }
    return {};
}

ClientPlatform resolvePlatform(const QString &id) {
    for (const auto &target : clientPlatforms())
        if (target.id == (id.isEmpty() ? hostPlatform() : id))
            return target;
    return {};
}

bool fail(QString &error, const QString &message) {
    error = message;
    return false;
}

fs::path native(const QString &path) {
#ifdef Q_OS_WIN
    return fs::path(path.toStdWString());
#else
    return fs::path(QFile::encodeName(path).constData());
#endif
}

bool writeFile(const QString &path, const QByteArray &data, bool executable = false) {
    QFile output(path);
    if (!output.open(QFile::WriteOnly | QFile::NewOnly) || output.write(data) != data.size() ||
        !output.flush())
        return false;
    if (executable &&
        !output.setPermissions(output.permissions() | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther))
        return false;
    return true;
}

bool copyMobileProject(const Project &game, const QDir &folder, QString &error) {
    // Transpile once in the editor. Keep the phone's stack and memory free for gameplay.
    QJsonObject scripts;
    if (const auto issue = compileMobileScripts(game, scripts))
        return fail(error, issue.describe(game.scripts));
    if (!writeFile(folder.filePath("Scripts.json"), QJsonDocument(scripts).toJson(QJsonDocument::Compact)))
        return fail(error, "Cannot export compiled game scripts.");

    // Only ship the player sources and verified runtime bundled at build time.
    const QDir base(":/mobile-kit");
    QDirIterator files(base.path(), QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const auto file = files.next();
        const auto name = base.relativeFilePath(file);
        QFile input(file);
        if (!folder.mkpath(QFileInfo(name).path()) || !input.open(QFile::ReadOnly) ||
            !writeFile(folder.filePath(name), input.readAll(), name == "Build.command"))
            return fail(error, "Cannot export mobile project file " + name);
    }
    if (!folder.exists("CMakeLists.txt") || !folder.exists("src/player.cpp") ||
        !folder.exists("vendor/quickjs.tar.xz"))
        return fail(error, "The mobile player kit is incomplete.");

    // Bracket arguments keep CMake expressions in the title literal.
    auto displayName = game.title.simplified().left(100);
    displayName.remove(QRegularExpression(R"([\x00-\x1f\x{fffe}\x{ffff}])"));
    const auto title = displayName.isEmpty() ? QByteArray("RPG Game") : displayName.toUtf8();
    QByteArray delimiter;
    while (title.contains("]" + delimiter))
        delimiter += '=';
    const auto &d = game.distribution;
    const auto appId = d.appId.isEmpty() ? defaultAppId(game) : d.appId;
    if (!validAppId(appId))
        return fail(error, "Choose a valid mobile app ID.");
    QByteArray config = "set(RPG_PLATFORM " + d.platform.toUtf8() + ")\n";
    config += "set(RPG_APP_ID " + appId.toUtf8() + ")\n";
    config += "set(RPG_GAME_TITLE [" + delimiter + "[" + title + "]" + delimiter + "])\n";
    config += d.online ? "set(RPG_ONLINE ON)\n" : "set(RPG_ONLINE OFF)\n";
    config += "set(RPG_VERSION 1.0.0)\n";
    if (!writeFile(folder.filePath("GameConfig.cmake"), config))
        return fail(error, "Cannot write the mobile build settings.");

    QImage icon(1024, 1024, QImage::Format_RGB32);
    QPainter painter(&icon);
    QLinearGradient sky(0, 0, 0, 1024);
    sky.setColorAt(0, QColor("#183462"));
    sky.setColorAt(1, QColor("#47afa4"));
    painter.fillRect(icon.rect(), sky);
    painter.drawImage(QRect(128, 128, 768, 768), sprite(game.graphic));
    painter.end();
    return icon.save(folder.filePath("Icon.png")) || fail(error, "Cannot write the mobile game icon.");
}

bool copyClient(const Project &project, const ClientPlatform &target, const QDir &folder, QString &error) {
    if (!target.available())
        return fail(error, "Install a compatible player for the selected platform.");
    Project game = project;
    game.prefabs.clear();
    game.distribution.includeServer = false;
    game.distribution.platform = target.id;
    if (!saveProject(game, folder.filePath("Game.rpgw"), error))
        return false;
    if (mobilePlatform(target.id))
        return copyMobileProject(game, folder, error);

    const QDir source(target.directory);
    const auto player = executable(target.id);
    // The native build folder also contains the editor, server and local test data.
    // Copy its player alone. A versioned platform template contains its own runtime.
    if (target.native || target.id.startsWith("macos-")) {
        std::error_code ec;
        fs::copy(native(source.filePath(player)), native(folder.filePath(player)),
                 fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
        if (ec)
            return fail(error, QString::fromStdString(ec.message()));
    } else {
        if (folder.absolutePath().startsWith(source.absolutePath() + "/"))
            return fail(error, "Choose an output folder outside the player template.");
        QDirIterator entries(source.path(), QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::System,
                             QDirIterator::Subdirectories);
        while (entries.hasNext()) {
            const auto file = entries.nextFileInfo();
            const auto relative = source.relativeFilePath(file.filePath());
            if (relative == "runtime.json")
                continue;
            if (file.isSymLink() || relative == "Game.rpgw" || file.fileName() == "admin.token" ||
                file.suffix() == "key" || file.suffix() == "rpgw")
                return fail(error, "The player template contains unexpected files. Reinstall the template.");
            if (file.isDir()) {
                if (!folder.mkpath(relative))
                    return fail(error, "Cannot create a runtime directory.");
            } else if (!file.isFile() || !QFile::copy(file.filePath(), folder.filePath(relative)))
                return fail(error, "Cannot copy " + relative + " from the selected platform.");
        }
    }
    return true;
}

#ifdef Q_OS_MACOS
bool copyLocalServer(const Project &game, const QDir &dest, QString &error) {
    const QDir app(QCoreApplication::applicationDirPath());
    const QString engine = "../Helpers/RPGMakeTSServer";
    if (!app.exists(engine))
        return true; // The unbundled development build exports only the Linux service.
    if (!dest.mkpath("macOS/bin") ||
        !QFile::copy(app.filePath(engine), dest.filePath("macOS/bin/RPGMakeTSServer")))
        return fail(error, "Cannot copy the macOS server.");
    std::error_code ec;
    fs::copy(native(app.filePath("../Frameworks")), native(dest.filePath("macOS/Frameworks")),
             fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    if (ec)
        return fail(error, "Cannot copy the server's macOS frameworks.");
    const QUrl site(game.distribution.accountUrl);
    const auto script = QString(R"sh(#!/bin/sh
set -eu
cd "$(dirname "$0")"
# Finder may start Terminal with only the system Python, which can lack scrypt.
for python in python3 /opt/homebrew/bin/python3 /usr/local/bin/python3; do
    if "$python" -c "from hashlib import scrypt" 2>/dev/null; then
        break
    fi
done
if ! "$python" -c "from hashlib import scrypt" 2>/dev/null; then
    echo "Install Python 3.10 or later with OpenSSL support to host an online game." >&2
    exit 1
fi
world="$HOME/Library/Application Support/RPG Make TS/Server/%1"
echo "Copy the key from admin.token into the dashboard. Press Control+C here to stop."
exec "$python" server/panel.py --engine macOS/bin/RPGMakeTSServer --world-dir "$world" \
    --port %2 --account-port %3 --panel-port "${RPG_PANEL_PORT:-0}" --open-browser server/project/Game.rpgw
)sh")
                            .arg(game.worldId)
                            .arg(game.distribution.port)
                            .arg(site.scheme() == "http" ? site.port(80) : 8089);
    return writeFile(dest.filePath("Start Server.command"), script.toUtf8(), true) ||
           fail(error, "Cannot write the macOS server launcher.");
}
#endif

bool copyServer(const Project &project, const QDir &root, QString &error) {
    const auto &settings = project.distribution;
    const QDir base(":/server-kit");
    const QDir dest(root.filePath("Server"));
    if (!dest.mkpath("server/project") ||
        !QFile::copy(root.filePath("Client/Game.rpgw"), dest.filePath("server/project/Game.rpgw")))
        return fail(error, "Cannot create the server project.");
    // The container's unprivileged runtime user needs to read this exported game.
    const auto path = dest.filePath("server/project/Game.rpgw");
    if (!QFile::setPermissions(path,
                               QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther))
        return fail(error, "Cannot grant the server read access to the game export.");
    // This resource comes from the build-time allowlist, never a running server's directory.
    QDirIterator it(base.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const auto path = it.next();
        const auto relative = base.relativeFilePath(path);
        QFile source(path);
        if (!source.open(QFile::ReadOnly) || !dest.mkpath(QFileInfo(relative).path()))
            return fail(error, "Cannot open the bundled server kit.");
        auto contents = source.readAll();
        if (relative == "server/compose.yaml") {
            contents.replace("${RPG_GAME_PORT:-42770}",
                             "${RPG_GAME_PORT:-" + QByteArray::number(settings.port) + "}");
            const auto accounts = QUrl(settings.accountUrl);
            if (accounts.scheme() == "http")
                contents.replace("${RPG_ACCOUNT_PORT:-8089}",
                                 "${RPG_ACCOUNT_PORT:-" + QByteArray::number(accounts.port(80)) + "}");
        }
        if (!writeFile(dest.filePath(relative), contents,
                       relative == "server/manage.sh" || relative == "server/panel.py"))
            return fail(error, "Cannot write server file " + relative);
    }
    if (!dest.exists("server/manage.sh") || !dest.exists(".dockerignore") ||
        !dest.exists("server/web/register.html") || !dest.exists("server/web/index.html"))
        return fail(error, "The bundled server kit is incomplete.");
#ifdef Q_OS_MACOS
    if (!copyLocalServer(project, dest, error))
        return false;
#endif
    const auto guide =
        QString("# Your game server\n\n"
                "Keep this directory private. For mobile, build and distribute the app using "
                "`Client/README.md`. For desktop, distribute the Client folder.\n\n"
                "If this folder includes `Start Server.command`, double-click it on macOS with Python 3.10+ "
                "to host a local JSON world. Use a client exported for 127.0.0.1 for this local test.\n\n"
                "The exported game is already installed at `server/project/Game.rpgw`. On Linux with Docker "
                "Compose and OpenSSL, run these commands from this directory.\n\n"
                "```sh\n./server/manage.sh build\n./server/manage.sh up\n./server/manage.sh key\n```\n\n"
                "The client connects to `%1` on TCP port %2. Player registration uses %3/register. "
                "The admin panel is private at http://127.0.0.1:8088/. Credentials are generated at first "
                "launch. "
                "Use a trusted VPN or an SSH tunnel for the game and administrative traffic. "
                "For HTTPS, forward only the account site to 127.0.0.1:8089 using your TLS reverse proxy. "
                "See [the deployment guide](server/README.md) before accepting players.\n")
            .arg(settings.host)
            .arg(settings.port)
            .arg(settings.accountUrl);
    return writeFile(dest.filePath("README.md"), guide.toUtf8()) ||
           fail(error, "Cannot write the server guide.");
}

bool package(const Project &project, const QString &folder, bool release, QString &error) {
    error.clear();
    const QFileInfo destination(folder);
    if (folder.trimmed().isEmpty() || destination.exists() || destination.isSymLink() ||
        destination.fileName().isEmpty())
        return fail(error, "Choose a new folder name. Existing folders and files are left unchanged.");
    const auto &settings = project.distribution;
    if (const auto issue = distributionError(settings); !issue.isEmpty())
        return fail(error, issue);
    if (auto issue = checkProjectScripts(project))
        return fail(error, issue.describe(project.scripts));
    const auto target = resolvePlatform(release ? settings.platform : QString());
    QTemporaryDir staging(destination.dir().absoluteFilePath(".rpgmake-XXXXXX"));
    if (!staging.isValid())
        return fail(error, "Cannot create a temporary folder. Check the parent folder and permissions.");
    QDir root(staging.path());
    if (release && !root.mkdir("Client"))
        return fail(error, "Cannot create the client folder.");
    const auto client = release ? QDir(root.filePath("Client")) : root;
    if (!copyClient(project, target, client, error))
        return false;
    if (release && settings.online && settings.includeServer && !copyServer(project, root, error))
        return false;
    if (!QDir().rename(staging.path(), destination.absoluteFilePath()))
        return fail(error, "Could not create the game folder. Choose a new name and try again.");
    staging.setAutoRemove(false);
    return true;
}
} // namespace

QString platformFolder() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
        .filePath("RPG Make TS/Platforms");
}
QList<ClientPlatform> clientPlatforms() {
    QList<ClientPlatform> platforms{{"macos-arm64", "macOS  ·  Apple silicon", {}},
                                    {"windows-x86_64", "Windows  ·  x64", {}},
                                    {"linux-x86_64", "Linux  ·  x64", {}},
                                    {"linux-arm64", "Linux  ·  ARM64", {}},
                                    {"ios", "iOS  ·  iPhone & iPad", ":/mobile-kit"},
                                    {"android", "Android  ·  ARM64", ":/mobile-kit"}};
    for (auto &entry : platforms) {
        if (mobilePlatform(entry.id))
            continue;
        entry.directory = platformTemplate(entry.id);
        if (!entry.available() && entry.id == hostPlatform()) {
            entry.directory = nativePlayer();
            entry.native = entry.available();
        }
    }
    const auto host = std::find_if(platforms.begin(), platforms.end(),
                                   [](const auto &entry) { return entry.id == hostPlatform(); });
    if (host != platforms.end())
        std::rotate(platforms.begin(), host, host + 1);
    return platforms;
}

QString defaultAppId(const Project &project) {
    return "studio.rpgmakets.game" + project.worldId.left(8);
}

QString distributionError(const Distribution &d) {
    if (mobilePlatform(d.platform)) {
        if (!d.appId.isEmpty() && !validAppId(d.appId))
            return "Use a reverse-domain app ID such as com.example.mygame.";
        if (!d.touch.valid())
            return "Choose valid touch controls with three different button bindings.";
    }
    if (!d.online)
        return {};
    if (!validServerHost(d.host))
        return "Enter a server IP or hostname without a protocol, port or path.";
    if (d.port < 1 || d.port > 65535)
        return "Choose a game port between 1 and 65535.";
    if (!validAccountUrl(d.accountUrl))
        return "Use an HTTPS origin, or HTTP on localhost for testing. Omit paths and credentials.";
    const QUrl site(d.accountUrl);
    if (d.includeServer && (d.port == 8088 || d.port == (site.scheme() == "http" ? site.port(80) : 8089) ||
                            (site.scheme() == "http" && site.port(80) == 8088)))
        return "Choose different ports for the game, player accounts and administration (8088).";
    return {};
}

bool exportRelease(const Project &project, const QString &folder, QString &error) {
    return package(project, folder, true, error);
}
bool packageGame(const Project &project, const QString &folder, QString &error) {
    return package(project, folder, false, error);
}
} // namespace rpg
