#!/bin/bash
set -euo pipefail

if [[ $# != 4 || ! $3 =~ ^0x[[:xdigit:]]+$ || -e $4 ]]; then
    echo "Usage: $0 render-build prometheus-build 0x-metal-registry-id new-evidence-dir" >&2
    exit 64
fi
render="$(cd "$1" && pwd)"
metal="$(cd "$2" && pwd)"
registry="$3"
umask 077
mkdir -- "$4"
out="$(cd "$4" && pwd)"

# The render test first checks the selected device's ICL runtime and the loaded
# translation frontend. A refused admission never runs the other native tests.
"$render/wex_icl_render" "$registry" "$render/Render.metallib" 2>&1 | tee "$out/render.txt"
"$metal/bin/wex_native_icb" "$registry" "$metal/shaders/Compute.metallib" 2>&1 | tee "$out/compute.txt"
bash "$metal/archive/run-packaged.sh" "$registry" positive "$out/archive" 2>&1 | tee "$out/archive.txt"

# Record the serialized target separately from successful execution. An ICL
# archive used by a translation frontend may still have an ICL Mach-O slice.
xcrun metal-lipo "$out/archive/cache.metalar" -archs | tee "$out/archive-slices.txt"
