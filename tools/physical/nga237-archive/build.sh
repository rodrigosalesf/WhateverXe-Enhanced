#!/bin/bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: build.sh output-executable" >&2
    exit 2
fi

physical="$(cd "$(dirname "$0")/.." && pwd)"
exec xcrun clang++ -std=c++20 -O2 -Wall -Wextra -Werror \
    -framework OpenCL -framework CoreFoundation -framework IOKit \
    "$physical"/nga233-backend/{Archive,Backend}.cpp \
    "$physical/nga237-compiler/PipelineRecipe.cpp" \
    "$physical"/nga237-archive/{ExecutableArchive,main}.cpp \
    -o "$1"
