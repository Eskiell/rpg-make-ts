<?php

class Game_Enemy extends Game_Battler
{
    public int $gold;
    public int $graphic = 6;

    public function __construct(public int $id)
    {
        $enemy = RPG_Data::$enemies[$id] ?? throw new InvalidArgumentException("Unknown enemy $id");
        parent::__construct($enemy->name, $enemy->maxHp, $enemy->attack);
        $this->gold = $enemy->gold;
    }
}
