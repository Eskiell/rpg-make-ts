<?php

class MyBehaviour extends Behaviour
{
    public function start(): void
    {
        // Set up this instance once, before its first update.
    }

    public function update(): void
    {
        // Run once per frame while enabled.
    }

    public function lateUpdate(): void
    {
        // Read the final state after all updates.
    }

    public function draw(): void
    {
        // Draw on top of the scene with Graphics.
    }

    public function destroy(): void
    {
        // Clean up when removed or when the game ends.
    }
}

// Call $this->remove() inside a hook to end this behaviour.
new MyBehaviour();
