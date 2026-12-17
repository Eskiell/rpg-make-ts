<?php

class Game_Map
{
    public int $mapId, $width, $height;
    public string $name;
    public array $events;
    private array $layers;

    public function setup(int $id): void
    {
        $map = RPG_Data::$maps[$id] ?? throw new InvalidArgumentException("Unknown map $id");
        $this->mapId = $id;
        $this->name = $map['name'];
        $this->width = $map['width'];
        $this->height = $map['height'];
        $this->layers = [];
        foreach ($map['runs'] as $runs) {
            $tiles = [];
            for ($i = 0; $i < count($runs); $i += 2) {
                for ($j = 0; $j < $runs[$i + 1]; $j++) {
                    $tiles[] = $runs[$i];
                }
            }
            $this->layers[] = $tiles;
        }
        $this->events = [];
        foreach ($map['events'] as $event) {
            $this->events[$event['cell']] = new Game_Event($this, $event);
        }
    }

    // Changes last for this game session, including return visits to this map.
    public function setFog(int $opacity, int $x = 12, int $y = 0, int $zoom = 100): void
    {
        $fx = &RPG_Data::$maps[$this->mapId]['effects'];
        $fx['fogOpacity'] = max(0, min(100, $opacity));
        $fx['fogX'] = max(-200, min(200, $x));
        $fx['fogY'] = max(-200, min(200, $y));
        $fx['fogZoom'] = max(25, min(400, $zoom));
    }

    public function setParticles(string $type, int $count = 90, int $wind = 0, int $speed = 100): void
    {
        if (!in_array($type, ['none', 'rain', 'snow', 'fireflies', 'embers', 'leaves'], true)) {
            throw new InvalidArgumentException("Unknown particle type $type");
        }
        $fx = &RPG_Data::$maps[$this->mapId]['effects'];
        $fx['particles'] = $type;
        $fx['count'] = max(0, min(500, $count));
        $fx['wind'] = max(-200, min(200, $wind));
        $fx['speed'] = max(0, min(300, $speed));
    }

    public function valid(int $x, int $y): bool
    {
        return $x >= 0 && $y >= 0 && $x < $this->width && $y < $this->height;
    }

    public function tileId(int $x, int $y, int $layer): int
    {
        return $this->valid($x, $y) ? $this->layers[$layer][$y * $this->width + $x] : 0;
    }

    public function eventAt(int $x, int $y): ?Game_Event
    {
        if (!$this->valid($x, $y)) {
            return null;
        }
        $event = $this->events[$y * $this->width + $x] ?? null;
        return $event?->active() ? $event : null;
    }

    // Passage 2 defers to the next layer below.
    public function passable(int $x, int $y): bool
    {
        foreach ([2, 1, 0] as $layer) {
            $tile = $this->tileId($x, $y, $layer);
            if ($tile && RPG_Data::$passages[$tile] !== 2) {
                return RPG_Data::$passages[$tile] === 0;
            }
        }
        return $this->tileId($x, $y, 0) !== 0;
    }
}
