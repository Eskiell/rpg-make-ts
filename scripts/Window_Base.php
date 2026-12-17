<?php

class Window_Base
{
    public function __construct(
        public int $x, public int $y, public int $width, public int $height
    ) {}

    public function drawBackground(): void
    {
        Graphics::rect($this->x, $this->y, $this->width, $this->height, '#19274d', 237, 6, '#e5ebff');
    }

    public function drawText(
        int $y, int $height, string $text, int $size = 16, string $align = 'center'
    ): void {
        Graphics::text($this->x + 14, $this->y + $y, $this->width - 28, $height, $text, $size, $align);
    }
}
