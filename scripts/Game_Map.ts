class Game_Map {
    mapId = 0;
    width = 0;
    height = 0;
    name = "";
    events: Record<number, Game_Event> = {};
    private layers: number[][] = [];

    setup(id: number): void {
        const map = RPG_Data.maps[id];
        if (!map) throw new Error(`Unknown map ${id}`);
        this.mapId = id;
        this.name = map.name;
        this.width = map.width;
        this.height = map.height;
        this.layers = map.runs.map(runs => {
            const tiles: number[] = [];
            for (let i = 0; i < runs.length; i += 2) {
                for (let j = 0; j < runs[i + 1]; j++) tiles.push(runs[i]);
            }
            return tiles;
        });
        this.events = {};
        for (const event of map.events) this.events[event.cell] = new Game_Event(this, event);
    }

    // Changes last for this session, including return visits to the map.
    setFog(opacity: number, x = 12, y = 0, zoom = 100): void {
        const fx = RPG_Data.maps[this.mapId].effects;
        fx.fogOpacity = Math.max(0, Math.min(100, opacity));
        fx.fogX = Math.max(-200, Math.min(200, x));
        fx.fogY = Math.max(-200, Math.min(200, y));
        fx.fogZoom = Math.max(25, Math.min(400, zoom));
    }

    setParticles(type: Particles, count = 90, wind = 0, speed = 100): void {
        const fx = RPG_Data.maps[this.mapId].effects;
        fx.particles = type;
        fx.count = Math.max(0, Math.min(500, count));
        fx.wind = Math.max(-200, Math.min(200, wind));
        fx.speed = Math.max(0, Math.min(300, speed));
    }

    valid(x: number, y: number): boolean {
        return x >= 0 && y >= 0 && x < this.width && y < this.height;
    }

    tileId(x: number, y: number, layer: number): number {
        return this.valid(x, y) ? this.layers[layer][y * this.width + x] : 0;
    }

    eventAt(x: number, y: number): Game_Event | null {
        if (!this.valid(x, y)) return null;
        const event = this.events[y * this.width + x];
        return event?.active() ? event : null;
    }

    passable(x: number, y: number): boolean {
        // Passage 2 defers to the layer below.
        for (let layer = this.layers.length - 1; layer >= 0; layer--) {
            const tile = this.tileId(x, y, layer);
            if (tile && RPG_Data.passages[tile] !== 2) return RPG_Data.passages[tile] === 0;
        }
        return this.tileId(x, y, 0) !== 0;
    }
}
