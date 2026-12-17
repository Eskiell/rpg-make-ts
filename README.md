# RPG Make PHP

RPG Make PHP is a C++20 and Qt Widgets editor for top-down, tile-based role-playing games. It opens **The Willow Vale**, a playable sample with three linked maps. Choose **File → New Project** to start with a grass field or **File → Open Sample Project** to return to the example. Press F1 for a quick reference.

The map workflow follows the [RPG Maker XP mapping manual](https://www.rpg-maker.fr/dl/monos/aide/xp/source/rpgxp/map.html). The editor uses original artwork and a versioned JSON project format with the extension `.rpgw`. RPG Maker XP project files, the full RGSS API, RTP content and external autotile sheets are unsupported.

## Edit a map

- Right-click the project or a map in the tree to create a child map. Double-click a map to change its name, parent or dimensions. Cropping can remove tiles and events. Move any player start or transfer destinations outside the new bounds first.
- Select **Layer 1**, **Layer 2** or **Layer 3** with F5 through F7. Try ground on the first layer, fences on the second and buildings on the third.
- Click a tile or drag across the palette to select a stamp. Double-click a built-in tree, house, well or lamp to pick all its tiles together. Right-drag on the canvas to sample the active layer. The top-left tile is transparent.
- Use Pencil (P), Rectangle (R), Ellipse (O), Flood Fill (F), Select (S) and Eraser (M). The Select tool copies, cuts and clears all three tile layers together. After pasting, click to place or press Escape to cancel. Events are edited separately.
- Press 1, 2 or 4 for full, half or quarter scale. G toggles the grid, D dims other layers and H hides layers above the current one.
- **Tools → Material Manager** imports and exports PNG sheets. An imported sheet must be 256 pixels wide with complete rows of 32-pixel tiles. All maps share the palette. Imports are embedded in the project.
- **F9 → Tilesets** controls passage and draw order for built-in and imported tiles. Right-click a tile or selection in the palette to open its settings directly. Click or drag across tiles to select them. Changes affect every use of the selected tiles throughout the project.
- For a tree, select the four canopy tiles and choose **Walk behind**. They draw above the player and map events. Movement follows the ground underneath, so water and fences still block the path. Select the two trunk tiles and choose **Solid base**. The built-in trees already use these settings.
- To adjust either rule independently, use **Passage** and **Draw order**. The highest layer with an explicit passage setting controls movement. The blue arrow marks tiles drawn above characters. The preview shows the drawing order. Press **OK** and then **F12** to try walking through the map.
- **File → Export Map as PNG** renders the three tile layers at full size without the grid, events or start marker.

## Add fog, particles and transitions

Double-click a map in the tree or press **Space** to open **Map Properties**. Each map has its own settings. The animated preview does not run project scripts. Press **OK** and then **F12** to try them in the game.

- **Fog** starts at zero opacity. Raise it to see moving mist. Adjust the zoom and X/Y drift in pixels per second. **Load PNG…** embeds a repeating texture up to 2048 × 2048 pixels. Use a seamless image with transparency. **Use mist** restores the built-in texture.
- **Particles** offers rain, snow, fireflies, embers and leaves. Adjust the count, horizontal wind and speed. Fog and particles draw over map characters and tree canopies, under windows and dialogue.
- **Map entry transition** belongs to the destination. Choose Instant, Fade to black, Fade to white, Crossfade, Wipe or Iris. Set the duration from 100 to 5000 ms and click **Preview**. The player pauses game logic during the transition. Moving within the same map does not trigger it.

New projects also support these PHP calls in a **Script** event. Fog and particle changes last for the current session and stay with that map on return visits.

```php
Main::$map->setFog(45, 12, -3, 120);
Main::$map->setParticles('fireflies', 80, 5, 100);
```

Use `setFog(0)` and `setParticles('none')` to clear the effects. The optional fourth and fifth arguments to `transfer` override the transition for one trip. Valid names are `instant`, `fade`, `white`, `crossfade`, `wipe` and `iris`.

```php
Main::$player->transfer(2, 9, 11, 'iris', 800);
```

Existing projects open with effects off and instant transitions. They can use the editor settings without replacing their scripts. To use the new PHP calls in an older project, merge the changes to **Game_Map**, **Game_Player** and **Graphics** in F11. Export again to include the updated player.

## Build an encounter

1. Press F8, right-click a walkable cell and choose **Set Starting Position**. Double-click a different cell to add an event.
2. Pick a graphic and a trigger. **Action Button** runs when the player interacts with the cell. **Player Touch** runs when the player walks into it. Turn off **Block movement** for floor triggers.
3. Insert commands in order. For example, use **Battle Processing** followed by **Control Switch** set to switch 1, ON. Set **Run once** to remove the event after activation.
4. Create a chest with **Switch ON** set to 1, **Give Item** and **Run once**. The chest becomes available after the battle. The sample demonstrates this on Pinewood Trail.
5. For a doorway, use the **None** graphic, **Player Touch** and **Transfer Player**. Coordinates start at zero in the upper left. The status bar shows the cell under the pointer.

F9 opens the database for the hero, items, enemies and passage settings. Events support a single condition and an ordered list of seven command types. Combat is a one-hero, one-enemy encounter. Game progress, inventory and switches last for the current session. Audio, persistent game saves and multiple event pages are outside this version.

## Script Editor (F11)

**Tools → Script Editor** follows the [XP section workflow](https://www.rpg-maker.fr/dl/monos/aide/xp/source/rpgxp/script.html). PHP is the only scripting language. Each project stores its own PHP source for the game rules and scenes. The macOS editor and player each include a private [PHP CLI](https://www.php.net/manual/en/features.commandline.php). Games run offline without a web server.

### Go to a definition

Hold **Command** on macOS or **Ctrl** on Windows and Linux and click an underlined name. F11 opens the matching section and selects the declaration. **Cmd+B** or **Ctrl+B** follows the name at the caret. Use **← Back**, **Cmd+[** or **Ctrl+[** to return to the call site.

Try these calls in **Main**.

| Click | Destination |
| --- | --- |
| `update` in `Graphics::update()` | `Graphics::update()` |
| `update` in `self::$player->update()` | `Game_Character::update()`, inherited by `Game_Player` |
| `update` in `self::$scene?->update()` | A menu of scene methods with their line numbers |

The editor indexes the current draft, including unchecked sections, without running any project code. It follows project functions, classes, properties and methods using PHP tokens, declared types, assignments and inheritance. Dynamic calls can have several candidates or no known destination. Comments, strings and built-in PHP functions have no project declaration.

### Change the damage formula

1. Select **Game_Actor**. Inside `attackDamage`, change the last multiplier from 1 to 2.

   ```php
   public function attackDamage(Game_Battler $target): int
   {
       return parent::attackDamage($target) * 2;
   }
   ```

2. Select **Main**. Remove `//` from `// battle(1);` below `Main::start();`.
3. Press F12 to test the draft. Press Enter once. In the sample, the slime now has 8 HP left. The default attack leaves 20 HP.
4. Press Escape to return to F11. Comment out `battle(1);` to start on the map again. Choose **OK** and save the project. The next export includes the change without a C++ rebuild.

### Find a rule

| Editable sections | Responsibilities |
| --- | --- |
| `Game_Battler`, `Game_Actor`, `Game_Enemy` | HP, damage, healing and initial stats |
| `Game_Party`, `Game_Switches`, `Game_Variables` | Party members, gold, inventory, switches and variables |
| `Game_Character`, `Game_Player`, `Game_Map` | Movement speed, collision checks, transfers and event interaction |
| `Game_Event`, `Interpreter` | Triggers, conditions, command order and event scripts |
| `RPG_Data` | Database records and map data from the editor |
| `Scene_Map`, `Scene_Battle`, `Scene_Item`, `Scene_Gameover` | Scene transitions, attacks, rewards, menus and defeat |
| `Window_*`, `Spriteset_Map` | Dialogue, status, inventory, sprites and camera |
| `Input`, `Graphics`, `Main` | Key bindings, drawing commands, initialization and frame updates |

The C++ host starts a fresh PHP process for each game. It passes the database in `$data_project` and loads enabled sections in order. On every frame it sends the pressed and held keys to `Main::frame($pressed, $held)`. PHP returns the drawing commands for the map, sprites, rectangles and text. Returning `null` closes the game.

### Run a PHP class every frame

Press **F11 → New Behaviour**. The editor inserts a PHP class above **Main** and creates one instance at the end of the section. Keep the methods you need and press **F12** to try them. For example, replace the generated section with this short counter.

```php
<?php

class FrameCounter extends Behaviour
{
    private int $frames = 0;

    public function update(): void
    {
        $this->frames++;
    }

    public function draw(): void
    {
        Graphics::text(200, 430, 240, 30, "Frame $this->frames");
    }
}

new FrameCounter();
```

**Behaviour** keeps each instance alive across scene and map changes. Creating an instance registers it. If you define a constructor, call `parent::__construct();`. Put initialization that needs the player or map in `start()`. **Main** controls the call order. Both sections are editable in F11.

| Hook | When it runs |
| --- | --- |
| `start()` | Once before the first active frame, including for instances created before **Main** loads |
| `onEnable()` | On first activation and when the instance resumes |
| `update()` | Each active frame after player and scene input |
| `lateUpdate()` | After every active instance has updated and the event interpreter has run |
| `draw()` | After the scene draws, for overlays such as a timer or health bar |
| `onDisable()` | When an active instance is disabled or removed |
| `destroy()` | Once on removal or normal game shutdown |

Use `$this->disable()` to pause immediately. Keep a reference such as `$counter = new FrameCounter();` to call `$counter->enable()` later. Activation happens at the start of a frame. Instances created during a frame wait until the next one. Use `$this->remove()` to end an effect permanently. It skips all remaining hooks for that frame after cleanup.

To try the built-in example, check **Regeneration** in F11. Add `Main::$player->actor()->changeHp(-20);` below `Main::start();` in **Main** and press **F12**. The hero recovers 5 HP every 60 frames. The effect ends if the hero dies. The example starts unchecked in new projects.

Saved projects keep their own scripts. To add the lifecycle to an earlier PHP project, copy [Behaviour](scripts/Behaviour.php) above the other sections and merge the `Behaviour::` calls from [Main](scripts/Main.php) into its frame loop. [Regeneration](scripts/Regeneration.php) is optional.

### Edit and test

- Insert new declarations above **Main**. Use the arrows to reorder sections and the context menu to cut, copy or paste them. F4 and F5 navigate sections. F6 duplicates a section.
- Use **Find** for text replacement and cross-section searches. The shortcuts on macOS are Cmd+F, Cmd+Shift+F, F3 and Cmd+G.
- **Check Syntax** uses `php -l` on the enabled sections without running the game. **Playtest** runs the current draft. When a PHP exception points to a section, closing the preview selects that section and line.
- **OK** and **Apply** update the project in memory. **Cancel** discards changes since the last Apply. Save the project to persist edits.
- The map event for Mira calls `Village::greet();`. Talk to her twice to see the effect of a session variable.
- Press F8, open an event, choose **Insert → Script** and call your PHP methods. A snippet can omit the opening `<?php` tag. End statements with semicolons.

Try this example in a Script command or below `Main::start();`.

```php
Main::$party->gainGold(25);
Main::$party->gainItem(1, 2);
Main::$switches->set(3, true);
Main::$variables->add(1);
$name = Main::$player->actor()->name;
$gold = Main::$party->gold;
message("Welcome, $name! You have $gold gold.");
```

Database IDs start at 1. Map coordinates start at 0. `Main::$player->transfer($mapId, $x, $y);` changes the map and position immediately. `message($text);` and `battle($enemyId);` queue actions before the next event command.

Only play projects you trust. The player runs user-supplied PHP. It uses a temporary working directory, a restricted CLI configuration and a two-second timeout for each section or frame. These limits do not provide a complete security sandbox.

## Play and export

Use **Game → Playtest** (F12) or the green triangle. Use the arrow keys or WASD to move. Press Space or Enter to interact, advance dialogue and attack. I opens the inventory. Choose an item with the arrows and press Enter to use it. Escape closes the inventory or ends the session. Function keys on some Macs require Fn.

**File → Save Project** writes an editable `.rpgw` file. The editor and player accept only the `RPG Make PHP 1` format with PHP scripts. **File → Create Game Folder** creates a fresh folder containing the game snapshot and RPGPlayer. Keep `Game.rpgw` next to the player. Launch RPGPlayer to play. A later export requires a new folder name. For a macOS game with bundled Qt libraries, export from the packaged editor described below.

## Build on macOS

Install Xcode Command Line Tools, CMake, Ninja and Qt 6.5 or later with Widgets and Test. The first macOS build downloads the [PHP 8.5.14 sources](https://www.php.net/releases/index.php?json&version=8.5.14), verifies the SHA-256 digest and builds a CLI with multibyte string support. PHP is private to the build directory and the two app bundles.

```sh
brew install cmake ninja qtbase
cmake -S . -B build-php -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=/usr/bin/clang -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase)"
cmake --build build-php --parallel
ctest --test-dir build-php --output-on-failure
open "build-php/RPG Make PHP.app" --args --scripts
```

Package the editor and its standalone player with Qt libraries in a fresh output directory.

```sh
tools/bundle-macos.sh build-php build-php/dist
open "build-php/dist/RPG Make PHP.app"
```

The script uses macdeployqt and ad hoc code signing. This local build has no Developer ID signature or notarization. Other platforms have not been tested. They require a PHP CLI on the system path with the `mbstring` and `tokenizer` extensions and PHP 8.3 or later for multi-file linting.

The editor accepts an optional project path, `--scripts [project.rpgw]`, `--play [project.rpgw]` and `--export-game <folder> [project.rpgw]`. Omitting the path uses the sample.

## Source layout

- `src/project.*`, `src/storage.cpp` and `src/package.cpp` handle the data model, persistence and game export.
- `src/editor.*`, `src/canvas.cpp`, `src/dialogs.*` and `src/icons.cpp` implement the editor.
- `src/art.*` and `src/tiles.cpp` draw the built-in pixel art, characters and terrain borders.
- `scripts/*.php` supply the editable game code. The sample adds `Village.php`.
- `src/scripteditor.cpp` and `src/starter.cpp` implement F11 and load PHP templates. `src/definitions.php` indexes declarations and call sites for navigation.
- `src/scripts.cpp` and `src/worker.php` handle PHP startup, diagnostics and communication.
- `src/play.*` forwards keyboard input and draws the frames returned by PHP.
- `tests/tests.cpp` checks editing, storage, PHP, events, combat and the exported player. Set `RPG_PREVIEWS` to an existing directory to capture test windows.

This product includes PHP software, freely available from <http://www.php.net/software/>. See `Contents/Resources/PHP-Notices.txt` in each macOS bundle.
