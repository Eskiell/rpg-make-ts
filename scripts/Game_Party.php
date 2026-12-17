<?php

class Game_Party
{
    public array $actors;
    public int $gold = 0;
    public int $steps = 0;
    private array $items = [];

    public function __construct()
    {
        $this->actors = [Main::$actors[1]];
    }

    public function gainGold(int $amount): void
    {
        $this->gold = max(0, min($this->gold + $amount, 999_999_999));
    }

    public function loseGold(int $amount): void
    {
        $this->gainGold(-$amount);
    }

    public function itemNumber(int $id): int
    {
        return $this->items[$id] ?? 0;
    }

    public function gainItem(int $id, int $amount = 1): void
    {
        if (!isset(RPG_Data::$items[$id])) {
            throw new InvalidArgumentException("Unknown item $id");
        }
        $this->items[$id] = max(0, $this->itemNumber($id) + $amount);
    }

    public function loseItem(int $id, int $amount = 1): void
    {
        $this->gainItem($id, -$amount);
    }

    public function useItem(int $id, Game_Actor $actor): bool
    {
        if (!$this->itemNumber($id) || !$actor->itemEffect(RPG_Data::$items[$id])) {
            return false;
        }
        $this->loseItem($id);
        return true;
    }

    public function recoverAll(): void
    {
        foreach ($this->actors as $actor) {
            $actor->recoverAll();
        }
    }

    public function allDead(): bool
    {
        foreach ($this->actors as $actor) {
            if (!$actor->dead()) {
                return false;
            }
        }
        return true;
    }
}
