<?php

class Game_Battler
{
    public int $hp;

    public function __construct(
        public string $name,
        public int $maxHp,
        public int $attack
    ) {
        $this->hp = $maxHp;
    }

    public function changeHp(int $amount): void
    {
        $this->hp = max(0, min($this->hp + $amount, $this->maxHp));
    }

    public function dead(): bool
    {
        return $this->hp <= 0;
    }

    public function recoverAll(): void
    {
        $this->hp = $this->maxHp;
    }

    // All normal attacks start with this formula.
    public function attackDamage(Game_Battler $target): int
    {
        return max(1, $this->attack);
    }

    public function attackEffect(Game_Battler $attacker): int
    {
        $damage = $attacker->attackDamage($this);
        $this->changeHp(-$damage);
        return $damage;
    }

    public function itemEffect(RPG_Item $item): bool
    {
        if ($this->hp >= $this->maxHp) {
            return false;
        }
        $this->changeHp($item->healing);
        return true;
    }
}
