class Window_Item extends Window_Base {
    index = 1;

    constructor() {
        super(125, 64, 390, 352);
    }

    update(): void {
        if (Input.trigger(Input.UP)) this.index = Math.max(1, this.index - 1);
        if (Input.trigger(Input.DOWN)) {
            this.index = Math.min(Object.keys(RPG_Data.items).length, this.index + 1);
        }
    }

    draw(): void {
        this.drawBackground();
        this.drawText(12, 36, "Inventory", 20);
        const first = Math.max(1, this.index - 7);
        for (let row = 0; row < 8; row++) {
            const item = RPG_Data.items[first + row];
            if (!item) break;
            const y = 56 + row * 30;
            if (item.id === this.index) {
                Graphics.rect(this.x + 18, this.y + y, this.width - 36, 30, "#526fb5");
            }
            const count = Main.party.itemNumber(item.id);
            this.drawText(y, 30, `${item.name}   (+${item.healing} HP)      ×${count}`);
        }
        this.drawText(301, 35, "Enter to use     Esc to return", 14, "center", "{confirm} to use     {cancel} to return");
    }
}
