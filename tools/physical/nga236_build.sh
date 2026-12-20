#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then
    echo 'Usage: nga236_build.sh new-output-dir' >&2
    exit 2
fi
source="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$1"
out="$(cd "$1" && pwd)"
mkdir "$out/bin" "$out/lib" "$out/shaders" "$out/archive"
pso="$source/nga236-pso/ComputePSO.swift"
icb="$source/nga236-icb/NativeComputeICB.swift"
swift_flags=(-swift-version 5 -O -warnings-as-errors)
xcrun swiftc "${swift_flags[@]}" "$pso" "$source/nga236-pso/main.swift" -o "$out/bin/wex_pso"
xcrun swiftc "${swift_flags[@]}" "$pso" "$icb" "$source/nga236-icb/main.swift" -o "$out/bin/wex_native_icb"
xcrun swiftc "${swift_flags[@]}" "$source/nga236-archive/main.swift" -o "$out/bin/wex_archive_qualify"
xcrun swiftc "${swift_flags[@]}" -emit-library -static -emit-module -enable-library-evolution \
    -module-name WexMetalContracts -emit-module-path "$out/lib/WexMetalContracts.swiftmodule" \
    -emit-module-interface-path "$out/lib/WexMetalContracts.swiftinterface" \
    "$pso" "$icb" -o "$out/lib/libWexMetalContracts.a"
for file in "$source/nga232-runtime/Compute.metal" "$source/nga236-archive/Archive.metal"; do
    name="$(basename "$file" .metal)"
    xcrun metal -std=macos-metal2.3 -c "$file" -o "$out/shaders/$name.air"
    xcrun metallib "$out/shaders/$name.air" -o "$out/shaders/$name.metallib"
done
cp "$source/nga236-archive/"{campaign.py,run-packaged.sh} "$out/archive/"
"$out/bin/wex_pso" --self-test
"$out/bin/wex_native_icb" --self-test
