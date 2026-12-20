#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then echo 'usage: build.sh new-output-dir' >&2; exit 2; fi
src="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$1"/{bin,lib,shaders}
out="$(cd "$1" && pwd)"
sources=("$src/RenderPSO.swift" "$src/FencedHeapBuffers.swift" "$src/TexturePyramid.swift")
flags=(-swift-version 5 -O -warnings-as-errors)
xcrun swiftc "${flags[@]}" -emit-library -static -emit-module -enable-library-evolution \
  -module-name WexAscensionMetal -emit-module-path "$out/lib/WexAscensionMetal.swiftmodule" \
  -emit-module-interface-path "$out/lib/WexAscensionMetal.swiftinterface" "${sources[@]}" -o "$out/lib/libWexAscensionMetal.a"
xcrun swiftc "${flags[@]}" "${sources[@]}" "$src/main.swift" -o "$out/bin/wex_ascension"
xcrun metal -std=macos-metal2.3 -c "$src/Ascension.metal" -o "$out/shaders/Ascension.air"
xcrun metallib "$out/shaders/Ascension.air" -o "$out/shaders/Ascension.metallib"
