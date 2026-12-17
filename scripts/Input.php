<?php

class Input
{
    const DOWN = ['down', 's'];
    const LEFT = ['left', 'a'];
    const RIGHT = ['right', 'd'];
    const UP = ['up', 'w'];
    const CONFIRM = ['return', 'enter', 'space', 'z'];
    const CANCEL = ['esc', 'x'];
    const MENU = ['i'];

    private static array $pressed = [];
    private static array $held = [];

    public static function update(array $pressed, array $held): void
    {
        self::$pressed = $pressed;
        self::$held = $held;
    }

    public static function trigger(array $keys): bool
    {
        return (bool)array_intersect($keys, self::$pressed);
    }

    public static function press(array $keys): bool
    {
        return self::trigger($keys) || array_intersect($keys, self::$held);
    }

    public static function dir4(): int
    {
        foreach (array_reverse([...self::$held, ...self::$pressed]) as $key) {
            foreach ([2 => self::DOWN, 4 => self::LEFT, 6 => self::RIGHT, 8 => self::UP] as $dir => $keys) {
                if (in_array($key, $keys, true)) {
                    return $dir;
                }
            }
        }
        return 0;
    }
}
