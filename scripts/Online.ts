// Online is available to behaviours and event scripts. The server runs one session per player.
// Example: if (Online.connected) Online.set(1, Online.get(1) + 1);
interface OnlinePlayer {
    readonly name: string;
    readonly x: number;
    readonly y: number;
    readonly graphic: number;
}

interface OnlineWorld {
    players: OnlinePlayer[];
    battles?: SharedEncounter[];
    count: number;
    values: Record<number, number>;
}

interface OnlineApi {
    readonly connected: boolean;
    readonly name: string;
    readonly players: readonly OnlinePlayer[]; // Other players nearby on this map.
    readonly count: number; // All connected players, including this one.
    get(id: number): number;
    set(id: number, value: number): void;
}

interface OnlineSave {
    version: number;
    map: number;
    x: number;
    y: number;
    direction: Direction;
    hp: number;
    maxHp: number;
    attack: number;
    gold: number;
    steps: number;
    items: Record<number, number>;
    variables: [number, unknown][];
    switches: [string | number, boolean][];
    selfSwitches: [string | number, boolean][];
}

class OnlineSession implements OnlineApi {
    connected = false;
    name = "";
    players: readonly OnlinePlayer[] = [];
    count = 0;
    private values: Record<number, number> = {};
    private writes?: Record<number, number>;
    private checkpoint?: OnlineSave;
    private lastCheckpoint = 0;
    private safeToExit = false;
    private activeBattle?: Scene_Battle;

    get(id: number): number {
        if (!Number.isInteger(id) || id < 1 || id > 999) throw new RangeError("Online ID must be 1–999.");
        return this.writes?.[id] ?? this.values[id] ?? 0;
    }

    set(id: number, value: number): void {
        if (!Number.isInteger(id) || id < 1 || id > 999) throw new RangeError("Online ID must be 1–999.");
        if (!Number.isFinite(value)) throw new RangeError("Online values must be finite numbers.");
        if (!this.connected) return;
        this.values[id] = value;
        (this.writes ??= {})[id] = value;
    }

    // The host calls these methods after Main.start() and between game ticks.
    begin(name: string, saved: OnlineSave, world: OnlineWorld): void {
        this.updateWorld(world);
        if (Object.keys(saved).length) this.restore(saved);
        else this.chooseStart();
        Main.player.actor().name = this.name = name;
        this.connected = true;
        this.checkpoint = this.capture();
    }

    // Try nearby reachable cells without spawning across a wall or on a map event.
    // A full starting area can still be shared. Players never block each other.
    private chooseStart(): void {
        const {player, map} = Main;
        if (map.mapId !== RPG_Data.system.start[0]) return;
        const occupied = new Set(this.players.map(p => p.y * map.width + p.x));
        if (!occupied.has(player.y * map.width + player.x)) return;
        const queue = [[player.x, player.y, 0]];
        const seen = new Set([player.y * map.width + player.x]);
        for (const [x, y, distance] of queue) {
            if (distance >= 3) break;
            for (const [nx, ny] of [[x + 1, y], [x - 1, y], [x, y + 1], [x, y - 1]]) {
                const cell = ny * map.width + nx;
                if (seen.has(cell) || !player.passable(nx, ny) || map.eventAt(nx, ny)) continue;
                if (!occupied.has(cell)) {
                    player.moveTo(nx, ny);
                    return;
                }
                seen.add(cell);
                queue.push([nx, ny, distance + 1]);
            }
        }
    }

    updateWorld(world: OnlineWorld): void {
        Scene_Battle.encounters = world.battles ?? [];
        this.players = world.players;
        this.count = world.count;
        this.values = world.values;
    }

