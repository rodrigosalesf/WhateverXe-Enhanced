#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e "$1" ]]; then
    echo 'usage: nga236_icb.sh new-output-directory' >&2
    exit 2
fi
repo="$(cd "$(dirname "$0")/.." && pwd)"
src="$repo/tools/physical/nga236-icb"
mkdir -p "$1"
out="$(cd "$1" && pwd)"
xcrun swiftc -swift-version 5 -warnings-as-errors -O "$src"/{NativeComputeICB,main}.swift \
    "$repo/tools/physical/nga236-pso/ComputePSO.swift" -o "$out/wex_native_icb"
xcrun metal -std=macos-metal2.3 -c "$repo/tools/physical/nga232-runtime/Compute.metal" -o "$out/Compute.air"
xcrun metallib "$out/Compute.air" -o "$out/Compute.metallib"
"$out/wex_native_icb" --self-test
