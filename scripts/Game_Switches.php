<?php

class Game_Switches
{
    private array $data = [];

    public function get(int|string $id): bool
    {
        return $this->data[$id] ?? false;
    }

    public function set(int|string $id, bool $value): void
    {
        $this->data[$id] = $value;
    }
}
