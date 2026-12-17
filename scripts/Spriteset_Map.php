<?php

class Spriteset_Map
{
    private int $ox, $oy;

    private function camera(int $position, int $viewport, int $extent): int
    {
        if ($extent < $viewport) {
            return intdiv($extent - $viewport, 2);
        }
        return max(0, min($position + 16 - intdiv($viewport, 2), $extent - $viewport));
    }

    public function drawMap(): void
    {
        $player = Main::$player;
        $map = Main::$map;
        $this->ox = $this->camera($player->realX(), Graphics::WIDTH, $map->width * 32);
        $this->oy = $this->camera($player->realY(), Graphics::HEIGHT, $map->height * 32);
        Graphics::map($map->mapId, $this->ox, $this->oy);
    }

    public function draw(): void
    {
        $this->drawMap();
        foreach (Main::$map->events as $event) {
            if ($event->active() && $event->graphic > 0) {
                $this->drawCharacter($event, $event->graphic);
            }
        }
        $this->drawCharacter(Main::$player, Main::$player->actor()->graphic);
    }

    public function drawCharacter(Game_Character $character, int $graphic): void
    {
        $x = $character->realX() - $this->ox;
        $y = $character->realY() - $this->oy;
        if ($x < -32 || $y < -32 || $x >= Graphics::WIDTH || $y >= Graphics::HEIGHT) {
            return;
        }
        $step = $character->moving() ? $character->pattern : 0;
        Graphics::sprite($graphic, $x, $y, 32, $character->direction, $step);
    }
}
