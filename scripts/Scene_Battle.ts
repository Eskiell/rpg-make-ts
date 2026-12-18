interface BattleOrigin {
    event: number;
    command: number;
    personal?: boolean;
}

interface SharedEncounter extends BattleOrigin {
    map: number;
    enemy: number;
    hp: number;
    fighters: string[];
}

class Scene_Battle {
    // Only the server supplies live encounters. Scripted duels without an origin stay personal.
    static encounters?: readonly SharedEncounter[];
    static onlineVictory?: (enemy: Game_Enemy, origin?: BattleOrigin) => string;
    readonly shared: boolean;
    fighters: readonly string[] = [];
    enemy: Game_Enemy;
    private actor = Main.player.actor();
    private background = new Spriteset_Map();
    private status = new Window_Status();
    private window = new Window_Base(70, 285, 500, 128);

    constructor(enemyId: number, readonly origin?: BattleOrigin) {
        this.enemy = new Game_Enemy(enemyId);
        this.shared = !!origin && !origin.personal && Scene_Battle.encounters !== undefined;
        if (this.shared) {
            this.fighters = [this.actor.name];
            this.refreshEnemy();
        }
    }

    private refreshEnemy(): void {
        const fight = Scene_Battle.encounters?.find(f =>
            f.map === Main.map.mapId && f.event === this.origin?.event
            && f.command === this.origin.command && f.enemy === this.enemy.id);
        if (fight) {
            this.enemy.hp = fight.hp;
            this.fighters = fight.fighters;
        }
    }

    // Resolve a teammate's finishing hit before consuming input, including inventory actions.
    resolveSharedTurn(): boolean {
        if (!this.shared) return false;
        this.refreshEnemy();
        if (!this.enemy.dead()) return false;
        this.victory();
        return true;
    }

    update(): void {
        if (this.resolveSharedTurn()) return;
        if (Input.trigger(Input.CANCEL)) {
            Main.scene = null;
        } else if (Input.trigger(Input.MENU)) {
            Main.scene = new Scene_Item(this);
        } else if (Input.trigger(Input.CONFIRM)) {
            this.playerTurn();
        }
    }

    playerTurn(): void {
        this.enemy.attackEffect(this.actor);
        // A shared finishing hit is committed by the server before anyone claims victory.
        if (!this.enemy.dead()) this.enemyTurn();
        else if (!this.shared) this.victory();
    }

    enemyTurn(): void {
        this.actor.attackEffect(this.enemy);
    }

    victory(): void {
        if (Scene_Battle.onlineVictory) {
            Main.interpreter.finishBattle(Scene_Battle.onlineVictory(this.enemy, this.origin));
        } else {
            const gold = this.enemy.gold;
            Main.party.gainGold(gold);
            Main.message.show(`Defeated ${this.enemy.name}! Received ${gold} gold.`);
        }
        Main.scene = new Scene_Map();
    }

    draw(): void {
        this.background.drawMap();
        Graphics.rect(0, 0, 640, 480, "#0e1627", 104);
        this.status.draw();
        if (this.shared) return this.drawShared();
        Graphics.sprite(this.enemy.graphic, 248, 120, 144);
        this.window.drawBackground();
        this.window.drawText(15, 39, `${this.enemy.name}     HP ${this.enemy.hp}`, 21);
        this.window.drawText(67, 40, "Enter   Attack                 I   Inventory", 16, "center",
                             "{confirm}   Attack                 {menu}   Inventory");
    }

    private drawShared(): void {
        const {name, hp, maxHp, graphic} = this.enemy;
        const health = `HP ${hp} / ${maxHp}`;
        // Keep the shared health visible below the inventory while teammates attack.
        Graphics.rect(70, 425, 500, 40, "#162445", 245, 6, "#b5c6df");
        if (Main.scene instanceof Scene_Item) {
            Graphics.text(92, 425, 280, 40, name, 16, "left");
            Graphics.text(378, 425, 170, 40, health, 16, "right", "#ffb6a3");
            return;
        }

        Graphics.sprite(graphic, 224, 75, 192);
        this.window.drawBackground();
        Graphics.text(92, 294, 280, 34, name, 21, "left");
        Graphics.text(378, 294, 170, 34, health, 17, "right", "#ffb6a3");
        Graphics.rect(92, 333, 456, 16, "#0b142c", 255, 3, "#53688b");
        const fill = Math.round(450 * hp / maxHp);
        if (fill > 0) {
            Graphics.rect(95, 336, fill, 10, "#ee705f");
            Graphics.rect(95, 336, fill, 3, "#ffb6a3");
        }

        Graphics.rect(151, 368, 62, 28, "#dbe8ff", 255, 4);
        Graphics.text(151, 368, 62, 28, "Enter", 15, "center", "#162445", "{confirm}");
        Graphics.text(224, 368, 98, 28, "Attack", 17, "left");
        Graphics.rect(352, 368, 28, 28, "#dbe8ff", 255, 4);
        Graphics.text(352, 368, 28, 28, "I", 15, "center", "#162445", "{menu}");
        Graphics.text(391, 368, 110, 28, "Inventory", 17, "left");

        const names = this.fighters.length ? this.fighters : [this.actor.name];
        const extra = names.length > 2 ? `   +${names.length - 2}` : "";
        Graphics.text(92, 425, 88, 40, `Party (${names.length})`, 15, "left", "#74e4c6");
        Graphics.rect(183, 435, 1, 20, "#53688b");
        Graphics.text(199, 425, 349, 40, names.slice(0, 2).join("  ·  ") + extra, 15, "left");
    }
}
