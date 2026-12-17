<?php

class Game_Event extends Game_Character
{
    public int $id, $graphic;
    public bool $solid, $touch;
    public string $name;
    public array $commands = [];
    private string $key;
    private bool $once;
    private int $condition;

    public function __construct(Game_Map $map, array $data)
    {
        $cell = $data['cell'];
        parent::__construct($cell % $map->width, intdiv($cell, $map->width));
        $this->id = $cell + 1;
        $this->key = "$map->mapId/$this->id/A";
        $this->name = $data['name'];
        $this->graphic = $data['graphic'];
        $this->solid = $data['solid'];
        $this->touch = $data['touch'];
        $this->once = $data['once'];
        $this->condition = $data['condition'];
        foreach ($data['commands'] as $row) {
            $this->commands[] = new RPG_EventCommand(...$row);
        }
    }

    public function active(): bool
    {
        if ($this->once && Main::$selfSwitches->get($this->key)) {
            return false;
        }
        return !$this->condition || Main::$switches->get($this->condition);
    }

    public function start(): void
    {
        if (!$this->active()) {
            return;
        }
        if ($this->once) {
            Main::$selfSwitches->set($this->key, true);
        }
        Main::$interpreter->setup($this);
    }
}
