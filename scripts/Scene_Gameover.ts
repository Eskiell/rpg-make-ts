class Scene_Gameover {
    update(): void {
        if (Input.trigger(Input.CONFIRM) || Input.trigger(Input.CANCEL)) Main.scene = null;
    }

    draw(): void {
        Graphics.rect(0, 0, 640, 480, "#151125");
        Graphics.text(0, 176, 640, 80, "Game Over", 40);
        Graphics.text(0, 260, 640, 40, "Enter to close", 16, "center", "#ffffff", "{confirm} to close");
    }
}
