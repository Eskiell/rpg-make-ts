class Game_Battler {
    hp: number;

    constructor(public name: string, public maxHp: number, public attack: number) {
        this.hp = maxHp;
    }

    changeHp(amount: number): void {
        this.hp = Math.max(0, Math.min(this.hp + amount, this.maxHp));
    }

    dead(): boolean {
        return this.hp <= 0;
    }

    recoverAll(): void {
        this.hp = this.maxHp;
    }

    attackDamage(target: Game_Battler): number {
        return Math.max(1, this.attack);
    }

    attackEffect(attacker: Game_Battler): number {
        const damage = attacker.attackDamage(this);
        this.changeHp(-damage);
        return damage;
    }

    itemEffect(item: RPG_Item): boolean {
        if (this.hp >= this.maxHp) return false;
        this.changeHp(item.healing);
        return true;
    }
}
