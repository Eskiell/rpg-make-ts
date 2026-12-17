<?php

// Check this section in F11 and press F12 to try it.
class Regeneration extends Behaviour
{
    private const INTERVAL = 60;
    private const HEAL = 5;
    private int $frames = 0;
    private Window_Base $panel;

    public function start(): void
    {
        $this->panel = new Window_Base(472, 12, 156, 36);
    }

    public function update(): void
    {
        $actor = Main::$player->actor();
        if ($actor->dead()) {
            $this->remove();
            return;
        }

        if (++$this->frames >= self::INTERVAL) {
            $actor->changeHp(self::HEAL);
            $this->frames = 0;
        }
    }

    public function draw(): void
    {
        $progress = (int) (132 * $this->frames / self::INTERVAL);
        $this->panel->drawBackground();
        $this->panel->drawText(0, 28, 'Regen +' . self::HEAL . ' HP', 15);
        Graphics::rect(484, 40, 132, 3, '#384971');
        Graphics::rect(484, 40, $progress, 3, '#78efbd');
    }
}

new Regeneration();
