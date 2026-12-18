#!/usr/bin/env bash
# Build a relocatable player template with Docker. Cross-builds require the
# Docker engine to support the target platform through binfmt or a native node.
set -euo pipefail

case "${1:-$(uname -m)}" in
    arm64|aarch64) arch=arm64; target=arm64; image=arm64v8/debian; cpu=aarch64 ;;
    x86_64|amd64) arch=x86_64; target=amd64; image=amd64/debian; cpu=x86_64 ;;
    *) echo "Usage: $0 [arm64|x86_64] [platforms directory]" >&2; exit 1 ;;
esac

root=$(cd "$(dirname "$0")/.." && pwd)
platforms=${2:-"$root/build-ts/platforms"}
output="$platforms/linux-$arch"
if [[ -e "$output" || -L "$output" ]]; then
    echo "Template already exists at $output. Choose a fresh platforms directory." >&2
    exit 1
fi

engine=(docker)
if [[ -n "${DOCKER_CONTEXT:-}" ]]; then
    engine+=(--context "$DOCKER_CONTEXT")
fi
mkdir -p "$platforms"
stage=$(mktemp -d "$platforms/.linux-$arch.XXXXXX")
container=
cleanup() {
    if [[ -n "$container" ]]; then
        "${engine[@]}" rm "$container" >/dev/null || true
    fi
    rm -rf "$stage"
}
trap cleanup EXIT

# The explicit image name also selects the correct rootfs on older builders
# that may resolve a multi-architecture tag to the host's default platform.
compiler=sdk
if [[ $("${engine[@]}" version --format '{{.Server.Arch}}') != "$target" ]]; then
    compiler=debian:trixie-slim
fi
"${engine[@]}" build --build-arg "DEBIAN=$image:trixie-slim" --build-arg "TARGET=$target" \
    --build-arg "COMPILER_BASE=$compiler" --build-arg "TRIPLET=$cpu-linux-gnu" \
    --file "$root/tools/linux-player.Dockerfile" --iidfile "$stage/image" "$root"
container=$("${engine[@]}" create --platform "linux/$target" "$(cat "$stage/image")")
"${engine[@]}" cp "$container:/runtime" "$stage/runtime"
grep -Fq "\"platform\":\"linux-$arch\"" "$stage/runtime/runtime.json"
test -x "$stage/runtime/RPGPlayer"
mv "$stage/runtime" "$output"
echo "Created $output"
