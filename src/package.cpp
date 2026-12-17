#include "scripts.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <filesystem>

namespace rpg {
namespace fs = std::filesystem;
bool packageGame(const Project &p, const QString &folder, QString &error) {
    const QFileInfo destination(folder);
    if (destination.exists() || destination.isSymLink() || destination.fileName().isEmpty()) {
        error = "Choose a new folder name. Existing folders and files are left unchanged.";
        return false;
    }
    if (auto issue = checkProjectScripts(p)) {
        error = issue.describe(p.scripts);
        return false;
    }
    QDir dir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
    QString player = "RPGPlayer.app";
    if (!dir.cd("../Helpers") || !dir.exists(player)) {
        dir = QDir(QCoreApplication::applicationDirPath());
        if (dir.dirName() == "MacOS")
            dir.cd("../../..");
    }
#elif defined(Q_OS_WIN)
    QString player = "RPGPlayer.exe";
#else
    QString player = "RPGPlayer";
#endif
    if (!dir.exists(player)) {
        error = "Could not find the RPGPlayer build next to the editor.";
        return false;
    }
    QTemporaryDir staging(destination.dir().absoluteFilePath(".rpgmake-XXXXXX"));
    if (!staging.isValid()) {
        error = staging.errorString();
        return false;
    }
    auto game = p;
    game.prefabs.clear();
    if (!saveProject(game, staging.filePath("Game.rpgw"), error))
        return false;
    auto native = [](const QString &path) {
#ifdef Q_OS_WIN
        return fs::path(path.toStdWString());
#else
        return fs::path(QFile::encodeName(path).toStdString());
#endif
    };
    std::error_code ec;
    fs::copy(native(dir.absoluteFilePath(player)), native(staging.filePath(player)),
             fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    if (ec) {
        error = QString::fromStdString(ec.message());
        return false;
    }
    if (!QDir().rename(staging.path(), destination.absoluteFilePath())) {
        error = "Could not create the game folder. Check the destination and try again.";
        return false;
    }
    staging.setAutoRemove(false);
    return true;
}
} // namespace rpg
