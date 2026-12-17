<?php

class Main
{
    public static Game_Switches $switches, $selfSwitches;
    public static Game_Variables $variables;
    public static array $actors;
    public static Game_Party $party;
    public static Interpreter $interpreter;
    public static Window_Message $message;
    public static Game_Map $map;
    public static Game_Player $player;
    public static ?object $scene;

    public static function start(): void
    {
        self::$switches = new Game_Switches();
        self::$selfSwitches = new Game_Switches();
        self::$variables = new Game_Variables();
        self::$actors = [1 => new Game_Actor(1)];
        self::$party = new Game_Party();
        self::$interpreter = new Interpreter();
        self::$message = new Window_Message();
        self::$map = new Game_Map();
        [$mapId, $x, $y] = RPG_Data::$system['start'];
        self::$map->setup($mapId);
        self::$player = new Game_Player($x, $y);
        self::$scene = new Scene_Map();
    }

    // The host calls this once per frame. Return null to exit.
    public static function frame(array $pressed, array $held): ?array
    {
        Graphics::update();
        Input::update($pressed, $held);
        Behaviour::beginFrame();

        self::$player->update();
        self::$scene?->update();
        if (self::$scene) {
            Behaviour::updateAll();
        }
        self::$interpreter->update();
        if (self::$scene) {
            Behaviour::lateUpdateAll();
        }

        if (!self::$scene) {
            Behaviour::removeAll();
            return null;
        }
        if (self::$party->allDead() && !(self::$scene instanceof Scene_Gameover)) {
            self::$scene = new Scene_Gameover();
        }
        self::$scene->draw();
        Behaviour::drawAll();
        return Graphics::$commands;
    }
}

Main::start();

// Uncomment the next line to test combat immediately with F12.
// battle(1);
