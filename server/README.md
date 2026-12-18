# RPG Make TS Server

Run a persistent multiplayer world without a desktop. The C++ server runs each character's TypeScript and owns shared battles and saves. A small Python service hosts the dashboard and sends commands over private process pipes. Only players use the game socket.

## Online game exports

Keep the `Server/` folder from **File → Export Game…** private. The game is already installed. Distribute only the `Client/` folder. The game and account addresses are set by the developer at export time. Export again to change them.

- **macOS test.** For a client configured for loopback, open `Start Server.command` in the exported `Server/` directory if included. Use Python 3.10+ with scrypt support. The launcher opens the dashboard in your browser and reveals `admin.token`. The private JSON world lives in `~/Library/Application Support/RPG Make TS/Server/<worldId>`. Keep the terminal open. Use Control+C to save and stop. Stop any other world using the same ports first.
- **Linux VPS.** From the exported `Server/` directory, run `./server/manage.sh build` once to build this engine version, then follow step 3 below. The export configures the game port automatically. The default account service port is 8089. HTTPS deployments need a TLS reverse proxy for the player site. The default host bindings are private.
- **Test the player.** Open RPGPlayer in the matching Client folder. **Create account** opens `/register`. Pick a username of 1–16 letters, decimal digits, underscores or hyphens and a password of 12–128 characters. Return to the game, enter the credentials, choose an avatar and select **Play**. Offline exports start immediately.

### Public account site and private dashboard

The registration page and `POST /api/register` and `POST /api/login` run on their own HTTP listener only for online projects. For remote deployment, use an HTTPS origin such as `https://accounts.example.com` in Export Game. Terminate TLS at your reverse proxy on the VPS and forward that origin to `127.0.0.1:8089` only. Leave the dashboard on `127.0.0.1:8088`. The client allows plain HTTP for loopback testing only. Choose a trusted VPN address or an SSH tunnel for the separate game connection. The engine still uses plain TCP for gameplay.

