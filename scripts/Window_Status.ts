class Window_Status extends Window_Base {
    constructor() {
        super(12, 12, 324, 36);
    }

    draw(): void {
        const actor = Main.player.actor();
        this.drawBackground();
        this.drawText(0, 36, `${actor.name}     HP ${actor.hp} / ${actor.maxHp}      ${Main.party.gold} G`, 15);
    }
}
