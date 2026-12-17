class Game_Event extends Game_Character {
    id: number;
    name: string;
    graphic: number;
    solid: boolean;
    touch: boolean;
    commands: RPG_EventCommand[];
    private key: string;
    private once: boolean;
    private condition: number;

    constructor(map: Game_Map, data: EventData) {
        super(data.cell % map.width, Math.floor(data.cell / map.width));
        this.id = data.cell + 1;
        this.key = `${map.mapId}/${this.id}/A`;
        this.name = data.name;
        this.graphic = data.graphic;
        this.solid = data.solid;
        this.touch = data.touch;
        this.once = data.once;
        this.condition = data.condition;
        this.commands = data.commands.map((row, i) => {
            const command = new RPG_EventCommand(...row);
            if (command.code === 6) command.script = eventScripts[`${map.mapId}/${this.id}/${i}`];
            return command;
        });
    }

    active(): boolean {
        if (this.once && Main.selfSwitches.get(this.key)) return false;
        return !this.condition || Main.switches.get(this.condition);
    }

    start(): void {
        if (!this.active()) return;
        if (this.once) Main.selfSwitches.set(this.key, true);
        Main.interpreter.setup(this);
    }
}
