<?php

class Interpreter
{
    public int $eventId = 0;
    private array $commands = [];
    private array $calls = [];

    public function setup(Game_Event $event): void
    {
        $this->eventId = $event->id;
        $this->commands = $event->commands;
    }

    // Actions requested by a script run before the next map command.
    public function enqueue(int $code, string $text = '', int $value = 0): void
    {
        $this->calls[] = new RPG_EventCommand($code, $text, $value);
    }

    public function update(): void
    {
        while (Main::$scene instanceof Scene_Map && !Main::$message->visible()) {
            $command = array_shift($this->calls) ?? array_shift($this->commands);
            if (!$command) {
                break;
            }
            $this->execute($command);
            if (Main::$party->allDead()) {
                break;
            }
        }
    }

    public function execute(RPG_EventCommand $command): void
    {
        $value = $command->value;
        switch ($command->code) {
            case 0: // Show text
                Main::$message->show($command->text);
                break;
            case 1: // Transfer player
                Main::$player->transfer($value, $command->x, $command->y);
                break;
            case 2: // Control switch
                Main::$switches->set($value, $command->enabled);
                break;
            case 3: // Give item
                Main::$party->gainItem($value + 1);
                Main::$message->show('Received ' . RPG_Data::$items[$value + 1]->name . '.');
                break;
            case 4: // Battle processing
                Main::$scene = new Scene_Battle($value + 1);
                break;
            case 5: // Recover all
                Main::$party->recoverAll();
                Main::$message->show('HP fully restored.');
                break;
            case 6: // Script
                $code = preg_replace('/^\s*<\?php\b/i', '', $command->text);
                eval($code);
                break;
        }
    }
}

// These helpers are available in Script event commands.
function message(string $text): void
{
    Main::$interpreter->enqueue(0, $text);
}

function reward(int $amount): void
{
    Main::$party->gainGold($amount);
    message("Received $amount gold!");
}

function battle(int $enemyId): void
{
    Main::$interpreter->enqueue(4, '', $enemyId - 1);
}
