#!/bin/sh
# Start the local dashboard and reveal the private sign-in file in Finder.
set -eu
cd "$(dirname "$0")/.."
if [ ! -x build-ts/RPGMakeTSServer ]; then
    echo 'Build RPGMakeTSServer first. See server/README.md for instructions.' >&2
    exit 1
fi
world="$HOME/Library/Application Support/RPG Make TS/Server"
if [ -f server/project/Game.rpgw ]; then
    set -- server/project/Game.rpgw
    world="$world/Project"
else
    set --
    world="$world/Sample"
fi
echo "Copy the key from admin.token into the dashboard. Press Control+C here to stop."
exec python3 server/panel.py --open-browser --world-dir "$world" "$@"
