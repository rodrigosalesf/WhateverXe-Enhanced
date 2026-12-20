#!/bin/bash
set -euo pipefail

if [[ $# != 1 || -e $1 ]]; then
    echo "usage: build.sh new-output-directory" >&2
    exit 2
fi
source_dir="$(cd "$(dirname "$0")" && pwd)"
mkdir -p -- "$1"
output="$(cd "$1" && pwd)"
backend="$source_dir/../nga233-backend"
common=(-std=c++17 -O2 -Wall -Wextra -Werror)
xcrun clang++ "${common[@]}" -c "$backend/Backend.cpp" -o "$output/Backend.o"
xcrun clang++ "${common[@]}" -c "$backend/Archive.cpp" -o "$output/Archive.o"
xcrun clang++ "${common[@]}" -c "$source_dir/PipelineRecipe.cpp" -o "$output/PipelineRecipe.o"
xcrun clang++ "${common[@]}" -fobjc-arc -I"$backend" "$source_dir/main.mm" \
    "$output/Backend.o" "$output/Archive.o" "$output/PipelineRecipe.o" \
    -framework Foundation -framework Metal -framework OpenCL -framework IOKit \
    -o "$output/wex_recipe_compare"
