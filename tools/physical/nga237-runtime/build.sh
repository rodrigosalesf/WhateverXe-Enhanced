#!/bin/bash
set -euo pipefail

if [[ $# != 1 || -e $1 ]]; then
    echo "Usage: $0 new-output-directory" >&2
    exit 2
fi

physical="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p -- "$1"
output="$(cd "$1" && pwd)"
"$physical/nga237-compiler/build.sh" "$output/compiler"
"$physical/nga237-archive/build.sh" "$output/wex_recipe_archive"
"$physical/nga237-render-runtime/build.sh" "$output/render"

mkdir "$output/recipes"
for index in 0 1; do
    "$output/compiler/wex_recipe_compare" --emit-metal "$index" > "$output/recipes/$index.metal"
    "$output/compiler/wex_recipe_compare" --emit-opencl "$index" > "$output/recipes/$index.cl"
    xcrun metal -std=macos-metal2.3 -Wall -Wextra -Werror \
        -c "$output/recipes/$index.metal" -o "$output/recipes/$index.air"
    xcrun metallib "$output/recipes/$index.air" -o "$output/recipes/$index.metallib"
done
