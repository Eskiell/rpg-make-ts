class Spriteset_Map {
    private ox = 0;
    private oy = 0;

    private camera(position: number, viewport: number, extent: number): number {
        if (extent < viewport) return Math.trunc((extent - viewport) / 2);
        return Math.max(0, Math.min(position + 16 - viewport / 2, extent - viewport));
    }

    drawMap(): void {
        const {player, map} = Main;
        this.ox = this.camera(player.realX(), Graphics.WIDTH, map.width * 32);
        this.oy = this.camera(player.realY(), Graphics.HEIGHT, map.height * 32);
        Graphics.map(map.mapId, this.ox, this.oy);
    }

    draw(): void {
        this.drawMap();
        for (const event of Object.values(Main.map.events)) {
            if (event.active() && event.graphic > 0) this.drawCharacter(event, event.graphic);
        }
        this.drawCharacter(Main.player, Main.player.actor().graphic);
        for (const fight of Scene_Battle.encounters ?? []) {
            if (fight.map !== Main.map.mapId || fight.hp <= 0) continue;
            const event = Main.map.events[fight.event - 1];
            if (!event?.active()) continue;
            const x = event.realX() - this.ox;
            const y = event.realY() - this.oy;
            if (x < -32 || y < -32 || x >= Graphics.WIDTH || y >= Graphics.HEIGHT) continue;
            const left = Math.max(0, Math.min(x - 46, Graphics.WIDTH - 124));
            const top = y < 24 ? y + 32 : y - 24;
            Graphics.rect(left, top, 124, 22, "#421e30", 235, 5, "#ffa280");
            Graphics.text(left + 5, top, 114, 22, `In battle  ·  HP ${fight.hp}`, 13, "center", "#ffe1cb");
        }
    }

    drawCharacter(character: Game_Character, graphic: number): void {
        const x = character.realX() - this.ox;
        const y = character.realY() - this.oy;
        if (x < -32 || y < -32 || x >= Graphics.WIDTH || y >= Graphics.HEIGHT) return;
        Graphics.sprite(graphic, x, y, 32, character.direction, character.moving() ? character.pattern : 0);
    }
}
