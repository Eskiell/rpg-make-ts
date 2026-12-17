// Mira calls Village.greet() from her map event.
class Village extends Behaviour {
    private static readonly lanterns = 1; // Shared world variable.

    static greet(): void {
        if (Online.connected && !Online.get(Village.lanterns)) {
            const {x, y} = Main.player;
            const companion = Online.players.some(p => Math.abs(p.x - x) + Math.abs(p.y - y) <= 3);
            if (!companion) {
                message("Bring a friend close to me. It takes two travelers to light the village lanterns!");
                return;
            }
            Online.set(Village.lanterns, 1);
            message("You lit the lanterns together! The fireflies are back in Willowbrook.");
            return;
        }
        if (Main.variables.add(1) === 1) {
            message("The lanterns are lit! Cross the bridge and follow the eastern road to Pinewood Trail.");
        } else {
            message(`Welcome back, ${Main.player.actor().name}!`);
        }
        message("If you need to rest, try the inn with the red roof northwest of here.");
    }

    // Apply the shared result to everyone in Willowbrook, including later arrivals.
    lateUpdate(): void {
        if (Online.connected && Main.map.mapId === 1 && Online.get(Village.lanterns)) {
            Main.map.setParticles("fireflies", 80);
            this.remove();
        }
    }
}

new Village();
