<?php

class Window_Message extends Window_Base
{
    const LINES = 4;
    const COLUMNS = 54;
    private array $lines = [];

    public function __construct()
    {
        parent::__construct(12, 324, 616, 144);
    }

    public function visible(): bool
    {
        return count($this->lines) > 0;
    }

    public function show(string $text): void
    {
        if (trim($text) === '') {
            return;
        }
        foreach (explode("\n", $text) as $paragraph) {
            $line = '';
            foreach (preg_split('/\s+/u', trim($paragraph)) as $word) {
                if ($line !== '' && mb_strlen("$line $word") > self::COLUMNS) {
                    $this->lines[] = $line;
                    $line = '';
                }
                while (mb_strlen($word) > self::COLUMNS) {
                    $this->lines[] = mb_substr($word, 0, self::COLUMNS);
                    $word = mb_substr($word, self::COLUMNS);
                }
                $line = $line === '' ? $word : "$line $word";
            }
            $this->lines[] = $line;
        }
    }

    public function advance(): void
    {
        array_splice($this->lines, 0, self::LINES);
    }

    public function draw(): void
    {
        $this->drawBackground();
        foreach (array_slice($this->lines, 0, self::LINES) as $i => $line) {
            $this->drawText(10 + $i * 25, 25, $line, 18, 'left');
        }
        $this->drawText(112, 22, 'Enter   ▼', 14, 'right');
    }
}
