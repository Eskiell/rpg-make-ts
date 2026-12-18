#include "editor.h"
#include "onlinecli.h"
#include <QTimer>

int main(int argc, char **argv) {
    QCommandLineParser parser;
    parser.setApplicationDescription("Create and play tile-based RPGs.");
    parser.addOption({"scripts", "Open the project's TypeScript editor on startup."});
    parser.addOption({"export-game", "Write a new game folder with the player and project.", "folder"});
    parser.addOption({"export-release", "Package a release using the project's export settings.", "folder"});
    parser.addPositionalArgument("project", "Optional RPG Make TS project.", "[project.rpgw]");
    auto app = rpg::gameApplication(argc, argv, parser);
    if (!app)
        return 1;
    app->setApplicationName("RPG Make TS");
    app->setOrganizationName("RPG Make TS");
    if (!parser.isSet("server"))
        rpg::styleEditor();
    const auto path = parser.positionalArguments().value(0);
    if (parser.isSet("server") || parser.isSet("play") || parser.isSet("online") || parser.isSet("join") ||
        parser.isSet("export-game") || parser.isSet("export-release"))
        return rpg::launchGame(parser, path);
    rpg::Editor editor;
    if (!path.isEmpty())
        editor.open(path);
    editor.show();
    if (parser.isSet("scripts"))
        QTimer::singleShot(0, &editor, &rpg::Editor::openScripts);
    return app->exec();
}
