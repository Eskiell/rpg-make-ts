<?php

// Mira calls Village::greet() from her map event.
class Village
{
    public static function greet(): void
    {
        $visits = Main::$variables->add(1);
        if ($visits === 1) {
            message('The lanterns are lit! Cross the bridge and follow the eastern road to Pinewood Trail.');
        } else {
            $name = Main::$player->actor()->name;
            message("Welcome back, $name!");
        }
        message('If you need to rest, try the inn with the red roof northwest of here.');
    }
}
