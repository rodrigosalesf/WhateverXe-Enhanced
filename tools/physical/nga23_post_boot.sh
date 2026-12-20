#!/bin/bash
set -euo pipefail
if [[ $# != 4 || -e $4 ]]; then
    echo "Usage: $0 expected-WhateverXe-UUID nga23_compiler registry-id new-output-dir" >&2
    exit 2
fi
expected=$1 probe=$2 gpu=$3 out=$4
root=$(cd "$(dirname "$0")/../.." && pwd)
loaded=$(/usr/bin/kmutil showloaded --list-only |
    awk '/org\.b00t0x\.WhateverXe \(/ {for (i=1;i<=NF;i++) if (length($i)==36 && $i~/^[0-9A-Fa-f-]+$/) print $i}')
if [[ "$(printf '%s' "$loaded" | tr '[:lower:]' '[:upper:]')" != "$expected" || -z $loaded ]]; then
    printf 'UUID mismatch. Expected %s, loaded %s\n' "$expected" "$loaded" >&2
    exit 1
fi

bash "$root/tests/nga23_compiler_batch.sh" "$probe" "$gpu" "$out"
printf '%s\n' "$loaded" > "$out/WhateverXe.uuid"
failed=0
for mode in native-compute native-color native-depth native-compute-async native-color-async native-depth-async archive; do
    if "$probe" "$gpu" "$out/batch.metallib" "$mode" 3 > "$out/$mode.txt" 2>&1; then
        if [[ $mode == archive ]]; then
            printf '%s\tcreation-only\n' "$mode" >> "$out/native-status.tsv"
            failed=1
        else
            printf '%s\tverified-execution\n' "$mode" >> "$out/native-status.tsv"
        fi
    else
        printf '%s\trejected-or-failed\n' "$mode" >> "$out/native-status.tsv"
        failed=1
    fi
done
exit "$failed"
