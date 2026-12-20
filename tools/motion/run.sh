#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
if (( $# < 1 || $# > 2 )); then
    echo "Usage: $0 output-directory [benchmark-iterations]" >&2
    exit 2
fi
mkdir -p "$1"
out=$(mktemp -d "$1/wex-motion.XXXXXXXX")
echo "WEX Motion evidence: $out"
sw_vers > "$out/system.txt"
system_profiler SPDisplaysDataType > "$out/displays.txt"
(kmutil showloaded 2>/dev/null | grep -Ei 'WhateverXe|AppleIntelTGL|Lilu' || :) > "$out/loaded.txt"
xcrun -sdk macosx metal -std=macos-metal2.3 -Wall -Wextra -Werror \
    -c "$here/spatial.metal" -o "$out/spatial.air"
xcrun -sdk macosx metal -std=macos-metal2.3 -Wall -Wextra -Werror \
    -c "$here/flow.metal" -o "$out/flow.air"
xcrun -sdk macosx metallib "$out/spatial.air" "$out/flow.air" -o "$out/spatial.metallib"
xcrun swiftc -O -warnings-as-errors -swift-version 5 \
    "$here/SpatialScaler.swift" "$here/BlockFlow.swift" "$here/VideoLuma.swift" "$here/main.swift" -o "$out/spatial"
"$out/spatial" "$out/spatial.metallib" 2>&1 | tee "$out/spatial-test.log"
if (( $# == 2 )); then
    "$out/spatial" "$out/spatial.metallib" "$2" > "$out/spatial.csv"
    "$out/spatial" "$out/spatial.metallib" --flow-benchmark "$2" > "$out/flow.csv"
fi
