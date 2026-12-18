// Online is available to behaviours and event scripts. The server runs one session per player.
// Example: if (Online.connected) Online.set(1, Online.get(1) + 1);
interface OnlinePlayer {
    readonly name: string;
    readonly x: number;
    readonly y: number;
    readonly graphic: number;
}

interface OnlineRates {
    xp: number;
    gold: number;
    drop: number;
    respawn: number; // Seconds until a defeated Run once battle can be triggered again.
}

interface OnlineWorld {
    players: OnlinePlayer[];
    battles?: SharedEncounter[];
    count: number;
    values: Record<number, number>;
    rates?: OnlineRates;
}

interface OnlineApi {
    readonly connected: boolean;
    readonly name: string;
    readonly players: readonly OnlinePlayer[]; // Other players nearby on this map.
    readonly count: number; // All connected players, including this one.
    readonly xp: number;
    readonly rates: Readonly<OnlineRates>;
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
    xp?: number;
    respawns?: [string, number][];
    steps: number;
    items: Record<number, number>;
    variables: [number, unknown][];
    switches: [string | number, boolean][];
    selfSwitches: [string | number, boolean][];
}

type CharacterRequest =
    | { action: "inspect" }
    | { action: "edit", hp?: number, gold?: number, xp?: number, items?: Record<string, number> }
    | { action: "teleport", map: number, x: number, y: number };

class OnlineSession implements OnlineApi {
    connected = false;
    name = "";
    players: readonly OnlinePlayer[] = [];
    count = 0;
    xp = 0;
    rates: OnlineRates = {xp: 1, gold: 1, drop: 1, respawn: 0};
    private respawns = new Map<string, number>();
    private nextRespawn = Infinity;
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
        Scene_Battle.onlineVictory = (enemy, origin) => this.reward(enemy, origin);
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
        if (world.rates) {
            const {xp, gold, drop, respawn} = world.rates;
            if (![xp, gold, drop].every(n => Number.isFinite(n) && n >= 0 && n <= 100)
                || !Number.isInteger(respawn) || respawn < 0 || respawn > 86400)
                throw new Error("Invalid world rates.");
            this.rates = {xp, gold, drop, respawn};
        }
        Scene_Battle.encounters = world.battles ?? [];
        this.players = world.players;
        this.count = world.count;
        this.values = world.values;
    }

    // Each surviving participant earns their own rewards. Item 1 has a base drop chance of 10%.
    private reward(enemy: Game_Enemy, origin?: BattleOrigin): string {
        const {party, map} = Main;
        const xp = Math.min(999_999_999 - this.xp, Math.round(enemy.maxHp * this.rates.xp));
        const gold = Math.min(999_999_999 - party.gold, Math.round(enemy.gold * this.rates.gold));
        this.xp += xp;
        party.gainGold(gold);
        let notice = `Defeated ${enemy.name}! Received ${gold} gold and ${xp} XP.`;
        if (RPG_Data.items[1] && Math.random() < Math.min(1, this.rates.drop * 0.1)) {
            party.gainItem(1);
            notice += ` Found ${RPG_Data.items[1].name}.`;
        }
        const event = origin && map.events[origin.event - 1];
        if (event?.["once"] && this.rates.respawn > 0) {
            const at = Date.now() + this.rates.respawn * 1000;
            this.respawns.set(event["key"], at);
            this.nextRespawn = Math.min(this.nextRespawn, at);
        }
        return notice;
    }

    // Absolute server timestamps keep the cooldown running across logouts and restarts.
    private refreshRespawns(): void {
        if (!this.respawns.size) return;
        const now = Date.now();
        if (now < this.nextRespawn) return;
        this.nextRespawn = Infinity;
        for (const [key, at] of this.respawns) {
            if (at <= now) {
                Main.selfSwitches.set(key, false);
                this.respawns.delete(key);
            } else {
                this.nextRespawn = Math.min(this.nextRespawn, at);
            }
        }
    }

    // Called by the server between ticks. Player input cannot invoke administrative actions.
    administer(request: CharacterRequest) {
        const {player, party, interpreter} = Main;
        const actor = player.actor();
        const editable = Main.scene instanceof Scene_Map && !player.moving() && !actor.dead()
            && !Main.message.visible() && !interpreter["commands"].length && !interpreter["calls"].length;
        if (request.action !== "inspect" && !editable)
            throw new Error("Wait until the character is standing still on the map.");

        const integer = (n: number, min: number, max: number) => Number.isSafeInteger(n) && n >= min && n <= max;
        if (request.action === "edit") {
            const {hp, gold, xp, items} = request;
            if (hp !== undefined && !integer(hp, 1, actor.maxHp)) throw new Error("Invalid HP.");
            if (gold !== undefined && !integer(gold, 0, 999_999_999)) throw new Error("Invalid gold.");
            if (xp !== undefined && !integer(xp, 0, 999_999_999)) throw new Error("Invalid XP.");
            const inventory = {...party["items"]};
            if (items !== undefined) {
                if (!items || typeof items !== "object" || Array.isArray(items))
                    throw new Error("Expected an inventory object.");
                for (const [key, quantity] of Object.entries(items)) {
                    const id = Number(key);
                    if (!Number.isSafeInteger(id) || String(id) !== key || !RPG_Data.items[id]
                        || !integer(quantity, 0, 999_999)) throw new Error("Invalid item ID or quantity.");
                    if (quantity) inventory[id] = quantity;
                    else delete inventory[id];
                }
            }
            if (hp === undefined && gold === undefined && xp === undefined && !Object.keys(items ?? {}).length)
                throw new Error("No character changes supplied.");
            // Validate every field before committing any part of the edit.
            if (hp !== undefined) actor.hp = hp;
            if (gold !== undefined) party.gold = gold;
            if (xp !== undefined) this.xp = xp;
            if (items !== undefined) party["items"] = inventory;
        } else if (request.action === "teleport") {
            const {map, x, y} = request;
            const data = RPG_Data.maps[map];
            if (!Number.isSafeInteger(map) || !data || !integer(x, 0, data.width - 1)
                || !integer(y, 0, data.height - 1)) throw new Error("Invalid destination.");
            const target = Main.map.mapId === map ? Main.map : new Game_Map();
            if (target !== Main.map) target.setup(map);
            if (!target.passable(x, y) || target.events[y * target.width + x])
                throw new Error("Choose a walkable destination without a map event.");
            player.transfer(map, x, y);
        } else if (request.action !== "inspect") {
            throw new Error("Unknown character action.");
        }

        if (request.action !== "inspect") this.checkpoint = this.capture();
        return {
            hp: actor.hp, maxHp: actor.maxHp, attack: actor.attack, gold: party.gold, xp: this.xp,
            items: {...party["items"]}, editable
        };
    }

    state(save: boolean) {
        this.refreshRespawns();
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
            xp: this.xp, respawns: [...this.respawns],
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
            || (saved.xp !== undefined && !integer(saved.xp, 0, 999_999_999))
            || (saved.respawns !== undefined && !pairs(saved.respawns, (key, at) =>
                typeof key === "string" && /^[1-9]\d*\/[1-9]\d*\/A$/.test(key) && integer(at)))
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
        this.xp = saved.xp ?? 0;
        party.steps = saved.steps;
        party["items"] = items;
        Main.variables["data"] = new Map(saved.variables);
        Main.switches["data"] = new Map(saved.switches);
        Main.selfSwitches["data"] = new Map(saved.selfSwitches);
        this.respawns = new Map(saved.respawns);
        this.nextRespawn = 0;
        this.refreshRespawns();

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
