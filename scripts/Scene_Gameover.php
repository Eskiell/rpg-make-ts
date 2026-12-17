<?php

class Scene_Gameover
{
    public function update(): void
    {
        if (Input::trigger(Input::CONFIRM) || Input::trigger(Input::CANCEL)) {
            Main::$scene = null;
        }
    }

    public function draw(): void
    {
        Graphics::rect(0, 0, 640, 480, '#151125');
        Graphics::text(0, 176, 640, 80, 'Game Over', 40);
        Graphics::text(0, 260, 640, 40, 'Enter to close');
    }
}
