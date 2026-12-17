<?php

class Scene_Battle
{
    public Game_Enemy $enemy;
    private Game_Actor $actor;
    private Spriteset_Map $background;
    private Window_Status $status;
    private Window_Base $window;

    public function __construct(int $enemyId)
    {
        $this->enemy = new Game_Enemy($enemyId);
        $this->actor = Main::$player->actor();
        $this->background = new Spriteset_Map();
        $this->status = new Window_Status();
        $this->window = new Window_Base(70, 285, 500, 128);
    }

    public function update(): void
    {
        if (Input::trigger(Input::CANCEL)) {
            Main::$scene = null;
        } elseif (Input::trigger(Input::MENU)) {
            Main::$scene = new Scene_Item($this);
        } elseif (Input::trigger(Input::CONFIRM)) {
            $this->playerTurn();
        }
    }

    public function playerTurn(): void
    {
        $this->enemy->attackEffect($this->actor);
        if ($this->enemy->dead()) {
            $this->victory();
        } else {
            $this->enemyTurn();
        }
    }

    public function enemyTurn(): void
    {
        $this->actor->attackEffect($this->enemy);
    }

    public function victory(): void
    {
        $gold = $this->enemy->gold;
        Main::$party->gainGold($gold);
        Main::$message->show("Defeated {$this->enemy->name}! Received $gold gold.");
        Main::$scene = new Scene_Map();
    }

    public function draw(): void
    {
        $this->background->drawMap();
        Graphics::rect(0, 0, 640, 480, '#0e1627', 104);
        $this->status->draw();
        Graphics::sprite($this->enemy->graphic, 248, 120, 144);
        $this->window->drawBackground();
        $enemy = $this->enemy;
        $this->window->drawText(15, 39, "$enemy->name     HP $enemy->hp", 21);
        $this->window->drawText(67, 40, 'Enter   Attack                 I   Inventory');
    }
}
