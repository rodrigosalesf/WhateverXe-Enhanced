#!/bin/bash
# Build in a new directory to avoid mixing Swift modules from different revisions.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(mktemp -d "$PWD/build-phase3.XXXXXXXX")
echo "$out"
swift build -c release --package-path native/EngineProbe
d="$PWD/native/EngineProbe/.build/release"
mkdir "$out/probe"
cp "$d/EngineProbe" "$d/libWEXGraphics.dylib" "$out/probe/"
swiftc -O native/EngineProbe/MetalContracts.swift -o "$out/probe/MetalContracts"
swiftc -parse-as-library -O -I "$d/Modules" -L "$d" -lWEXGraphics -Xlinker -rpath -Xlinker @loader_path \
  native/Qualification/Adjacent.swift -o "$out/probe/Adjacent"
for name in Tickets Pool; do
  swiftc native/WEXGraphics/Sources/WEXGraphics/*.swift "native/Qualification/$name.swift" -o "$out/probe/$name"
done
WEX_APPS_BUILD="$out/apps" WEX_GRAPHICS_BUILD_DIR="$d" bash native/scripts/build-apps.sh wex
"$out/probe/EngineProbe" --verify
"$out/probe/MetalContracts"
"$out/probe/Tickets"
"$out/probe/Pool"
"$out/probe/Adjacent" > "$out/adjacent.csv"
(cd "$out/apps/wex" && ./PipelineIdentity && ./FramePacerTests && ./ColorMotionTests Motion.metallib)
