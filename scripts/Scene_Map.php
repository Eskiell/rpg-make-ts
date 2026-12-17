<?php

class Scene_Map
{
    private Spriteset_Map $sprites;
    private Window_Status $status;

    public function __construct()
    {
        $this->sprites = new Spriteset_Map();
        $this->status = new Window_Status();
    }

    public function update(): void
    {
        if (Input::trigger(Input::CANCEL)) {
            Main::$scene = null;
        } elseif (Main::$message->visible()) {
            if (Input::trigger(Input::CONFIRM)) {
                Main::$message->advance();
            }
        } elseif (Input::trigger(Input::MENU)) {
            Main::$scene = new Scene_Item($this);
        } elseif (Input::trigger(Input::CONFIRM)) {
            Main::$player->interact();
        } elseif ($direction = Input::dir4()) {
            Main::$player->moveStraight($direction);
        }
    }

    public function draw(): void
    {
        $this->sprites->draw();
        $this->status->draw();
        if (Main::$message->visible()) {
            Main::$message->draw();
        }
    }
}
