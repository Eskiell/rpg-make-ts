class Game_Variables {
    private data = new Map<number, unknown>();

    get(id: number): unknown {
        return this.data.has(id) ? this.data.get(id) : 0;
    }

    set(id: number, value: unknown): void {
        this.data.set(id, value);
    }

    add(id: number, amount = 1): number {
        const result = Number(this.get(id)) + amount;
        this.set(id, result);
        return result;
    }
}
