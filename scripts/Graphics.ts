type DrawCommand = (string | number)[];

class Graphics {
    static readonly WIDTH = 640;
    static readonly HEIGHT = 480;
    static frameCount = 0;
    static commands: DrawCommand[] = [];
    static nextTransition: [Transition, number] | null = null;

    static update(): void {
        this.frameCount++;
        this.commands = [];
    }

    static map(id: number, scrollX: number, scrollY: number): void {
        const fx = RPG_Data.maps[id].effects;
        const [transition, duration] = this.nextTransition ?? [fx.transition, fx.duration];
        this.nextTransition = null;
        this.commands.push(["map", id, scrollX, scrollY, fx.fogOpacity, fx.fogZoom, fx.fogX, fx.fogY,
                            fx.particles, fx.count, fx.wind, fx.speed, transition, duration]);
    }

    static sprite(graphic: number, x: number, y: number, size = 32, direction: Direction = 2, pattern = 0): void {
        const facing = {2: 0, 4: 1, 6: 2, 8: 3};
        this.commands.push(["sprite", graphic, x, y, size, facing[direction], pattern]);
    }

    static rect(x: number, y: number, width: number, height: number, color: string,
                alpha = 255, radius = 0, border = ""): void {
        this.commands.push(["rect", x, y, width, height, color, alpha, radius, border]);
    }

    static text(x: number, y: number, width: number, height: number, text: string,
                size = 16, align = "center", color = "#ffffff", mobileText?: string): void {
        const command: DrawCommand = ["text", x, y, width, height, text, size, align, color];
        // The same online frame can reach players using different controls.
        if (mobileText !== undefined) command.push(mobileText);
        this.commands.push(command);
    }
}
