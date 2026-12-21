#!/bin/bash
# Reproducible local builds. Sources stay in native/; products stay in build/apps.
# No installation, font activation or desktop capture is performed.
set -euo pipefail
native=$(cd "$(dirname "$0")/.." && pwd)
repo=$(cd "$native/../../.." && pwd)
build=${WEX_APPS_BUILD:-$repo/work/build/apps}
mode=${1:-baseline}
arch=${WEX_APPS_ARCH:-$(uname -m)}
mc="${WEX_APPS_MODULE_CACHE:-$build/swift-module-cache}"
logs="$build/$mode/logs"
rm -f "$logs/motion-core.log" "$logs/motion-app.log" "$logs/metal.log" "$logs/player.log"
mkdir -p "$logs" "$mc"
export SWIFT_MODULECACHE_PATH="$mc" CLANG_MODULE_CACHE_PATH="$mc"
metal() {
  xcrun -sdk macosx metal -std=macos-metal2.3 -Wall -Wextra -Werror -I "$native/Motion" \
    -c "$native/Motion/$1.metal" -o "$build/$mode/$1.air" 2>&1 | tee -a "$logs/metal.log"
}
if [[ $mode == baseline || $mode == wex ]]; then
  metal spatial
  metal flow
  xcrun -sdk macosx metallib "$build/$mode/spatial.air" "$build/$mode/flow.air" \
    -o "$build/$mode/Motion.metallib" 2>&1 | tee -a "$logs/metal.log"
fi
if [[ $mode == baseline ]]; then
  xcrun swiftc -O -warnings-as-errors -swift-version 5 -target "$arch-apple-macos14.0" \
    -module-cache-path "$mc" -emit-library -static -emit-module -module-name WEXMotionCore \
    -emit-module-path "$build/$mode/WEXMotionCore.swiftmodule" \
    "$native/MotionCore/Sources/WEXMotionCore/"{SpatialScaler,BlockFlow,FramePacer,VideoLuma,MotionCore}.swift \
    -o "$build/$mode/libWEXMotionCore.a" 2>&1 | tee -a "$logs/motion-core.log"
  xcrun swiftc -O -warnings-as-errors -swift-version 5 -target "$arch-apple-macos14.0" \
    -module-cache-path "$mc" -parse-as-library -D WEX_CORE_MODULE -I "$build/$mode" \
    -L "$build/$mode" -lWEXMotionCore "$native/Motion/CapturePreview.swift" \
    -o "$build/$mode/WEXMotion" 2>&1 | tee -a "$logs/motion-app.log"
  xcrun swiftc -O -swift-version 5 -target "$arch-apple-macos13.0" -module-cache-path "$mc" \
    "$native/XePlayer/Sources/XePlayer/main.swift" -o "$build/$mode/XePlayer" \
    2>&1 | tee -a "$logs/player.log"
  for exe in WEXMotion XePlayer; do
    codesign --force --sign - "$build/$mode/$exe"
    codesign --verify --strict "$build/$mode/$exe"
    otool -L "$build/$mode/$exe" > "$logs/$exe.dylibs.txt"
  done
fi
if [[ $mode == wex ]]; then
  # Optional paths can refer to a real staged local build; no fake engine.
  engine=${WEX_GRAPHICS_BUILD_DIR:-$native/WEXGraphics/.build/$arch-apple-macosx/release}
  [[ -f "$engine/libWEXGraphics.dylib" && -d "$engine/Modules" ]] || {
    echo "Real WEXGraphics release needed in $engine" >&2; exit 3;
  }
  mkdir -p "$build/$mode/Modules"
  cp "$engine/libWEXGraphics.dylib" "$build/$mode/"
  cp "$engine/Modules/WEXGraphics.swiftmodule" "$build/$mode/Modules/"
  xcrun swiftc -O -swift-version 5 -target "$arch-apple-macos14.0" -parse-as-library \
    -D WEX_GRAPHICS -D WEX_CORE_MODULE -I "$build/$mode/Modules" -I "$build/$mode" \
    -module-cache-path "$mc" -emit-library -static -emit-module -module-name WEXMotionCore \
    -emit-module-path "$build/$mode/WEXMotionCore.swiftmodule" \
    "$native/MotionCore/Sources/WEXMotionCore/"{SpatialScaler,BlockFlow,FramePacer,VideoLuma,MotionCore}.swift \
    -o "$build/$mode/libWEXMotionCore.a" \
    2>&1 | tee -a "$logs/motion-core.log"
  xcrun swiftc -O -warnings-as-errors -swift-version 5 -target "$arch-apple-macos14.0" \
    -parse-as-library -D WEX_GRAPHICS -D WEX_CORE_MODULE -I "$build/$mode/Modules" -I "$build/$mode" \
    -L "$build/$mode" -lWEXMotionCore -lWEXGraphics -module-cache-path "$mc" \
    "$native/Motion/CapturePreview.swift" -o "$build/$mode/WEXMotion" \
    -Xlinker -force_load -Xlinker "$build/$mode/libWEXMotionCore.a" -Xlinker -rpath -Xlinker @loader_path 2>&1 | tee -a "$logs/motion-app.log"
  xcrun swiftc -O -swift-version 5 -target "$arch-apple-macos14.0" -module-cache-path "$mc" \
    -D WEX_MOTION -D WEX_GRAPHICS -I "$build/$mode/Modules" -I "$build/$mode" \
    -L "$build/$mode" -lWEXGraphics -Xlinker -force_load -Xlinker "$build/$mode/libWEXMotionCore.a" \
    -Xlinker -rpath -Xlinker @loader_path \
    "$native/XePlayer/Sources/XePlayer/main.swift" -o "$build/$mode/XePlayer" \
    2>&1 | tee -a "$logs/player.log"
  for test in ColorMotionTests PipelineIdentity; do
    source="$native/Qualification/PipelineIdentity.swift"
    if [[ $test == ColorMotionTests ]]; then
      source="$native/MotionCore/Sources/WEXMotionCore/ColorMotionTests.swift"
    fi
    xcrun swiftc -swift-version 5 -target "$arch-apple-macos14.0" -parse-as-library \
      -D WEX_GRAPHICS -D WEX_CORE_MODULE -I "$build/$mode/Modules" -I "$build/$mode" \
      -L "$build/$mode" -lWEXMotionCore -lWEXGraphics -module-cache-path "$mc" \
      -Xlinker -rpath -Xlinker @loader_path "$source" -o "$build/$mode/$test"
  done
  xcrun swiftc -parse-as-library -module-cache-path "$mc" \
    "$native/MotionCore/Sources/WEXMotionCore/"{FramePacer,FramePacerTests}.swift -o "$build/$mode/FramePacerTests"
  for exe in WEXMotion XePlayer ColorMotionTests PipelineIdentity FramePacerTests; do
    codesign --force --sign - "$build/$mode/$exe"
    codesign --verify --strict "$build/$mode/$exe"
    otool -L "$build/$mode/$exe" > "$logs/$exe.dylibs.txt"
  done
fi
printf '%s\n' "$mode: x86_64 host executable builds only; desktop capture never invoked" >> "$logs/status.txt"
