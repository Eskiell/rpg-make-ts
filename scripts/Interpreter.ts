class Interpreter {
    eventId = 0;
    private event?: Game_Event;
    private eventMap = 0;
    private commands: RPG_EventCommand[] = [];
    private calls: RPG_EventCommand[] = [];

    setup(event: Game_Event): void {
        this.eventId = event.id;
        this.event = event;
        this.eventMap = Main.map.mapId;
        this.commands = [...event.commands];
    }

    // Apply immediate unlocks before the notice so a disconnect cannot undo the victory.
    finishBattle(notice: string): void {
        while (this.commands[0]?.code === 2) this.execute(this.commands.shift()!);
        Main.message.show(notice);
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
            case 4: {
                const slot = this.event?.commands.indexOf(command) ?? -1;
                const origin = slot >= 0 && this.eventMap === Main.map.mapId
                    ? {event: this.eventId, command: slot, personal: !command.enabled} : undefined;
                Main.scene = new Scene_Battle(value + 1, origin);
                break;
            }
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
