type Particles = "none" | "rain" | "snow" | "fireflies" | "embers" | "leaves";
type Transition = "instant" | "fade" | "white" | "crossfade" | "wipe" | "iris";

interface MapEffects {
    fogOpacity: number;
    fogZoom: number;
    fogX: number;
    fogY: number;
    particles: Particles;
    count: number;
    wind: number;
    speed: number;
    transition: Transition;
    duration: number;
}

interface EventData {
    cell: number;
    name: string;
    graphic: number;
    solid: boolean;
    touch: boolean;
    once: boolean;
    condition: number;
    commands: [number, string, number, number, number, boolean][];
}

interface MapData {
    id: number;
    name: string;
    width: number;
    height: number;
    effects: MapEffects;
    runs: number[][];
    events: EventData[];
}

interface ProjectData {
    title: string;
    hero: string;
    hp: number;
    attack: number;
    graphic: number;
    start: [number, number, number];
    items: [string, number][];
    enemies: [string, number, number, number][];
    maps: MapData[];
    passage: number[];
}

// The host provides the database and compiled event handlers for this game.
declare const dataProject: ProjectData;
declare const eventScripts: Record<string, (this: Interpreter) => void>;
declare const console: { log(...values: unknown[]): void };

class RPG_Item {
    constructor(public id: number, public name: string, public healing: number) {}
}

class RPG_Enemy {
    constructor(public id: number, public name: string, public maxHp: number,
                public attack: number, public gold: number) {}
}

class RPG_EventCommand {
    script?: (this: Interpreter) => void;

    constructor(public code: number, public text = "", public value = 0,
                public x = 0, public y = 0, public enabled = true) {}
}

class RPG_Data {
    static system: ProjectData;
    static items: Record<number, RPG_Item> = {};
    static enemies: Record<number, RPG_Enemy> = {};
    static maps: Record<number, MapData> = {};
    static passages: number[];

    static load(data: ProjectData): void {
        this.system = data;
        this.passages = data.passage;
        data.items.forEach((row, i) => this.items[i + 1] = new RPG_Item(i + 1, ...row));
        data.enemies.forEach((row, i) => this.enemies[i + 1] = new RPG_Enemy(i + 1, ...row));
        for (const map of data.maps) this.maps[map.id] = map;
    }
}

RPG_Data.load(dataProject);
