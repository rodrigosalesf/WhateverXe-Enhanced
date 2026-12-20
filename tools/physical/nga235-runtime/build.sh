#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then
    echo 'Usage: build.sh new-output-dir' >&2
    exit 2
fi
here="$(cd "$(dirname "$0")" && pwd)"
runtime="$here/../nga232-runtime"
mkdir -p "$1"
out="$(cd "$1" && pwd)"
mkdir "$out/bin" "$out/lib" "$out/shaders"
xcrun swiftc -swift-version 5 -O -warnings-as-errors -emit-library -static -emit-module -enable-library-evolution \
    -module-name WexComputeCommands -emit-module-path "$out/lib/WexComputeCommands.swiftmodule" \
    -emit-module-interface-path "$out/lib/WexComputeCommands.swiftinterface" \
    "$runtime/ComputeCommandList.swift" -o "$out/lib/libWexComputeCommands.a"
xcrun swiftc -swift-version 5 -O -warnings-as-errors "$here/main.swift" -I "$out/lib" \
    -L "$out/lib" -lWexComputeCommands -o "$out/bin/wex_compute_batch"
xcrun metal -std=macos-metal2.3 -c "$runtime/Compute.metal" -o "$out/shaders/Compute.air"
xcrun metallib "$out/shaders/Compute.air" -o "$out/shaders/Compute.metallib"
