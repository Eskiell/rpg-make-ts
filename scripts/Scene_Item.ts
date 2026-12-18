class Scene_Item {
    private window = new Window_Item();

    constructor(readonly previous: Scene_Map | Scene_Battle) {}

    update(): void {
        if (this.previous instanceof Scene_Battle && this.previous.resolveSharedTurn()) return;
        this.window.update();
        if (Input.trigger(Input.CANCEL) || Input.trigger(Input.MENU)) {
            Main.scene = this.previous;
        } else if (Input.trigger(Input.CONFIRM)) {
            if (Main.party.useItem(this.window.index, Main.player.actor())) {
                Main.scene = this.previous;
                if (this.previous instanceof Scene_Battle) this.previous.enemyTurn();
            }
        }
    }

    draw(): void {
        this.previous.draw();
        this.window.draw();
    }
}
