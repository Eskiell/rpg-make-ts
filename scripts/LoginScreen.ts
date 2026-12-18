// Online games use this section before the game starts. Disable it to use the built-in screen.
// The client owns the password field, account URL and network requests.
class LoginScreen {
    // Set customLayout to true to draw your own screen over the map or your PNG.
    // Coordinates are [x, y, width, height] on a 768 × 576 canvas. Omit unused labels.
    static customLayout = false;
    static create(gameTitle: string) {
        return {
            title: gameTitle,
            subtitle: "Sign in to enter the world.",
            nameLabel: "Username",
            passwordLabel: "Password",
            avatarLabel: "Avatar",
            playText: "Play",
            registerText: "Create account",
            showAvatars: true,
            panelPosition: "center", // "left", "center" or "right"
            background: "#1d283c",
            accent: "#74e4c6",
            backgroundImage: "", // Base64 PNG. Leave empty for the starting map.
            layout: this.customLayout ? {
                gameTitle: [64, 78, 460, 44],
                characterName: [64, 168, 304, 42],
                characterPassword: [64, 222, 304, 42],
                avatar1: [64, 280, 94, 78],
                avatar2: [169, 280, 94, 78],
                avatar3: [274, 280, 94, 78],
                nameHint: [64, 362, 304, 40],
                playGame: [64, 408, 304, 44],
                createAccount: [64, 462, 304, 44]
            } : undefined
        };
    }
}