    state(save: boolean) {
        const {map, player, scene, interpreter} = Main;
        const actor = player.actor();
        const onMap = scene instanceof Scene_Map;
        const current = scene instanceof Scene_Item ? scene.previous : scene;
        // A lethal counterattack still leaves the player's last hit on the shared enemy.
        const defeated = scene instanceof Scene_Gameover && actor.dead();
        const fight = defeated ? this.activeBattle
            : current instanceof Scene_Battle && current.shared ? current : undefined;
        this.activeBattle = defeated ? undefined : fight;
        const battle = fight
            ? {...fight.origin, enemy: fight.enemy.id, hp: fight.enemy.hp, defeated} : undefined;
        const safe = (onMap || (scene === null && this.safeToExit)) && !actor.dead()
            && !interpreter["commands"].length && !interpreter["calls"].length;
        // Disconnecting midway through an event or battle resumes the last stable map state.
        if (safe && (save || !this.safeToExit || Graphics.frameCount - this.lastCheckpoint >= 60)) {
            this.checkpoint = this.capture();
            this.lastCheckpoint = Graphics.frameCount;
        }
        this.safeToExit = safe;
        const writes = this.writes;
        this.writes = undefined;
        return {
            map: map.mapId, x: player.x, y: player.y, px: player.realX(), py: player.realY(),
            facing: player.direction / 2 - 1, step: player.moving() ? player.pattern : 0,
            graphic: actor.graphic, onMap, battle, writes, save: save ? this.checkpoint : undefined
        };
    }

    // The default save adapter uses the same stored fields as earlier F11 projects.
    private capture(): OnlineSave {
        const {player, party, map, variables, switches, selfSwitches} = Main;
        const actor = player.actor();
        return {
            version: 1, map: map.mapId, x: player.x, y: player.y, direction: player.direction,
            hp: actor.hp, maxHp: actor.maxHp, attack: actor.attack, gold: party.gold, steps: party.steps,
            items: {...party["items"]}, switches: [...switches["data"]], selfSwitches: [...selfSwitches["data"]],
            variables: JSON.parse(JSON.stringify([...variables["data"]]))
        };
    }

    private restore(saved: OnlineSave): void {
        const {party, player} = Main;
        const actor = player.actor();
        const integer = (n: number, min = 0, max = Number.MAX_SAFE_INTEGER) =>
            Number.isSafeInteger(n) && n >= min && n <= max;
        const pairs = <K, V>(rows: [K, V][], check: (key: K, value: V) => boolean) =>
            Array.isArray(rows) && rows.every(row => Array.isArray(row) && row.length === 2 && check(row[0], row[1]));
        const flag = (key: string | number, value: boolean) =>
            (typeof key === "string" || integer(key)) && typeof value === "boolean";
        if (saved.version !== 1 || !integer(saved.maxHp, 1) || !integer(saved.hp, 0, saved.maxHp)
            || !integer(saved.attack, 1) || !integer(saved.gold, 0, 999999999) || !integer(saved.steps)
            || !pairs(saved.variables, id => integer(id)) || !pairs(saved.switches, flag)
            || !pairs(saved.selfSwitches, flag) || !saved.items || typeof saved.items !== "object"
            || Array.isArray(saved.items)) throw new Error("Invalid online character data.");
        const items: Record<number, number> = {};
        for (const [key, quantity] of Object.entries(saved.items)) {
            const id = Number(key);
            if (!integer(id, 1) || String(id) !== key || !integer(quantity))
                throw new Error("Invalid online inventory.");
            if (RPG_Data.items[id]) items[id] = quantity;
        }
        actor.maxHp = saved.maxHp;
        actor.hp = saved.hp || saved.maxHp;
        actor.attack = saved.attack;
        party.gold = saved.gold;
        party.steps = saved.steps;
        party["items"] = items;
        Main.variables["data"] = new Map(saved.variables);
        Main.switches["data"] = new Map(saved.switches);
        Main.selfSwitches["data"] = new Map(saved.selfSwitches);

        // A removed map or newly blocked cell sends the player back to the project start.
        const map = integer(saved.map, 1) ? RPG_Data.maps[saved.map] : undefined;
        if (saved.hp && map && integer(saved.x, 0, map.width - 1) && integer(saved.y, 0, map.height - 1)) {
            player.transfer(saved.map, saved.x, saved.y);
            if (player.passable(saved.x, saved.y)) {
                if ([2, 4, 6, 8].includes(saved.direction)) player.direction = saved.direction;
                return;
            }
        }
        player.transfer(...RPG_Data.system.start);
    }
}

const Online: OnlineApi = new OnlineSession();
