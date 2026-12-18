class Window_Base {
    constructor(public x: number, public y: number, public width: number, public height: number) {}

    drawBackground(): void {
        Graphics.rect(this.x, this.y, this.width, this.height, "#19274d", 237, 6, "#e5ebff");
    }

    drawText(y: number, height: number, text: string, size = 16, align = "center", mobileText?: string): void {
        Graphics.text(this.x + 14, this.y + y, this.width - 28, height, text, size, align, "#ffffff", mobileText);
    }
}
