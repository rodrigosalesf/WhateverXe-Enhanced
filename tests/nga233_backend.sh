#!/bin/bash
set -euo pipefail
if [[ $# != 2 || -e $2 ]]; then
    echo "Usage: $0 Metal-registry-id new-output-dir" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/.." && pwd)
gpu=$1 out=$2
mkdir -p "$out"
backend="$root/tools/physical/nga233-backend"
for unit in Archive Backend; do
    xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Werror -c "$backend/$unit.cpp" -o "$out/$unit.o"
done
xcrun libtool -static -o "$out/libwex_intel.a" "$out/Archive.o" "$out/Backend.o"
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Werror \
    "$backend/main.cpp" "$out/libwex_intel.a" -framework OpenCL -framework CoreFoundation -framework IOKit \
    -o "$out/wex_intel_backend"
python3 "$root/tools/physical/nga233_guard.py" "$out/checkpoints.jsonl" "$out" \
    "$out/wex_intel_backend" "$gpu"
grep -Fxq 'PASS executable-binary verified_words=768' "$out/adapter-read.txt"
grep -Fxq 'PASS compiler-source verified_words=768' "$out/adapter-write.txt"
