<?php

class Graphics
{
    const WIDTH = 640;
    const HEIGHT = 480;
    public static int $frameCount = 0;
    public static array $commands = [];
    public static ?array $nextTransition = null;

    public static function update(): void
    {
        self::$frameCount++;
        self::$commands = [];
    }

    public static function map(int $id, int $scrollX, int $scrollY): void
    {
        $map = ['map', $id, $scrollX, $scrollY];
        $fx = RPG_Data::$maps[$id]['effects'] ?? null;
        if ($fx !== null) {
            [$transition, $duration] = self::$nextTransition ?? [$fx['transition'], $fx['duration']];
            self::$nextTransition = null;
            array_push($map, $fx['fogOpacity'], $fx['fogZoom'], $fx['fogX'], $fx['fogY'],
                $fx['particles'], $fx['count'], $fx['wind'], $fx['speed'], $transition, $duration);
        }
        self::$commands[] = $map;
    }

    public static function sprite(
        int $graphic, int $x, int $y, int $size = 32, int $direction = 2, int $pattern = 0
    ): void {
        $facing = [2 => 0, 4 => 1, 6 => 2, 8 => 3];
        self::$commands[] = ['sprite', $graphic, $x, $y, $size, $facing[$direction], $pattern];
    }

    public static function rect(
        int $x, int $y, int $width, int $height, string $color,
        int $alpha = 255, int $radius = 0, string $border = ''
    ): void {
        self::$commands[] = ['rect', $x, $y, $width, $height, $color, $alpha, $radius, $border];
    }

    public static function text(
        int $x, int $y, int $width, int $height, string $text,
        int $size = 16, string $align = 'center', string $color = '#ffffff'
    ): void {
        self::$commands[] = ['text', $x, $y, $width, $height, $text, $size, $align, $color];
    }
}
