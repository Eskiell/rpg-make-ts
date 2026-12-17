class Scene_Battle {
    enemy: Game_Enemy;
    private actor = Main.player.actor();
    private background = new Spriteset_Map();
    private status = new Window_Status();
    private window = new Window_Base(70, 285, 500, 128);

    constructor(enemyId: number) {
        this.enemy = new Game_Enemy(enemyId);
    }

    update(): void {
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
        if (this.enemy.dead()) this.victory();
        else this.enemyTurn();
    }

    enemyTurn(): void {
        this.actor.attackEffect(this.enemy);
    }

    victory(): void {
        const gold = this.enemy.gold;
        Main.party.gainGold(gold);
        Main.message.show(`Defeated ${this.enemy.name}! Received ${gold} gold.`);
        Main.scene = new Scene_Map();
    }

    draw(): void {
        this.background.drawMap();
        Graphics.rect(0, 0, 640, 480, "#0e1627", 104);
        this.status.draw();
        Graphics.sprite(this.enemy.graphic, 248, 120, 144);
        this.window.drawBackground();
        this.window.drawText(15, 39, `${this.enemy.name}     HP ${this.enemy.hp}`, 21);
        this.window.drawText(67, 40, "Enter   Attack                 I   Inventory");
    }
}
