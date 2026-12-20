#!/bin/bash
# Compile once, then qualify compute, color and depth in separate processes.
set -euo pipefail
if [[ $# != 3 || -e $3 ]]; then
    echo "Usage: $0 /path/to/nga23_compiler registry-id new-output-dir" >&2
    exit 2
fi
probe=$1 gpu=$2 out=$3
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$out"
/usr/bin/xcrun metal -std=macos-metal2.3 -c "$root/tools/physical/nga23_batch.metal" -o "$out/batch.air"
/usr/bin/xcrun metallib "$out/batch.air" -o "$out/batch.metallib"
(cd "$out" && shasum -a 256 batch.metallib > library.sha256)
for round in 1 2; do
    (cd "$out" && shasum -a 256 -c library.sha256)
    for mode in compute color depth; do
        "$probe" "$gpu" "$out/batch.metallib" "$mode" 12 > "$out/$mode-$round.txt" 2>&1
        grep -Fxq "PASS $mode direct-vs-gpu-indirect repetitions=12" "$out/$mode-$round.txt"
    done
done
if "$probe" "$gpu" "$out/batch.metallib" compute 0 > "$out/invalid-count.txt" 2>&1; then
    exit 1
else
    [[ $? == 2 ]] || exit 1
fi
printf 'corrupt test metallib\n' > "$out/corrupt.metallib"
if "$probe" "$gpu" "$out/corrupt.metallib" compute 1 > "$out/invalid-library.txt" 2>&1; then
    exit 1
else
    [[ $? == 1 ]] || exit 1
fi
grep -Fq '"domain":"MTLLibraryErrorDomain"' "$out/invalid-library.txt"
