<?php

class RPG_Item
{
    public function __construct(public int $id, public string $name, public int $healing) {}
}

class RPG_Enemy
{
    public function __construct(
        public int $id,
        public string $name,
        public int $maxHp,
        public int $attack,
        public int $gold
    ) {}
}

class RPG_EventCommand
{
    public function __construct(
        public int $code,
        public string $text = '',
        public int $value = 0,
        public int $x = 0,
        public int $y = 0,
        public bool $enabled = true
    ) {}
}

class RPG_Data
{
    public static array $system;
    public static array $items = [];
    public static array $enemies = [];
    public static array $maps = [];
    public static array $passages;

    public static function load(array $data): void
    {
        self::$system = $data;
        self::$passages = $data['passage'];
        foreach ($data['items'] as $index => $row) {
            self::$items[$index + 1] = new RPG_Item($index + 1, ...$row);
        }
        foreach ($data['enemies'] as $index => $row) {
            self::$enemies[$index + 1] = new RPG_Enemy($index + 1, ...$row);
        }
        foreach ($data['maps'] as $map) {
            self::$maps[$map['id']] = $map;
        }
    }
}

RPG_Data::load($data_project);
