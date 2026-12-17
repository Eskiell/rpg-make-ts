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
cmake --build "$build_dir" --target RPGMakeTS
mkdir -p "$output"
ditto "$build_dir/RPG Make TS.app" "$app"
"$deploy" "$app" -no-strip
ditto "$build_dir/RPGPlayer.app" "$player"
"$deploy" "$player" -no-strip
for bundle in "$player" "$app"; do
    codesign --force --sign - "$bundle"
    codesign --verify --deep --strict "$bundle"
done
