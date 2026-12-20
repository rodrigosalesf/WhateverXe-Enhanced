#!/bin/bash
set -euo pipefail

if [[ $# != 1 || -e $1 ]]; then
    echo "usage: $0 new-output-directory" >&2
    exit 2
fi
source_dir="$(cd "$(dirname "$0")" && pwd)"
mkdir -- "$1"
output="$(cd "$1" && pwd)"
xcrun metal -std=macos-metal2.3 -Wall -Wextra -Werror -c "$source_dir/Render.metal" -o "$output/Render.air"
xcrun metallib "$output/Render.air" -o "$output/Render.metallib"
xcrun clang -fobjc-arc -O2 -Wall -Wextra -Werror -framework Foundation -framework Metal \
    "$source_dir/main.m" -o "$output/wex_icl_render"
