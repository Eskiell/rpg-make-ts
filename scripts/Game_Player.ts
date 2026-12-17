class Game_Player extends Game_Character {
    through = false;

    actor(): Game_Actor {
        return Main.party.actors[0];
    }

    transfer(mapId: number, x: number, y: number, transition?: Transition, duration = 600): void {
        const map = RPG_Data.maps[mapId];
        if (!map || x < 0 || y < 0 || x >= map.width || y >= map.height) {
            throw new Error(`Invalid destination on map ${mapId}`);
        }
        if (Main.map.mapId !== mapId) {
            Graphics.nextTransition = transition ? [transition, Math.max(100, Math.min(5000, duration))] : null;
            Main.map.setup(mapId);
        }
        this.moveTo(x, y);
    }

    passable(x: number, y: number): boolean {
        const map = Main.map;
        return map.valid(x, y) && (this.through || (map.passable(x, y) && !map.eventAt(x, y)?.solid));
    }

    moveStraight(direction: Direction): void {
        if (this.moving()) return;
        this.direction = direction;
        const [x, y] = this.front();
        const event = Main.map.eventAt(x, y);
        if (this.passable(x, y)) {
            this.moveToTile(x, y);
            Main.party.steps++;
        }
        if (event?.touch) event.start();
    }

    interact(): void {
        for (const [x, y] of [this.front(), [this.x, this.y]]) {
            const event = Main.map.eventAt(x, y);
            if (event && !event.touch) {
                event.start();
                break;
            }
        }
    }
}
