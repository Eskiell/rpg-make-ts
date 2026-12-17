<?php

class Window_Status extends Window_Base
{
    public function __construct()
    {
        parent::__construct(12, 12, 324, 36);
    }

    public function draw(): void
    {
        $actor = Main::$player->actor();
        $gold = Main::$party->gold;
        $this->drawBackground();
        $this->drawText(0, 36, "$actor->name     HP $actor->hp / $actor->maxHp      $gold G", 15);
    }
}
