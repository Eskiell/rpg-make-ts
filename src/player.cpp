#include "dialogs.h"
#include "scripts.h"
#include <QApplication>
#include <QDir>
#include <QMessageBox>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QDir directory(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
    directory.cdUp();
    directory.cdUp();
    directory.cdUp();
#endif
    QString error;
    auto project = rpg::loadProject(directory.filePath("Game.rpgw"), error);
    if (!project) {
        QMessageBox::critical(nullptr, "Game.rpgw", error);
        return 1;
    }
    QApplication::setApplicationName(project->title);
    rpg::playtest(nullptr, *project);
}
