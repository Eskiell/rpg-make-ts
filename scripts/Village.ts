// Mira calls Village.greet() from her map event.
class Village {
    static greet(): void {
        if (Main.variables.add(1) === 1) {
            message("The lanterns are lit! Cross the bridge and follow the eastern road to Pinewood Trail.");
        } else {
            message(`Welcome back, ${Main.player.actor().name}!`);
        }
        message("If you need to rest, try the inn with the red roof northwest of here.");
    }
}
