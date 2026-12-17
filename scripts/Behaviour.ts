// Only instantiated behaviours receive callbacks. Override the hooks you need.
abstract class Behaviour {
    private static instances = new Set<Behaviour>();
    private enabled = true;
    private started = false;
    private active = false;
    private removed = false;

    constructor() {
        Behaviour.instances.add(this);
    }

    protected start(): void {}
    protected onEnable(): void {}
    protected update(): void {}
    protected lateUpdate(): void {}
    protected draw(): void {}
    protected onDisable(): void {}
    protected destroy(): void {}

    isEnabled(): boolean {
        return this.enabled;
    }

    enable(): void {
        if (!this.removed) this.enabled = true;
    }

    disable(): void {
        this.enabled = false;
        if (this.active) {
            this.active = false;
            this.onDisable();
        }
    }

    remove(): void {
        if (this.removed) return;
        this.removed = true;
        Behaviour.instances.delete(this);
        try {
            this.disable();
        } finally {
            this.destroy();
        }
    }

    static beginFrame(): void {
        // Instances created inside a hook start on the next frame.
        for (const instance of [...this.instances]) {
            if (!instance.enabled || instance.active) continue;
            if (!instance.started) {
                instance.started = true;
                instance.start();
            }
            if (instance.enabled) {
                instance.active = true;
                instance.onEnable();
            }
        }
    }

    static updateAll(): void {
        for (const instance of this.instances) if (instance.active) instance.update();
    }

    static lateUpdateAll(): void {
        for (const instance of this.instances) if (instance.active) instance.lateUpdate();
    }

    static drawAll(): void {
        for (const instance of this.instances) if (instance.active) instance.draw();
    }

    static removeAll(): void {
        for (const instance of [...this.instances]) instance.remove();
    }
}
