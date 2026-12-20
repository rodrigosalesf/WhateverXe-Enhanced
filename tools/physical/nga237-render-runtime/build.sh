#!/bin/bash
set -euo pipefail

if [[ $# != 1 || -e $1 ]]; then
    echo 'usage: build.sh new-output-dir' >&2
    exit 2
fi
source_dir="$(cd "$(dirname "$0")" && pwd)"
ascension="$source_dir/../nga240-metal"
mkdir -p "$1"/{bin,lib,shaders}
output="$(cd "$1" && pwd)"
flags=(-swift-version 5 -O -warnings-as-errors)
sources=("$ascension/RenderPSO.swift" "$source_dir/RenderCommandList.swift")

xcrun swiftc "${flags[@]}" -emit-library -static -emit-module -enable-library-evolution \
    -module-name WexRenderRuntime -emit-module-path "$output/lib/WexRenderRuntime.swiftmodule" \
    -emit-module-interface-path "$output/lib/WexRenderRuntime.swiftinterface" \
    "${sources[@]}" -o "$output/lib/libWexRenderRuntime.a"
xcrun swiftc "${flags[@]}" -I "$output/lib" -L "$output/lib" -lWexRenderRuntime \
    "$source_dir/main.swift" -o "$output/bin/wex_render_list"
xcrun metal -std=macos-metal2.3 -c "$ascension/Ascension.metal" -o "$output/shaders/Ascension.air"
xcrun metallib "$output/shaders/Ascension.air" -o "$output/shaders/Ascension.metallib"
