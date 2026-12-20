#!/bin/bash
set -euo pipefail
if (( $# != 1 )); then
    echo "Usage: $0 output-directory" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
out=$(cd "$1" && pwd)
xcrun -sdk macosx metal -std=macos-metal2.3 -Wall -Wextra -Werror \
    -c "$here/flow.metal" -o "$out/flow.air"
xcrun -sdk macosx metallib "$out/flow.air" -o "$out/Motion.metallib"
target=x86_64-apple-macos13.0
planar=()
if [[ -n "${WEX_PLANAR_LIB_DIR:-}" ]]; then
    lib="$(cd "$WEX_PLANAR_LIB_DIR" && pwd)"
    test -f "$lib/libWexPlanarSurfaces.a"
    target=x86_64-apple-macos26.0
    planar=(-DWEX_PLANAR -I "$lib" -L "$lib" -lWexPlanarSurfaces)
fi
xcrun swiftc -O -swift-version 5 -target "$target" -DWEX_MOTION ${planar[@]+"${planar[@]}"} \
    "$here/../player/main.swift" "$here/SpatialScaler.swift" "$here/BlockFlow.swift" \
    "$here/FramePacer.swift" "$here/MotionCore.swift" -o "$out/XePlayer"
