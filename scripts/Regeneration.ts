// Enable this section in F11 and press F12 to try it.
class Regeneration extends Behaviour {
    private static readonly INTERVAL = 60;
    private static readonly HEAL = 5;
    private frames = 0;
    private panel!: Window_Base;

    start(): void {
        this.panel = new Window_Base(472, 12, 156, 36);
    }

    update(): void {
        const actor = Main.player.actor();
        if (actor.dead()) {
            this.remove();
            return;
        }
        if (++this.frames >= Regeneration.INTERVAL) {
            actor.changeHp(Regeneration.HEAL);
            this.frames = 0;
        }
    }

    draw(): void {
        const progress = Math.trunc(132 * this.frames / Regeneration.INTERVAL);
        this.panel.drawBackground();
        this.panel.drawText(0, 28, `Regen +${Regeneration.HEAL} HP`, 15);
        Graphics.rect(484, 40, 132, 3, "#384971");
        Graphics.rect(484, 40, progress, 3, "#78efbd");
    }
}

new Regeneration();
