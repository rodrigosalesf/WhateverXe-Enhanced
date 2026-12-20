#!/bin/bash
set -euo pipefail
if (( $# != 1 )); then
    echo "Usage: $0 output-directory" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
app="$1/WEX Motion.app/Contents"
mkdir -p "$app/MacOS" "$app/Resources" "$1/Core"
out="$(cd "$1" && pwd)"
for shader in spatial flow; do
    xcrun -sdk macosx metal -std=macos-metal2.3 -Wall -Wextra -Werror \
        -c "$here/$shader.metal" -o "$out/Core/$shader.air"
done
xcrun -sdk macosx metallib "$out/Core/spatial.air" "$out/Core/flow.air" -o "$app/Resources/Motion.metallib"
xcrun swiftc -O -warnings-as-errors -swift-version 5 -target x86_64-apple-macos14.0 \
    -emit-library -static -emit-module -module-name WEXMotionCore \
    -emit-module-path "$out/Core/WEXMotionCore.swiftmodule" \
    "$here/SpatialScaler.swift" "$here/BlockFlow.swift" "$here/FramePacer.swift" \
    "$here/MotionCore.swift" -o "$out/Core/libWEXMotionCore.a"
xcrun swiftc -O -warnings-as-errors -swift-version 5 -target x86_64-apple-macos14.0 \
    -parse-as-library -D WEX_CORE_MODULE -I "$out/Core" -L "$out/Core" -lWEXMotionCore \
    "$here/CapturePreview.swift" -o "$app/MacOS/WEXMotion"
cp "$here/WEXMotion-Info.plist" "$app/Info.plist"
codesign --force --sign - "$app/.." 2>/dev/null
codesign --verify "$app/.."
