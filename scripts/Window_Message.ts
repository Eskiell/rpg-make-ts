class Window_Message extends Window_Base {
    static readonly LINES = 4;
    static readonly COLUMNS = 54;
    private lines: string[] = [];

    constructor() {
        super(12, 324, 616, 144);
    }

    visible(): boolean {
        return this.lines.length > 0;
    }

    show(text: string): void {
        if (!text.trim()) return;
        const width = Window_Message.COLUMNS;
        for (const paragraph of text.split("\n")) {
            let line = "";
            for (const word of paragraph.trim().split(/\s+/u)) {
                const letters = Array.from(word);
                if (line && Array.from(line).length + 1 + letters.length > width) {
                    this.lines.push(line);
                    line = "";
                }
                while (letters.length > width) this.lines.push(letters.splice(0, width).join(""));
                line = (line ? line + " " : "") + letters.join("");
            }
            this.lines.push(line);
        }
    }

    advance(): void {
        this.lines.splice(0, Window_Message.LINES);
    }

    draw(): void {
        this.drawBackground();
        this.lines.slice(0, Window_Message.LINES).forEach((line, i) => {
            this.drawText(10 + i * 25, 25, line, 18, "left");
        });
        this.drawText(112, 22, "Enter   ▼", 14, "right", "{confirm}   ▼");
    }
}
