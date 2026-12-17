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
    }

    drawCharacter(character: Game_Character, graphic: number): void {
        const x = character.realX() - this.ox;
        const y = character.realY() - this.oy;
        if (x < -32 || y < -32 || x >= Graphics.WIDTH || y >= Graphics.HEIGHT) return;
        Graphics.sprite(graphic, x, y, 32, character.direction, character.moving() ? character.pattern : 0);
    }
}
