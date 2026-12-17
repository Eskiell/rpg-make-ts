<?php

class Game_Player extends Game_Character
{
    public bool $through = false;

    public function actor(): Game_Actor
    {
        return Main::$party->actors[0];
    }

    public function transfer(
        int $mapId, int $x, int $y, ?string $transition = null, int $duration = 600
    ): void {
        $map = RPG_Data::$maps[$mapId] ?? null;
        if (!$map || $x < 0 || $y < 0 || $x >= $map['width'] || $y >= $map['height']) {
            throw new InvalidArgumentException("Invalid destination on map $mapId");
        }
        if (Main::$map->mapId !== $mapId) {
            if ($transition !== null && !in_array($transition, ['instant', 'fade', 'white', 'crossfade', 'wipe', 'iris'], true)) {
                throw new InvalidArgumentException("Unknown transition $transition");
            }
            Graphics::$nextTransition = $transition === null ? null : [$transition, max(100, min(5000, $duration))];
            Main::$map->setup($mapId);
        }
        $this->moveTo($x, $y);
    }

    public function passable(int $x, int $y): bool
    {
        $map = Main::$map;
        if (!$map->valid($x, $y)) {
            return false;
        }
        return $this->through || ($map->passable($x, $y) && !$map->eventAt($x, $y)?->solid);
    }

    public function moveStraight(int $direction): void
    {
        if ($this->moving()) {
            return;
        }
        $this->direction = $direction;
        [$x, $y] = $this->front();
        $event = Main::$map->eventAt($x, $y);
        if ($this->passable($x, $y)) {
            $this->moveToTile($x, $y);
            Main::$party->steps++;
        }
        if ($event?->touch) {
            $event->start();
        }
    }

    public function interact(): void
    {
        foreach ([$this->front(), [$this->x, $this->y]] as [$x, $y]) {
            $event = Main::$map->eventAt($x, $y);
            if ($event && !$event->touch) {
                $event->start();
                break;
            }
        }
    }
}
