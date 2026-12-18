#include "project.h"
#include <QFile>
#include <QResource>

static bool initializeScripts() {
    Q_INIT_RESOURCE(game_scripts);
    return true;
}

namespace rpg {
Script scriptTemplate(const QString &name) {
    static const bool initialized = initializeScripts();
    Q_UNUSED(initialized);
    QFile source(":/scripts/" + name + ".ts");
    if (!source.open(QIODevice::ReadOnly))
        qFatal("Missing TypeScript template: %s", qPrintable(name));
    return {name, QString::fromUtf8(source.readAll())};
}

QList<Script> starterScripts() {
    static const auto scripts = [] {
        auto example = scriptTemplate("Regeneration");
        example.enabled = false;
        QList<Script> result{scriptTemplate("Behaviour"), example, scriptTemplate("Online"),
                             scriptTemplate("LoginScreen")};
        for (auto name :
             {"Game_Party",     "Game_Battler",   "Game_Actor",     "Game_Enemy",  "Game_Switches",
              "Game_Variables", "Game_Character", "Game_Player",    "Game_Map",    "Game_Event",
              "Interpreter",    "RPG_Data",       "Input",          "Graphics",    "Spriteset_Map",
              "Window_Base",    "Window_Status",  "Window_Message", "Window_Item", "Scene_Map",
              "Scene_Battle",   "Scene_Item",     "Scene_Gameover", "Main"})
            result.append(scriptTemplate(name));
        return result;
    }();
    return scripts;
}
} // namespace rpg
