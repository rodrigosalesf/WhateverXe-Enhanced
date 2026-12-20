#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then
    echo "Usage: $0 new-output-directory" >&2
    exit 2
fi
src="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$1"/{bin,lib}
out="$(cd "$1" && pwd)"
arch="$(uname -m)"
flags=(-swift-version 5 -parse-as-library -O -warnings-as-errors -target "$arch-apple-macos26.0")
xcrun swiftc "${flags[@]}" -emit-library -static -emit-module -enable-library-evolution \
    -emit-module-interface-path "$out/lib/WexVideoEffects.swiftinterface" \
    -emit-module-path "$out/lib/WexVideoEffects.swiftmodule" -module-name WexVideoEffects \
    "$src/VideoEffects.swift" "$src/Main10SDR.swift" -o "$out/lib/libWexVideoEffects.a"
xcrun swiftc "${flags[@]}" -I "$out/lib" -L "$out/lib" -lWexVideoEffects \
    "$src/export.swift" -o "$out/bin/wex_video_effect"
app="$out/WexVideoPreview.app/Contents"
mkdir -p "$app/MacOS"
cp "$src/Info.plist" "$app/"
xcrun swiftc "${flags[@]}" -I "$out/lib" -L "$out/lib" -lWexVideoEffects \
    "$src/preview.swift" -o "$app/MacOS/WexVideoPreview"
codesign -s - --force "$out/WexVideoPreview.app"
