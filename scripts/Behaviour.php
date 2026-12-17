<?php

// Create a subclass and instantiate it once. Main runs the hooks each frame.
abstract class Behaviour
{
    private static array $instances = [];
    private bool $enabled = true;
    private bool $started = false;
    private bool $active = false;
    private bool $removed = false;

    public function __construct()
    {
        self::$instances[spl_object_id($this)] = $this;
    }

    // Override only the hooks you need.
    protected function start() {}
    protected function onEnable() {}
    protected function update() {}
    protected function lateUpdate() {}
    protected function draw() {}
    protected function onDisable() {}
    protected function destroy() {}

    public function isEnabled(): bool
    {
        return $this->enabled;
    }

    public function enable(): void
    {
        if (!$this->removed) {
            $this->enabled = true;
        }
    }

    public function disable(): void
    {
        $this->enabled = false;
        if ($this->active) {
            $this->active = false;
            $this->onDisable();
        }
    }

    public function remove(): void
    {
        if ($this->removed) {
            return;
        }
        $this->removed = true;
        unset(self::$instances[spl_object_id($this)]);
        try {
            $this->disable();
        } finally {
            $this->destroy();
        }
    }

    // Activate only at the start of a frame, after Main has initialized the game.
    public static function beginFrame(): void
    {
        foreach (self::$instances as $instance) {
            if (!$instance->enabled || $instance->active) {
                continue;
            }
            if (!$instance->started) {
                $instance->started = true;
                $instance->start();
            }
            if ($instance->enabled) {
                $instance->active = true;
                $instance->onEnable();
            }
        }
    }

    // Recheck each instance in case an earlier hook disabled or removed it.
    private static function activeInstances(): Generator
    {
        foreach (self::$instances as $instance) {
            if ($instance->active) {
                yield $instance;
            }
        }
    }

    public static function updateAll(): void
    {
        foreach (self::activeInstances() as $instance) {
            $instance->update();
        }
    }

    public static function lateUpdateAll(): void
    {
        foreach (self::activeInstances() as $instance) {
            $instance->lateUpdate();
        }
    }

    public static function drawAll(): void
    {
        foreach (self::activeInstances() as $instance) {
            $instance->draw();
        }
    }

    public static function removeAll(): void
    {
        foreach (self::$instances as $instance) {
            $instance->remove();
        }
    }
}

// Also clean up when the player closes the window.
register_shutdown_function([Behaviour::class, 'removeAll']);
