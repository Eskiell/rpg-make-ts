<?php

class Game_Actor extends Game_Battler
{
    public int $graphic;

    public function __construct(public int $id)
    {
        $hero = RPG_Data::$system;
        parent::__construct($hero['hero'], $hero['hp'], $hero['attack']);
        $this->graphic = $hero['graphic'];
    }

    // Change 1 to 2 to double the hero's damage.
    public function attackDamage(Game_Battler $target): int
    {
        return parent::attackDamage($target) * 1;
    }
}
