#!/bin/bash
set -euo pipefail
if [[ $# != 1 || -e $1 ]]; then
    echo "usage: $0 new-output-directory" >&2
    exit 2
fi
physical="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p -- "$1"
output="$(cd "$1" && pwd)"
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Werror -fobjc-arc \
    -I"$physical/nga233-backend" "$physical"/nga233-backend/{Backend,Archive}.cpp \
    "$physical"/nga238-pipeline/{Pipeline.cpp,main.mm} \
    -framework Foundation -framework Metal -framework OpenCL -framework IOKit -o "$output/wex_pipeline"
"$output/wex_pipeline" --emit-metal > "$output/Pipeline.metal"
"$output/wex_pipeline" --emit-opencl > "$output/Pipeline.cl"
xcrun metal -std=macos-metal2.3 -Wall -Wextra -Werror -c "$output/Pipeline.metal" -o "$output/Pipeline.air"
xcrun metallib "$output/Pipeline.air" -o "$output/Pipeline.metallib"
