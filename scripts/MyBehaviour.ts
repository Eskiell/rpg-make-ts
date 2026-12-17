class MyBehaviour extends Behaviour {
    start(): void {
        // Set up this instance once, before its first update.
    }

    update(): void {
        // Run once per frame while enabled.
    }

    lateUpdate(): void {
        // Read the final state after all updates.
    }

    draw(): void {
        // Draw on top of the scene with Graphics.
    }

    destroy(): void {
        // Clean up when removed or when the game ends.
    }
}

// Call this.remove() inside a hook to end this behaviour.
new MyBehaviour();
