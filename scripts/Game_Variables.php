<?php

class Game_Variables
{
    private array $data = [];

    public function get(int $id): mixed
    {
        return $this->data[$id] ?? 0;
    }

    public function set(int $id, mixed $value): void
    {
        $this->data[$id] = $value;
    }

    public function add(int $id, int $amount = 1): int
    {
        return $this->data[$id] = $this->get($id) + $amount;
    }
}
