<?php

class Window_Item extends Window_Base
{
    public int $index = 1;

    public function __construct()
    {
        parent::__construct(125, 64, 390, 352);
    }

    public function update(): void
    {
        if (Input::trigger(Input::UP)) {
            $this->index = max(1, $this->index - 1);
        }
        if (Input::trigger(Input::DOWN)) {
            $this->index = min(count(RPG_Data::$items), $this->index + 1);
        }
    }

    public function draw(): void
    {
        $this->drawBackground();
        $this->drawText(12, 36, 'Inventory', 20);
        $first = max(1, $this->index - 7);
        for ($row = 0; $row < 8; $row++) {
            $item = RPG_Data::$items[$first + $row] ?? null;
            if (!$item) {
                break;
            }
            $y = 56 + $row * 30;
            if ($item->id === $this->index) {
                Graphics::rect($this->x + 18, $this->y + $y, $this->width - 36, 30, '#526fb5');
            }
            $count = Main::$party->itemNumber($item->id);
            $this->drawText($y, 30, "$item->name   (+$item->healing HP)      ×$count");
        }
        $this->drawText(301, 35, 'Enter to use     Esc to return', 14);
    }
}
