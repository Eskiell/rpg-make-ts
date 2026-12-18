#!/bin/bash
set -eu
build_dir="${1:-build}"
output="${2:-$build_dir/dist}"
deploy="${MACDEPLOYQT:-macdeployqt}"
app="$output/RPG Make TS.app"
player="$app/Contents/Helpers/RPGPlayer.app"
if [ -e "$app" ]; then
    echo "An app already exists in $output. Select a fresh output directory." >&2
    exit 1
fi
cmake --build "$build_dir" --target RPGMakeTS RPGMakeTSServer
mkdir -p "$output"
ditto "$build_dir/RPG Make TS.app" "$app"
engine="$app/Contents/Helpers/RPGMakeTSServer"
mkdir -p "$app/Contents/Helpers"
ditto "$build_dir/RPGMakeTSServer" "$engine"
"$deploy" "$app" -no-strip "-executable=$engine"
codesign --force --sign - "$engine"
ditto "$build_dir/RPGPlayer.app" "$player"
"$deploy" "$player" -no-strip
for target in linux-arm64 linux-x86_64 windows-x86_64; do
    template="$build_dir/platforms/$target"
    if [ -f "$template/runtime.json" ]; then
        ditto --norsrc "$template" "$app/Contents/Resources/platforms/$target"
    fi
done
for bundle in "$player" "$app"; do
    codesign --force --sign - "$bundle"
    codesign --verify --deep --strict "$bundle"
done
