<?php

class Game_Character
{
    // Direction codes follow the numeric keypad.
    const OFFSETS = [2 => [0, 1], 4 => [-1, 0], 6 => [1, 0], 8 => [0, -1]];
    public int $x, $y;
    public int $direction = 2;
    public int $pattern = 1;
    public int $moveFrames = 9;
    private int $lastX, $lastY, $remaining;

    public function __construct(int $x, int $y)
    {
        $this->moveTo($x, $y);
    }

    public function moveTo(int $x, int $y): void
    {
        $this->lastX = $this->x = $x;
        $this->lastY = $this->y = $y;
        $this->remaining = 0;
    }

    public function front(): array
    {
        [$dx, $dy] = self::OFFSETS[$this->direction];
        return [$this->x + $dx, $this->y + $dy];
    }

    public function moving(): bool
    {
        return $this->remaining > 0;
    }

    public function update(): void
    {
        if ($this->moving()) {
            $this->remaining--;
        }
    }

    protected function moveToTile(int $x, int $y): void
    {
        $this->lastX = $this->x;
        $this->lastY = $this->y;
        $this->x = $x;
        $this->y = $y;
        $this->remaining = $this->moveFrames;
        $this->pattern = 3 - $this->pattern;
    }

    private function interpolate(int $last, int $now): int
    {
        $offset = ($last - $now) * 32 * $this->remaining;
        return $now * 32 + intdiv($offset, max(1, $this->moveFrames));
    }

    public function realX(): int
    {
        return $this->interpolate($this->lastX, $this->x);
    }

    public function realY(): int
    {
        return $this->interpolate($this->lastY, $this->y);
    }
}
