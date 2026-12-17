class Input {
    static readonly DOWN = ["down", "s"];
    static readonly LEFT = ["left", "a"];
    static readonly RIGHT = ["right", "d"];
    static readonly UP = ["up", "w"];
    static readonly CONFIRM = ["return", "enter", "space", "z"];
    static readonly CANCEL = ["esc", "x"];
    static readonly MENU = ["i"];
    private static pressed: string[] = [];
    private static held: string[] = [];

    static update(pressed: string[], held: string[]): void {
        this.pressed = pressed;
        this.held = held;
    }

    static trigger(keys: string[]): boolean {
        return keys.some(key => this.pressed.includes(key));
    }

    static press(keys: string[]): boolean {
        return this.trigger(keys) || keys.some(key => this.held.includes(key));
    }

    static dir4(): Direction | 0 {
        for (const key of [...this.held, ...this.pressed].reverse()) {
            if (this.DOWN.includes(key)) return 2;
            if (this.LEFT.includes(key)) return 4;
            if (this.RIGHT.includes(key)) return 6;
            if (this.UP.includes(key)) return 8;
        }
        return 0;
    }
}