Each case-insensitive username maps to one character. The server stores a salt and a [scrypt verifier](https://cheatsheetseries.owasp.org/cheatsheets/Password_Storage_Cheat_Sheet.html) in the same JSON or PostgreSQL world as the saves. Sign-in issues a one-use ticket valid for 30 seconds. Restarting or stopping the world invalidates outstanding tickets. Registration cannot claim an existing legacy save. There is no password reset or migration of old editor profiles. Backups include password verifiers and should be kept private. The application allows two concurrent password computations. Allow memory for around 128 MiB per active computation in addition to the game and database. Configure registration and request limits at the proxy before opening a public site.

## Start on a Linux VPS

Use a current Docker Engine with Compose v2 (including `up --wait`), OpenSSL, a shell and an SSH account. The first build downloads Debian packages, QuickJS and TypeScript. The source kit builds for the Docker host's architecture. A desktop, Node.js and the editor are unnecessary on the VPS.

1. From the full repository, run `python3 tools/package-server.py` to produce the Linux source kit. If you already have the archive, start with the upload. Substitute your SSH destination for `user@vps` throughout.

   ```sh
   scp build-ts/rpg-make-ts-server-0.17.0-linux.tar.gz user@vps:
   ssh user@vps
   tar -xzf rpg-make-ts-server-0.17.0-linux.tar.gz
   cd rpg-make-ts-server-0.17.0
   ```

2. Choose the game **before first startup**. The default is **The Willow Vale**. To run your own game, export it from RPG Make TS and copy its `Game.rpgw` into `server/project/Game.rpgw`. For example, after uploading the file to your home directory on the VPS, run the following on the VPS.

   ```sh
   install -d -m 700 server/project
   install -m 644 "$HOME/Game.rpgw" server/project/Game.rpgw
   ```

   Compose mounts this file read-only for the server user. Players need the same export, including the F11 scripts. Only run projects you trust. Each deployment keeps one world ID. To host a different world, use a separate deployment with a different `COMPOSE_PROJECT_NAME`, its own credentials and unused host ports.

3. Start the services from the extracted directory. The first run creates `server/.env` with private, random database passwords, builds any missing images and waits for both services.

   ```sh
   ./server/manage.sh up
   ./server/manage.sh status
   ./server/manage.sh key
   ```

   The last command prints the administrator key. Run it in a private terminal. The key grants full control of this world. Keep `server/.env` and the database volume together. Changing the passwords in that file alone will break access to an initialized database.

4. On your own computer, open an [SSH tunnel](https://man.openbsd.org/ssh.1#L) and keep it running.

   ```sh
   ssh -N -o ExitOnForwardFailure=yes -L 127.0.0.1:8088:127.0.0.1:8088 -L 127.0.0.1:42770:127.0.0.1:42770 user@vps
   ```

   Open [the dashboard](http://127.0.0.1:8088/) and paste the key. Add `-L 127.0.0.1:8089:127.0.0.1:8089` to the tunnel for an online client configured with local accounts. For the built-in sample without an online export, use the editor's **Game → Multiplayer…** lobby and join `127.0.0.1:42770`.

### Connecting other players

The [published Docker ports](https://docs.docker.com/engine/network/port-publishing/) default to the VPS loopback interface. PostgreSQL stays on a private Docker network. **Keep the admin panel and game traffic off the public Internet.** The panel uses HTTP and character keys travel over plain TCP. Use a trusted private VPN or SSH forwarding. Keep the admin key and your shell account private.

With an HTTPS account site, players using their own authorized SSH forwarding access only need the game tunnel. For loopback account testing, add the account forward above as well.

```sh
ssh -N -o ExitOnForwardFailure=yes -L 127.0.0.1:42770:127.0.0.1:42770 player@vps
```

For a group using a VPN, set `RPG_GAME_BIND` in `server/.env` to the VPS's private VPN IPv4 address and run `./server/manage.sh up` again. Players then join that address directly over the VPN. Forward only port 8088 for administration. Leave the panel bound to loopback. The container's internal listen address shown in Overview can differ from the VPS address.

| Deployment setting | Default | Meaning |
| --- | --- | --- |
| `RPG_GAME_BIND` | `127.0.0.1` | VPS interface for game connections |
| `RPG_GAME_PORT` | `42770` | Game port on the VPS |
| `RPG_ACCOUNT_PORT` | `8089` | Registration and login on VPS loopback |
| `RPG_PANEL_PORT` | `8088` | Dashboard port on VPS loopback |
| `RPG_MAX_PLAYERS` | `64` | Connection limit from 1 to 256 |

Apply changes with `./server/manage.sh up`. Adjust tunnels and client addresses to match. The limit is a slot count. Test your actual maps and scripts to determine capacity.

## Operate the world

| Page | Controls |
| --- | --- |
| Overview | Save, stop or start the game. Stopping saves and disconnects everyone while the dashboard stays available. CPU and resident memory describe the game process. Latency averages the connected clients that have replied to a timing probe. |
| Players | Edit HP, XP, gold and inventory or teleport an online character while they stand idle on a map. Coordinates start at zero. Blocked tiles and event destinations are rejected. Kick disconnects once. Bans and mutes persist by case-insensitive character name. |
| Battles | Inspect active shared encounters, participants and remaining enemy HP. |
| Game rules | Set XP, gold and item drop multipliers from 0 to 100, plus a respawn delay from 0 to 86,400 seconds. |
| Console | Type `help` for available commands. Try `players`, `broadcast Maintenance in five minutes`, `save` or `backup`. The console accepts only game commands. |
| Logs | View the latest 100 events. The server keeps `server.log` and one rotated file at about 1 MiB each. |
| Backups | Create a snapshot or restore one after stopping the world. |

With the stock **Online** script, each survivor earns the enemy's maximum HP in XP, its configured gold and a 10% chance of item 1 before multipliers. Drop chance caps at 100%. XP accumulates without automatic leveling. A positive respawn delay lets each character repeat a defeated **Run once** battle event after the delay. Zero preserves the normal **Run once** rule. The script records the delay at victory. Existing timers keep their original deadlines.

Edit these rules in **F11 → Online**, **Interpreter** and **Scene_Battle**. The editor upgrades the stock 0.15.0 group only if all three sections are unchanged. For customized projects, merge the relevant code from a new project to enable character editing and rates. Re-export and update clients and server together.

## Persistence and recovery

The default Compose deployment stores records in PostgreSQL 17 using a dedicated `rpg` role. A database session lock protects each world ID. Losing that session shuts down the world so Compose can restart it and obtain a new lock. The last successful checkpoint survives. Active battles resume at the character's last stable map state. The server normally checkpoints about every 15 seconds, on disconnect and during graceful shutdown.

- **Save and recover.** Choose **Backups → Create backup**. To roll back, choose **Overview → Stop server**, restore a snapshot under **Backups**, then start the world again. The server checks the world ID and checksum and makes a safety backup first. A snapshot contains the shared world, characters, rules and moderation. It excludes the game project, logs, admin key, database credentials and player profile keys. Snapshots are limited to 128 MiB each. Keep an eye on free space and retain off-host copies.
- **Copy backups off the container.** After creating a snapshot, run the commands below from the deployment root. Transfer the private folder to protected storage on another machine. Also preserve the game export and player profiles separately.
- **Restore to another deployment.** Start the same project, stop gameplay in the panel and place the selected snapshot with its original name in `/data/backups/` inside the server container, readable by UID 10001. Refresh **Backups** and restore it. JSON and PostgreSQL use the same snapshot format. Use a fresh data directory when changing backends.

```sh
# Export snapshots from the running service
install -d -m 700 "$HOME/rpg-snapshots"
docker compose -f server/compose.yaml cp server:/data/backups/. "$HOME/rpg-snapshots/"
```

**Optional key rotation**

The next commands replace the key, restart the game service and disconnect players. Run them in a private terminal. Use `./server/manage.sh key` to retrieve the new key. Sign out when done administering the world.

```sh
docker compose -f server/compose.yaml exec -T server python3 -c 'import secrets, pathlib; pathlib.Path("/data/admin.token").write_text(secrets.token_urlsafe(36) + "\n")'
docker compose -f server/compose.yaml restart server
```

Run `./server/manage.sh logs` for startup errors. `stop` stops the services and `down` removes the containers while retaining their named volumes. Both commands disconnect all players. Use `up` to return. Compose restarts the services after a host reboot unless manually stopped. Starting the process starts gameplay, even after using **Stop server** in the dashboard.

Before an upgrade, make a backup and preserve `server/.env`. Run `./server/manage.sh down`, update the source or replace the game export, run `./server/manage.sh build` for source changes and then `./server/manage.sh up`. Reuse the same Compose project name and credentials to keep existing volumes.

## Local use and native builds

In a full macOS checkout with `build-ts/RPGMakeTSServer` built, double-click **server/Start Server.command**. It opens the browser and reveals `admin.token` in Finder. Open the file as text and paste the key into the dashboard. The launcher stores sample and custom game data separately under `~/Library/Application Support/RPG Make TS/Server`. Stop with Control+C. You can also run `python3 server/panel.py --world-dir ./server/data` from the project root.

For a native Linux build, use a C++20 compiler, CMake 3.21+, Ninja, Qt 6.5+ Core, Gui and Network development files, Python 3.10+ and optionally libpq. Qt Gui supplies image data types. The server uses no display server or Qt Widgets.

```sh
cmake -S . -B build-server -G Ninja -DCMAKE_BUILD_TYPE=Release -DRPG_SERVER_ONLY=ON -DRPG_WITH_POSTGRES=ON
cmake --build build-server --parallel 3
ctest --test-dir build-server --output-on-failure
cmake --install build-server --prefix "$HOME/.local/rpg-make-ts"
"$HOME/.local/rpg-make-ts/bin/rpg-server" --world-dir "$HOME/.local/share/rpg-make-ts/world"
```

The native launcher uses private JSON files by default. Omit `-DRPG_WITH_POSTGRES=ON` to build without libpq. To use an existing PostgreSQL database, set `RPG_DATABASE_URL` to a libpq connection string and supply credentials via the service environment or a [PostgreSQL password file](https://www.postgresql.org/docs/current/libpq-pgpass.html). The game role needs access to its database and permission to create and use `public.rpg_make_ts_records`. Never use the production database for tests.

Append a `Game.rpgw` path to select a project. Run `rpg-server --help` for address, port and capacity settings. Run `RPGMakeTSServer` directly only for worlds that use editor profiles. Online releases require the account service in `rpg-server`. Use a separate world directory for every game.
