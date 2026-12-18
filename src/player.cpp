#include "online.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QMessageBox>
#include <QTextStream>

#ifndef RPG_MOBILE_BUILD
namespace {
int fail(const QString &message) {
    QTextStream(stderr) << message << Qt::endl;
    return 1;
}
} // namespace
#endif

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QString error;
#ifdef RPG_MOBILE_BUILD
    const auto project = rpg::loadProject(":/Game.rpgw", error);
#else
    QCommandLineParser parser;
    parser.setApplicationDescription("Play the game packaged with RPGPlayer.");
    parser.addHelpOption();
    parser.process(app);
    if (!parser.positionalArguments().isEmpty())
        return fail("RPGPlayer always loads the packaged Game.rpgw.");

    QDir directory(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
    directory.cdUp();
    directory.cdUp();
    directory.cdUp();
#endif
    const auto project = rpg::loadProject(directory.filePath("Game.rpgw"), error);
#endif
    if (!project) {
        QMessageBox::critical(nullptr, "Game.rpgw", error);
        return 1;
    }
    app.setApplicationName(project->title);
    rpg::playPublishedGame(nullptr, *project);
#ifdef RPG_MOBILE_BUILD
    return app.exec();
#else
    return 0;
#endif
}
