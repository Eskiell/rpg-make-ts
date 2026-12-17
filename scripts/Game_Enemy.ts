class Game_Enemy extends Game_Battler {
    gold: number;
    graphic = 6;

    constructor(public id: number) {
        const enemy = RPG_Data.enemies[id];
        if (!enemy) throw new Error(`Unknown enemy ${id}`);
        super(enemy.name, enemy.maxHp, enemy.attack);
        this.gold = enemy.gold;
    }
}
