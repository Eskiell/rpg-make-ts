class Game_Actor extends Game_Battler {
    graphic: number;

    constructor(public id: number) {
        const hero = RPG_Data.system;
        super(hero.hero, hero.hp, hero.attack);
        this.graphic = hero.graphic;
    }

    // Change 1 to 2 to double the hero's damage.
    attackDamage(target: Game_Battler): number {
        return super.attackDamage(target) * 1;
    }
}
