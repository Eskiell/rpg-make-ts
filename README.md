# RPG Make TS

RPG Make TS is a C++20 and Qt Widgets editor for top-down, tile-based role-playing games. It opens **The Willow Vale**, a playable sample with three linked maps. Press **F11** to edit TypeScript game logic and **F12** to run it. Use **Shift+F12** to test a [multiplayer world](#multiplayer-worlds). Choose **File → New Project** to start with a grass field or **File → Open Sample Project** to return to the example. Press F1 for a quick reference.

The map workflow follows the [RPG Maker XP mapping manual](https://www.rpg-maker.fr/dl/monos/aide/xp/source/rpgxp/map.html). The editor uses original artwork and a versioned JSON project format with the extension `.rpgw`. RPG Maker XP project files, the full RGSS API, RTP content and external autotile sheets are unsupported.

## Edit a map

- Right-click the project or a map in the tree to create a child map. Double-click a map to change its name, parent or dimensions. Cropping can remove tiles and events. Move any player start or transfer destinations outside the new bounds first.
- Select a layer in the strip above the map or the **Mode** menu. The active tab turns blue. Use F5, F6 and F7 for layers 1–3, Shift+F5 for layer 4 and Shift+F6 for layer 5. F8 selects **Events** and shows visible layers at full brightness.
- Each tile tab shows the number of tiles on that layer. Hover over the map to see the tile ID at the cursor alongside the count. The **Events** tab keeps its thumbnail and shows the event name at that position.
- Click the eye on a tab to hide or show that layer without changing the selection. A crossed-out eye means the layer is hidden. Click it again to edit that layer. The editor remembers visibility separately for each map until you close the project. Choose **View → Show All Layers** to restore the current map.
- Click the padlock on a layer or **Events** to protect its contents while keeping them visible. Locks apply to the current map for this editing session. You can still sample and copy locked tiles.
- **Alt/Option-click an eye** to isolate that layer. Repeat on the same eye to restore the previous view and selection mode. Picking a different tab exits isolation.
- **Alt/Option-click the map** to select the top visible event or tile layer without painting. Repeat at the same cell to cycle through the stack, including tiles drawn above characters.
- Double-click a layer tab or press F2 to name the active layer on this map. Leave the name blank to restore the numbered label. Layer names support undo and redo.
- **Dim others** (D) highlights the active layer by default. **Hide above** (H) temporarily hides higher layers and events. Press H again to restore their individual visibility settings. These controls only affect the editor. Playtesting and exports use the full map.
- Click a tile or drag across the palette to select a stamp. Double-click a built-in tree, house, well or lamp to pick all its tiles together. Right-drag on the canvas to sample the active layer. The top-left tile is transparent.
- Use Pencil (P), Rectangle (R), Ellipse (O), Flood Fill (F), Select (S) and Eraser (M). Select copies visible tile layers together. Cut, delete and paste skip hidden and locked layers. Click to place or press Escape to cancel. Events are edited separately.
- Press 1, 2 or 4 for full, half or quarter scale. G toggles the grid.
- **Tools → Material Manager** imports and exports PNG sheets. An imported sheet must be 256 pixels wide with complete rows of 32-pixel tiles. All maps share the palette. Imports are embedded in the project.
- **F9 → Tilesets** controls passage and draw order for built-in and imported tiles. Right-click a tile or selection in the palette to open its settings directly. Click or drag across tiles to select them. Changes affect every use of the selected tiles throughout the project.
- For a tree, select the four canopy tiles and choose **Walk behind**. They draw above the player and map events. Movement follows the ground underneath, so water and fences still block the path. Select the two trunk tiles and choose **Solid base**. The built-in trees already use these settings.
- To adjust either rule independently, use **Passage** and **Draw order**. The highest layer with an explicit passage setting controls movement. The blue arrow marks tiles drawn above characters. The preview shows the drawing order. Press **OK** and then **F12** to try walking through the map.
- **File → Export Map as PNG** renders all five tile layers at full size without the grid, events or start marker.

### Inspect collisions

Press **C** or click **Collisions**. Red cells block movement under the default TypeScript rules. Amber cells contain a solid event that depends on a switch. Hover over a cell to see the reason in the status bar. The overlay checks the entire map, including hidden layers. It follows passage settings from F9, so a walk-behind canopy can have passable ground underneath it.

The preview assumes the initial event state. Use F12 to test custom movement scripts, switch changes or events that run once.

### Reuse a selection as a prefab

1. Press **S** and drag over an area. Right-click the selection and choose **Save Selection as Prefab…** or use **Cmd/Ctrl+Shift+P**.
2. Name the prefab and choose which visible layers and events to include. Uncheck the ground to keep the terrain at the destination.
3. On any map in the project, press **B** to open **Prefab Library**. Double-click a prefab or click **Place**. A green outline marks a valid position. A red outline means the prefab would extend off the map, replace an existing event or have no editable content.
4. Click to place independent copies. Press **Esc** or right-click to finish. Transparent cells leave the destination intact. Hidden and locked destination layers are skipped. Each placement is one undo step.

Event commands and their transfer destinations are copied. The player start stays on its original map. Rename or delete library entries without changing placed copies. The sample project includes an apple tree, a vegetable garden and an inn with an entrance.

The library is saved in the project starting with version 0.13.0. Older editors may discard it on save. Game exports contain the placed copies and omit the editor library.

### Opening older projects

Three-layer TypeScript projects open with two empty upper layers. The loader updates the original passage loop in **Game_Map**. If you wrote a custom collision rule, check that it visits layer indices 4 through 0 in descending order. Saving or exporting writes five layers, which requires version 0.10.0 or later to reopen. Use **Save Project As** to keep a copy for the earlier editor.

Projects without layer names open with numbered tabs. Use version 0.11.0 or later to preserve custom names when saving.

## Add fog, particles and transitions

Double-click a map in the tree or press **Space** to open **Map Properties**. Each map has its own settings. The animated preview does not run project scripts. Press **OK** and then **F12** to try them in the game.

- **Fog** starts at zero opacity. Raise it to see moving mist. Adjust the zoom and X/Y drift in pixels per second. **Load PNG…** embeds a repeating texture up to 2048 × 2048 pixels. Use a seamless image with transparency. **Use mist** restores the built-in texture.
- **Particles** offers rain, snow, fireflies, embers and leaves. Adjust the count, horizontal wind and speed. Fog and particles draw over map characters and tree canopies, under windows and dialogue.
- **Map entry transition** belongs to the destination. Choose Instant, Fade to black, Fade to white, Crossfade, Wipe or Iris. Set the duration from 100 to 5000 ms and click **Preview**. The player pauses game logic during the transition. Moving within the same map does not trigger it.

Use these TypeScript calls in a **Script** event. Fog and particle changes last for the current session and stay with that map on return visits.

```ts
Main.map.setFog(45, 12, -3, 120);
Main.map.setParticles('fireflies', 80, 5, 100);
```

Use `setFog(0)` and `setParticles('none')` to clear the effects. The optional fourth and fifth arguments to `transfer` override the transition for one trip. Valid names are `instant`, `fade`, `white`, `crossfade`, `wipe` and `iris`.

```ts
Main.player.transfer(2, 9, 11, 'iris', 800);
```

New maps start with effects off and instant transitions.

## Build an encounter

1. Press F8, right-click a walkable cell and choose **Set Starting Position**. Double-click a different cell to add an event.
2. Pick a graphic and a trigger. **Action Button** runs when the player interacts with the cell. **Player Touch** runs when the player walks into it. Turn off **Block movement** for floor triggers.
3. Insert commands in order. For example, use **Battle Processing** followed by **Control Switch** set to switch 1, ON. Set **Run once** to remove the event after activation.
4. Create a chest with **Switch ON** set to 1, **Give Item** and **Run once**. The chest becomes available after the battle. The sample demonstrates this on Pinewood Trail.
5. For a doorway, use the **None** graphic, **Player Touch** and **Transfer Player**. Coordinates start at zero in the upper left. The status bar shows the cell under the pointer.

F9 opens the database for the hero, items, enemies and passage settings. Events support a single condition and an ordered list of seven command types. Each encounter has one enemy. Online players can [fight it together](#fight-the-same-monster). Offline progress lasts for the current session. Online characters use server saves. Audio and multiple event pages are outside this version.

## Script Editor (F11)

**Tools → Script Editor** opens the project's TypeScript sections. They share a global scope. Load a base class before its subclasses and keep **Main** last. Use the section list to share code across files. Imports, exports and external packages are unsupported.

The editor includes the TypeScript compiler and language service. Type `Main.player.` to see member suggestions or press **Cmd+Space** or **Ctrl+Space** in the code pane if the operating system leaves that shortcut available. The editor checks types against the ES2020 library and the project declarations. The game runs offline with embedded QuickJS. Neither the editor nor the player requires a browser or Node.js.

### Go to a definition

Hold **Command** on macOS or **Ctrl** on Windows and Linux and click an underlined name. F11 opens the matching section and selects the declaration. **Cmd+B** or **Ctrl+B** follows the name at the caret. Use **← Back**, **Cmd+[** or **Ctrl+[** to return to the call site.

Try these calls in **Main**.

| Click | Destination |
| --- | --- |
| `update` in `Graphics.update()` | `Graphics.update()` |
| `update` in `Main.player.update()` | `Game_Character.update()`, inherited by `Game_Player` |
| `update` in `Main.scene?.update()` | A menu of scene methods with their line numbers |

Navigation includes unchecked sections and uses the current draft without executing it. Inherited methods lead to the declaration on the base class. A union of scene types can offer several destinations.

### Change the damage formula

1. Select **Game_Actor**. Inside `attackDamage`, change the last multiplier from 1 to 2.

   ```ts
   attackDamage(target: Game_Battler): number {
       return super.attackDamage(target) * 2;
   }
   ```

2. Select **Main**. Remove `//` from `// battle(1);` below `Main.start();`.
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
| `Online`, `Village` (sample) | Multiplayer state, character saves and the cooperative lantern event |
| `Input`, `Graphics`, `Main` | Key bindings, drawing commands, initialization and frame updates |

The host creates a fresh QuickJS runtime per game, loads the database as `dataProject` and runs enabled sections in order. The editor compiles event snippets into functions before play. The C++ host calls `Main.frame(pressed, held)` directly and reads the returned draw commands. Returning `null` ends play.

### Run a TypeScript class every frame

Press **F11 → New Behaviour**. The editor inserts a class above **Main** and creates one instance at the end of the section. Replace the section with this example to draw a frame counter.

```ts
class FrameCounter extends Behaviour {
    private frames = 0;

    update(): void {
        this.frames++;
    }

    draw(): void {
        Graphics.text(200, 430, 240, 30, "Frame " + this.frames);
    }
}

new FrameCounter();
```

The [Behaviour](scripts/Behaviour.ts) constructor registers each instance. A subclass with a custom constructor must call `super()`. Use `start()` to access the player and map after initialization. [Main](scripts/Main.ts) controls the call order. Both sections are editable in F11.

| Hook | When it runs |
| --- | --- |
| `start()` | Once before the first active frame, including for instances created before **Main** loads |
| `onEnable()` | On first activation and when the instance resumes |
| `update()` | Each active frame after player and scene input |
| `lateUpdate()` | After every active instance has updated and the event interpreter has run |
| `draw()` | After the scene draws, for overlays such as a timer or health bar |
| `onDisable()` | When an active instance is disabled or removed |
| `destroy()` | Once on removal or normal game shutdown |

Use `this.disable()` to pause immediately. Keep a reference such as `const counter = new FrameCounter();` to call `counter.enable()` later. Activation happens at the start of a frame. Instances created during a frame wait until the next one. Use `this.remove()` to end an effect permanently. It skips all remaining hooks for that frame after cleanup.

To try the built-in example, check **Regeneration** in F11. Add `Main.player.actor().changeHp(-20);` below `Main.start();` in **Main** and press **F12**. The hero recovers 5 HP every 60 frames. The effect ends if the hero dies. The example starts unchecked in new projects.

Each saved project keeps its own source code. Changes to the starter scripts apply to newly created projects.

### Edit and test

- Insert new declarations above **Main**. Use the arrows to reorder sections and the context menu to cut, copy or paste them. F4 and F5 navigate sections. F6 duplicates a section.
- Use **Find** for text replacement and cross-section searches. The shortcuts on macOS are Cmd+F, Cmd+Shift+F, F3 and Cmd+G.
- **Check Types** checks syntax and types across enabled sections and event commands without executing them. **Playtest** runs the draft. Closing a failed preview returns to the corresponding TypeScript source line when available.
- **OK** and **Apply** update the project in memory. **Cancel** discards changes since the last Apply. Save the project to persist edits.
- Mira's map event calls `Village.greet();`. Talk to her twice to see the effect of a session variable.
- Press F8, open an event and choose **Insert → Script**. The command runs in a function with the interpreter as `this`. It can call shared functions and classes.

Try this example in a Script command or below `Main.start();`.

```ts
Main.party.gainGold(25);
Main.party.gainItem(1, 2);
Main.switches.set(3, true);
Main.variables.add(1);
const heroName: string = Main.player.actor().name;
message(heroName + " has " + Main.party.gold + " gold.");
```

Database IDs start at 1. Map coordinates start at 0. `Main.player.transfer(mapId, x, y)` changes the player's map and position immediately. `message(text)` and `battle(enemyId)` queue actions before the next event command.

Play only trusted projects. QuickJS runs project code inside the application. Each game has a 192 MiB JavaScript memory limit and a two-second execution deadline per section or frame. The compiler uses a separate runtime.

## Play and export

Use **Game → Playtest** (F12) or the green triangle. Use the arrow keys or WASD to move. Press Space or Enter to interact, advance dialogue and attack. I opens the inventory. Choose an item with the arrows and press Enter to use it. Escape closes the inventory or ends the session. Function keys on some Macs require Fn.

**File → Save Project** writes an editable `.rpgw` file. The editor and player accept the `RPG Make TS 1` format with the language set to `typescript`. Keep your original project for future edits.

### Export a game

1. Choose **File → Export Game…** (Cmd+Shift+E on macOS or Ctrl+Shift+E elsewhere). Select an installed client platform. Use the packaged editor for a self-contained macOS player.
2. Choose **Offline** to start directly in the game. Choose **Online** for a player that signs in to the developer's server. Enter the game hostname or IP, TCP port and account service origin. The address and login mode are fixed for the player.
3. For a local online test, use `127.0.0.1`, port `42770` and `http://127.0.0.1:8089`. For remote players, configure an HTTPS account origin and an address on a trusted network or VPN. Every player's loopback address points to their own machine. See the [server guide](server/README.md) before sharing.
4. Optionally include the server and dashboard for an online game. Select a **new** output folder and click **Export Game**. Save the project to retain the export settings. The output path stays local to the editor.
5. For desktop, share the entire `Client/` folder. Players open RPGPlayer with `Game.rpgw` beside it. For [mobile](#export-for-iphone-ipad-and-android), distribute the signed app. **Keep `Server/` private.** It contains the game snapshot, Linux Docker deployment, account service and admin dashboard. A release built by the packaged macOS editor also includes a local macOS launcher. Keys are created at first startup. Server saves and credentials are never copied from a running world.

The player has no hosting controls or command-line overrides for the game mode or server. An online player chooses **Create account** to open the registration site, then signs in inside the game. Each account owns one character. Offline games require no account. Game data and TypeScript are readable in the export. Never store private secrets in your scripts.

### Export for iPhone, iPad and Android

Choose **iOS** or **Android** in **File → Export Game…**. Set a unique, stable app ID such as `com.example.willow`. Both targets support offline games and online games with an optional private server. Use a reachable host and HTTPS account service for real devices. The device's loopback address points to the device itself.

The export creates a buildable project in `Client/`. The editor compiles TypeScript sections and event scripts into `Scripts.json` with line mappings. The app embeds this file, `Game.rpgw` and the QuickJS runtime. Edit scripts with F11, then export again to update the app. Replace `Client/Icon.png` with an opaque 1024 × 1024 PNG to change its icon.

On macOS, install the [mobile build tools](mobile/README.md) and select a build action after exporting. You can also run `Client/Build.command` or follow the manual build steps in `Client/README.md`.

- **Create Xcode Project** generates `Client/build-ios/RPGPlayer.xcodeproj` for iPhone and iPad. Select your signing team in Xcode, then run on a device or archive for distribution.
- **Build Debug APK** creates an ARM64 test app and reveals it in Finder. Online builds need OpenSSL 3 for Android. Build and sign a release APK or app bundle separately for distribution.

### Configure touch controls

Open **Game → Touch Controls…** or use **Touch Controls…** in a mobile export. Choose a joystick or four-way D-pad, select its side, and adjust scale, opacity and edge inset. The preview uses your starting map. Choose **Playtest…** to try the controls with a mouse or touchscreen. Apply and save the project to retain settings. Changes made inside Export Game are applied to the project when the export succeeds.

Movement sends arrow keys. The three buttons send Space (A), Escape (B) and I (bag) by default. Each can send a different key to your TypeScript `Input` code. The controls accept movement and actions at the same time. Desktop exports keep their keyboard controls. Online players can open **Chat** for messages, nearby players and **Leave**.

The starter scripts accept an optional final mobile hint in `Graphics.text` and `Window_Base.drawText`. The player resolves `{confirm}`, `{cancel}` and `{menu}` using the current button assignments and the starter input aliases. Existing projects keep their scripts.

### Design the login screen

Use **F11 → LoginScreen** and **Export Game → Online → Preview Login…**. The preview cannot send credentials. Disabling the section restores the built-in form. Projects from 0.16.0 get a default LoginScreen section when upgraded. The former multiplayer menu setting selects Online by default, so check the destination before exporting.

Mobile uses the script's text, colors, background, panel alignment and avatar visibility in a responsive two-column form. Fixed layout coordinates apply only on desktop. Select a mobile target before previewing to check its layout.

`LoginScreen.create(gameTitle)` runs in a separate TypeScript context before gameplay. It can choose text, accent and panel colors, avatar visibility, panel position or a base64 PNG backdrop. Set `customLayout = true` to position fields and buttons yourself. Each rectangle uses `[x, y, width, height]` on a 768 × 576 canvas. Include `characterName`, `characterPassword`, `nameHint`, `playGame` and `createAccount`. Other labels and avatars are optional. Invalid layouts fall back to the standard form. The client owns the password input, registration URL, request and session ticket. These are unavailable to the layout script.

### Install additional player templates

The editor uses its matching native player and looks for versioned platform templates under `RPG Make TS/Platforms/<platform>` in the operating system's application data directory. On macOS this starts in `~/Library/Application Support`. Only install trusted templates. To bundle additional targets with the macOS editor, build them before running `tools/bundle-macos.sh`. These commands place them in `build-ts/platforms/`.

- **Windows x64** — run `tools/package-windows.ps1` in a Windows x64 Qt MinGW environment or `python3 tools/package-windows.py` on Apple silicon with the prerequisites listed in that file. The cross-build uses pinned MSYS2 packages.
- **Linux** — run `tools/package-linux.sh arm64` or `tools/package-linux.sh x86_64` with Docker. These players target Debian 13 or compatible systems with glibc 2.39+, X11 or XWayland, fonts and CA certificates.
- **macOS** — build the editor and bundled player for Apple silicon (ARM64). The editor marks missing templates as unavailable. Local ad hoc signing does not include Apple notarization.

## Multiplayer worlds

Press **Shift+F12** or choose **Game → Multiplayer…**. Pick a name and an avatar, then select **Test with two players**. This starts a temporary local server and opens two game windows. Click a window to control that character. Press **T** to chat on the current map, **Enter** to send or **Esc** to cancel. Closing the lobby stops the server and discards preview progress.

In **The Willow Vale**, keep Rowan at the starting point. In the second window move one tile right, face up and press Space to speak with Mira. With another player within three steps, the two travelers light the lanterns and fireflies appear for everyone in Willowbrook. Edit this event in **F11 → Village**.

### Host or join an editor test world

In the editor lobby, choose **Start server** on one computer. For a trusted private network, check **Allow trusted LAN connections** first. Leave the lobby open. Choose **Join world** to play. Other editors need the same project and can join the host's LAN address on TCP port `42770`. Use different names. This development mode uses local profile keys. Keep the plain TCP port off the public Internet.

The server runs the project's TypeScript for each player. Clients send key changes and chat. The server resolves movement, collisions, transfers and events, then sends drawing commands to the local renderer. Characters can pass one another. Map chat, name tags and the nearby list follow map transfers. Inventory, switches and ordinary map events belong to each character.

### Fight the same monster

1. In the event editor (F8), edit a **Battle Processing** command. **Allow other players to join this battle** is on by default. Clear it to keep a duel personal even when online.
2. Use **Shift+F12 → Test with two players**. In The Willow Vale, head east across the bridge to Pinewood Trail. Walk one hero into the slime at (9, 9) and press Enter once. The other player sees the enemy's remaining HP on the map.
3. Walk the second hero into the same slime. Both battle windows show the party and one health bar. Each player can press Enter to attack or I to open their own inventory. The monster retaliates against the hero who acted if it survives. The other hero can keep attacking while the inventory is open.
4. With the default stats, the first attack takes the slime from 32 HP to 20. The second brings it to 8. The finishing blow gives each surviving participant 12 gold and unlocks their own chest.

The server groups players by map, event, command position and enemy. Separate slimes have independent HP. Each surviving participant runs the remaining event commands once. **Run once** applies per character. A player who disconnects leaves the fight and resumes at their last stable checkpoint. If everyone leaves or loses, the next attempt starts with a fresh enemy.

Offline play and standalone `battle(enemyId)` script calls stay individual. Edit damage in **Game_Actor** or **Game_Battler** and the battle display and rewards in **Scene_Battle**. The editor upgrades the original 0.14.0 **Online**, **Interpreter**, **Spriteset_Map**, **Scene_Battle** and **Scene_Item** sections together when all five are unchanged. Version 0.16.0 also upgrades the stock 0.15.0 **Online**, **Interpreter** and **Scene_Battle** sections together for administration and reward settings. If you customized one of them, compare those sections with a new project's F11 scripts and integrate the changes you want. Re-export the game for all players and the server after upgrading.

### Share a rule in F11

The **Online** section exposes `Online.connected`, `Online.name`, `Online.count` (the whole server) and `Online.players` (other characters on this map, with `name`, `x`, `y` and `graphic`). To count visits across all players, put this in an event's **Script** command.

```ts
if (Online.connected) {
    const visits = Online.get(2) + 1;
    Online.set(2, visits);
    message(`You are visitor ${visits}.`);
}
```

Shared IDs 1–999 hold finite numbers and default to zero. The sample reserves ID 1 for the lanterns. The server applies writes in player order within a tick. A shared change and a character checkpoint are separate saves, so make one-time shared rewards safe to repeat. The server loads a built-in adapter for older projects without an Online section. To edit that adapter or reference its types in older projects, add [Online.ts](scripts/Online.ts) as an enabled section before **Main**.

### Run a dedicated server

[RPG Make TS Server](server/README.md) hosts a world on a Linux VPS or a local computer with a private web dashboard. Use it to watch battles and process metrics, edit connected characters, manage chat and bans, tune rewards, and create or restore world backups. The Docker Compose setup includes PostgreSQL. For a local test after building, run `python3 server/panel.py` and open [the dashboard](http://127.0.0.1:8088/). The terminal prints the location of your admin key.

For a published online game use the deployment in `Server/`. The account service and the game engine run together. For private development the editor still accepts `--server`, `--online`, `--join` and `--play`. Server capacity defaults to 64 slots and can be configured from 1 to 256. Actual capacity depends on map size, scripts, player density and network speed.

The server writes a checkpoint about every 15 seconds, on disconnect and on shutdown. A character resumes from the last stable map state after an interrupted event or battle. The default adapter saves position, actor stats, gold, steps, items, switches, self switches and JSON-compatible variables. Removed maps and blocked return tiles fall back to the project start. Use one server per world directory.

Editor test saves and local character keys live under `RPG Make TS/Worlds/<worldId>` and `RPG Make TS/Profiles` in the system's application data directory. On macOS this is `~/Library/Application Support`. Each project keeps its world ID across edits and exports. Keep the same host address, port, name and local profile directory when reconnecting. Back up both the world and the players' key files. The server stores only a hash of each key. Use `--world-dir` on the server or `--profile-dir` with `--join` to select other directories.

## Build on macOS

Install Xcode Command Line Tools, CMake, Ninja and Qt 6.5 or later with Widgets, Network and Test. On the first configure, CMake downloads [QuickJS](https://bellard.org/quickjs/) and [TypeScript](https://www.typescriptlang.org/) and checks their SHA-256 digests. Versions and download locations are pinned in [cmake/TypeScript.cmake](cmake/TypeScript.cmake). The build links QuickJS and embeds the compiler and declaration files in the editor and player.

```sh
brew install cmake ninja qtbase
cmake -S . -B build-ts -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=/usr/bin/clang -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase)"
cmake --build build-ts --parallel
ctest --test-dir build-ts --output-on-failure
open "build-ts/RPG Make TS.app" --args --scripts
```

The automated tests use temporary loopback sockets. To check the dedicated server with simulated players, run `python3 tools/test-world.py "build-ts/RPG Make TS.app/Contents/MacOS/RPG Make TS" 64`. It starts a disposable sample world, checks map presence, chat, movement and shutdown saves, then removes its temporary data.

Package the editor and its standalone player with Qt libraries in a fresh output directory.

```sh
tools/bundle-macos.sh build-ts build-ts/dist
open "build-ts/dist/RPG Make TS.app"
```

The script uses macdeployqt and ad hoc code signing. This local build has no Developer ID signature or notarization. Verify each exported client on the target OS before distributing it.

The editor accepts an optional project path, `--scripts [project.rpgw]`, `--play [project.rpgw]` and `--export-game <folder> [project.rpgw]` for the native player folder, or `--export-release <folder> [project.rpgw]` for a complete release using saved export settings. Omitting the path uses the sample.

## Source layout

- `src/project.*`, `src/storage.cpp` and `src/package.cpp` handle the data model, persistence and game export.
- `src/editor.*`, `src/canvas.cpp`, `src/dialogs.*` and `src/icons.cpp` implement the editor.
- `src/art.*` and `src/tiles.cpp` draw the built-in pixel art, characters and terrain borders.
- `scripts/*.ts` supply the editable game code. The sample adds `Village.ts`.
- `src/scripteditor.cpp` and `src/starter.cpp` implement F11 and load TypeScript templates.
- `src/compiler.js` hosts the compiler, type checker, source mapping and language service.
- `src/scripts.cpp` manages QuickJS contexts, diagnostics and calls to the game.
- `src/play.*` forwards keyboard input and renders the frames returned by the scripts.
- `server/` contains the web dashboard and deployment scripts. `src/servermain.cpp`, `src/administration.cpp` and `src/worldstore.cpp` run the dedicated server, control the world and persist records.
- `src/worldserver.cpp`, `src/online*` and `src/worldwire.h` implement the world server, clients, lobby and launch modes.
- `tests/online*.cpp` exercise multiplayer sessions, world persistence and the two-window lobby.
- `tests/tests.cpp` checks editing, storage, TypeScript, events, combat and the exported player. Set `RPG_PREVIEWS` to an existing directory to capture test windows.

See `Contents/Resources/ThirdPartyNotices.txt` in the macOS bundles for the QuickJS and TypeScript licenses.
