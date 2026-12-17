type Scene = Scene_Map | Scene_Battle | Scene_Item | Scene_Gameover;

class Main {
    static switches: Game_Switches;
    static selfSwitches: Game_Switches;
    static variables: Game_Variables;
    static actors: Record<number, Game_Actor>;
    static party: Game_Party;
    static interpreter: Interpreter;
    static message: Window_Message;
    static map: Game_Map;
    static player: Game_Player;
    static scene: Scene | null;

    static start(): void {
        Main.switches = new Game_Switches();
        Main.selfSwitches = new Game_Switches();
        Main.variables = new Game_Variables();
        Main.actors = {1: new Game_Actor(1)};
        Main.party = new Game_Party();
        Main.interpreter = new Interpreter();
        Main.message = new Window_Message();
        Main.map = new Game_Map();
        const [mapId, x, y] = RPG_Data.system.start;
        Main.map.setup(mapId);
        Main.player = new Game_Player(x, y);
        Main.scene = new Scene_Map();
    }

    // The host calls this once per frame. Return null to exit.
    static frame(pressed: string[], held: string[]): DrawCommand[] | null {
        Graphics.update();
        Input.update(pressed, held);
        Behaviour.beginFrame();

        Main.player.update();
        Main.scene?.update();
        if (Main.scene) Behaviour.updateAll();
        Main.interpreter.update();
        if (Main.scene) Behaviour.lateUpdateAll();

        if (!Main.scene) {
            Behaviour.removeAll();
            return null;
        }
        if (Main.party.allDead() && !(Main.scene instanceof Scene_Gameover)) {
            Main.scene = new Scene_Gameover();
        }
        Main.scene.draw();
        Behaviour.drawAll();
        return Graphics.commands;
    }
}

Main.start();

// Uncomment the next line to test combat immediately with F12.
// battle(1);
