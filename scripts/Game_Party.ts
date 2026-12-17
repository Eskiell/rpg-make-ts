class Game_Party {
    actors = [Main.actors[1]];
    gold = 0;
    steps = 0;
    private items: Record<number, number> = {};

    gainGold(amount: number): void {
        this.gold = Math.max(0, Math.min(this.gold + amount, 999_999_999));
    }

    loseGold(amount: number): void {
        this.gainGold(-amount);
    }

    itemNumber(id: number): number {
        return this.items[id] ?? 0;
    }

    gainItem(id: number, amount = 1): void {
        if (!RPG_Data.items[id]) throw new Error(`Unknown item ${id}`);
        this.items[id] = Math.max(0, this.itemNumber(id) + amount);
    }

    loseItem(id: number, amount = 1): void {
        this.gainItem(id, -amount);
    }

    useItem(id: number, actor: Game_Actor): boolean {
        if (!this.itemNumber(id) || !actor.itemEffect(RPG_Data.items[id])) return false;
        this.loseItem(id);
        return true;
    }

    recoverAll(): void {
        for (const actor of this.actors) actor.recoverAll();
    }

    allDead(): boolean {
        return this.actors.every(actor => actor.dead());
    }
}
