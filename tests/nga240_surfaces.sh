#!/bin/bash
set -euo pipefail
if [[ $# != 3 || ! $1 =~ ^0x[[:xdigit:]]+$ || -e $3 ]]; then
    echo 'Usage: nga240_surfaces.sh 0xregistryID wex_planar_surfaces new-output-dir' >&2
    exit 2
fi
mkdir -p "$3"
for process in 1 2; do
    "$2" "$1" > "$3/surfaces-$process.txt"
    for format in NV12 P010; do
        grep -Fxq "PASS planar-copy format=$format geometry=66x38 samples=7524 queues=2 controls=5 retained_samples=3762" "$3/surfaces-$process.txt"
        grep -Fxq "PASS planar-copy format=$format geometry=65x37 samples=7318 queues=2 controls=5 retained_samples=3659" "$3/surfaces-$process.txt"
    done
done
