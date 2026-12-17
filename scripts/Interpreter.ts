class Interpreter {
    eventId = 0;
    private commands: RPG_EventCommand[] = [];
    private calls: RPG_EventCommand[] = [];

    setup(event: Game_Event): void {
        this.eventId = event.id;
        this.commands = [...event.commands];
    }

    // Actions requested by a script run before the next map command.
    enqueue(code: number, text = "", value = 0): void {
        this.calls.push(new RPG_EventCommand(code, text, value));
    }

    update(): void {
        while (Main.scene instanceof Scene_Map && !Main.message.visible()) {
            const command = this.calls.shift() ?? this.commands.shift();
            if (!command) break;
            this.execute(command);
            if (Main.party.allDead()) break;
        }
    }

    execute(command: RPG_EventCommand): void {
        const value = command.value;
        switch (command.code) {
            case 0:
                Main.message.show(command.text);
                break;
            case 1:
                Main.player.transfer(value, command.x, command.y);
                break;
            case 2:
                Main.switches.set(value, command.enabled);
                break;
            case 3:
                Main.party.gainItem(value + 1);
                Main.message.show(`Received ${RPG_Data.items[value + 1].name}.`);
                break;
            case 4:
                Main.scene = new Scene_Battle(value + 1);
                break;
            case 5:
                Main.party.recoverAll();
                Main.message.show("HP fully restored.");
                break;
            case 6:
                if (!command.script) throw new Error("Missing event script.");
                command.script.call(this);
                break;
        }
    }
}

function message(text: string): void {
    Main.interpreter.enqueue(0, text);
}

function reward(amount: number): void {
    Main.party.gainGold(amount);
    message(`Received ${amount} gold!`);
}

function battle(enemyId: number): void {
    Main.interpreter.enqueue(4, "", enemyId - 1);
}
