// Direction codes follow the numeric keypad.
type Direction = 2 | 4 | 6 | 8;

class Game_Character {
    static readonly OFFSETS = { 2: [0, 1], 4: [-1, 0], 6: [1, 0], 8: [0, -1] };
    direction: Direction = 2;
    pattern = 1;
    moveFrames = 9;
    private lastX: number;
    private lastY: number;
    private remaining = 0;

    constructor(public x: number, public y: number) {
        this.lastX = x;
        this.lastY = y;
    }

    moveTo(x: number, y: number): void {
        this.lastX = this.x = x;
        this.lastY = this.y = y;
        this.remaining = 0;
    }

    front(): [number, number] {
        const [dx, dy] = Game_Character.OFFSETS[this.direction];
        return [this.x + dx, this.y + dy];
    }

    moving(): boolean {
        return this.remaining > 0;
    }

    update(): void {
        if (this.moving()) this.remaining--;
    }

    protected moveToTile(x: number, y: number): void {
        this.lastX = this.x;
        this.lastY = this.y;
        this.x = x;
        this.y = y;
        this.remaining = this.moveFrames;
        this.pattern = 3 - this.pattern;
    }

    private interpolate(last: number, now: number): number {
        const offset = (last - now) * 32 * this.remaining;
        return now * 32 + Math.trunc(offset / Math.max(1, this.moveFrames));
    }

    realX(): number {
        return this.interpolate(this.lastX, this.x);
    }

    realY(): number {
        return this.interpolate(this.lastY, this.y);
    }
}
