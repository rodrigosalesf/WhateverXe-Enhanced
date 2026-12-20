#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then
    echo 'Usage: build.sh new-output-directory' >&2
    exit 2
fi
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$1"/{bin,lib}
xcrun swiftc -swift-version 5 -O -warnings-as-errors -emit-library -static -emit-module -enable-library-evolution \
    -module-name WexPlanarSurfaces -emit-module-path "$1/lib/WexPlanarSurfaces.swiftmodule" \
    -emit-module-interface-path "$1/lib/WexPlanarSurfaces.swiftinterface" \
    "$here/PlanarSurfaces.swift" -o "$1/lib/libWexPlanarSurfaces.a"
xcrun swiftc -swift-version 5 -O -warnings-as-errors -I "$1/lib" -L "$1/lib" -lWexPlanarSurfaces \
    "$here/main.swift" -o "$1/bin/wex_planar_surfaces"
