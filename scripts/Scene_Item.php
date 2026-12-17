<?php

class Scene_Item
{
    private Window_Item $window;

    public function __construct(private object $previous)
    {
        $this->window = new Window_Item();
    }

    public function update(): void
    {
        $this->window->update();
        if (Input::trigger(Input::CANCEL) || Input::trigger(Input::MENU)) {
            Main::$scene = $this->previous;
        } elseif (Input::trigger(Input::CONFIRM)) {
            if (Main::$party->useItem($this->window->index, Main::$player->actor())) {
                Main::$scene = $this->previous;
                if ($this->previous instanceof Scene_Battle) {
                    $this->previous->enemyTurn();
                }
            }
        }
    }

    public function draw(): void
    {
        $this->previous->draw();
        $this->window->draw();
    }
}
