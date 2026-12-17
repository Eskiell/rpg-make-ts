class Game_Switches {
    private data = new Map<string | number, boolean>();

    get(id: number | string): boolean {
        return this.data.get(id) ?? false;
    }

    set(id: number | string, value: boolean): void {
        this.data.set(id, value);
    }
}
