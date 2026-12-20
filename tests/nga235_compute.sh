#!/bin/bash
set -euo pipefail
if [[ $# != 3 || -e $3 ]]; then
    echo 'Usage: nga235_compute.sh registry-id release-dir new-output-dir' >&2
    exit 2
fi
gpu=$1 release=$2 out=$3
mkdir -p "$out"
probe="$release/bin/wex_compute_batch"
library="$release/shaders/Compute.metallib"
for binding in flat argument; do
    for round in 1 2; do
        "$probe" "$gpu" "$library" translated 16 30 "$binding" > "$out/$binding-$round.txt"
        grep -Fxq 'PASS measured_words=92160 reset=verified snapshot=verified retained_binding=verified second_queue=verified' "$out/$binding-$round.txt"
    done
done
rc=0
"$probe" "$gpu" "$library" native 16 2 flat > "$out/native.txt" || rc=$?
if [[ $rc == 0 ]]; then
    grep -Fxq 'PASS measured_words=6144 reset=verified snapshot=verified retained_binding=verified second_queue=verified' "$out/native.txt"
else
    [[ $rc == 1 ]]
    grep -Fxq 'FAIL nativeAllocationUnavailable' "$out/native.txt"
fi
