#include "dialogs.h"
#include "editor.h"
#include "scripts.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QTimer>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("RPG Make PHP");
    QApplication::setOrganizationName("RPG Make PHP");
    rpg::styleEditor();
    QCommandLineParser parser;
    parser.setApplicationDescription("Create and play tile-based RPGs.");
    parser.addHelpOption();
    parser.addOption({"play", "Play a project without opening the editor."});
    parser.addOption({"scripts", "Open the project's PHP script editor on startup."});
    parser.addOption({"export-game", "Write a new game folder with the player and project.", "folder"});
    parser.addPositionalArgument("project", "Optional RPG Make PHP project.", "[project.rpgw]");
    parser.process(app);
    const auto path = parser.positionalArguments().value(0);
    if (parser.isSet("export-game")) {
        QString error;
        auto project = path.isEmpty() ? std::optional(rpg::Project::sample()) : rpg::loadProject(path, error);
        if (project && rpg::packageGame(*project, parser.value("export-game"), error))
            return 0;
        qCritical().noquote() << error;
        return 1;
    }
    if (parser.isSet("play")) {
        QString error;
        auto project = path.isEmpty() ? std::optional(rpg::Project::sample()) : rpg::loadProject(path, error);
        if (!project) {
            QMessageBox::critical(nullptr, "Play", error);
            return 1;
        }
        rpg::playtest(nullptr, *project);
        return 0;
    }
    rpg::Editor editor;
    if (!path.isEmpty())
        editor.open(path);
    editor.show();
    if (parser.isSet("scripts"))
        QTimer::singleShot(0, &editor, &rpg::Editor::openScripts);
    return app.exec();
}
