class Scene_Map {
    private sprites = new Spriteset_Map();
    private status = new Window_Status();

    update(): void {
        if (Input.trigger(Input.CANCEL)) {
            Main.scene = null;
        } else if (Main.message.visible()) {
            if (Input.trigger(Input.CONFIRM)) Main.message.advance();
        } else if (Input.trigger(Input.MENU)) {
            Main.scene = new Scene_Item(this);
        } else if (Input.trigger(Input.CONFIRM)) {
            Main.player.interact();
        } else {
            const direction = Input.dir4();
            if (direction) Main.player.moveStraight(direction);
        }
    }

    draw(): void {
        this.sprites.draw();
        this.status.draw();
        if (Main.message.visible()) Main.message.draw();
    }
}
