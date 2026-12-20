#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then echo 'usage: nga240_build.sh new-output-dir' >&2; exit 2; fi
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$1"
out="$(cd "$1" && pwd)"
bash "$here/nga240-metal/build.sh" "$out/metal"
bash "$here/nga240-surfaces/build.sh" "$out/surfaces"
mkdir -p "$out/cache"/{bin,lib,shaders} "$out/genesis/bin"
swift build --package-path "$here/nga240-cache" --scratch-path "$out/cache-build" -c release \
    -Xswiftc -warnings-as-errors
cache="$(swift build --package-path "$here/nga240-cache" --scratch-path "$out/cache-build" -c release --show-bin-path)"
cp "$cache/wex_pipeline_cache" "$out/cache/bin/"
cp "$cache/libWexComputeCache.a" "$cache/Modules/WexComputeCache.swiftmodule" "$out/cache/lib/"
xcrun metal -std=macos-metal2.3 -c "$here/nga240-cache/CacheWorkload.metal" -o "$out/cache/shaders/CacheWorkload.air"
xcrun metallib "$out/cache/shaders/CacheWorkload.air" -o "$out/cache/shaders/CacheWorkload.metallib"
swift build --package-path "$here/nga240-genesis" --scratch-path "$out/genesis-build" -c release \
    -Xswiftc -warnings-as-errors
genesis="$(swift build --package-path "$here/nga240-genesis" --scratch-path "$out/genesis-build" -c release --show-bin-path)"
cp "$genesis/wex-state216" "$out/genesis/bin/"
