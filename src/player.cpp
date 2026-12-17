#include "onlinecli.h"
#include <QDir>

int main(int argc, char **argv) {
    QCommandLineParser parser;
    parser.setApplicationDescription("Play or host the packaged RPG Make TS game.");
    auto app = rpg::gameApplication(argc, argv, parser);
    if (!app)
        return 1;
    QDir directory(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
    directory.cdUp();
    directory.cdUp();
    directory.cdUp();
#endif
    return rpg::launchGame(parser, directory.filePath("Game.rpgw"), true);
}
