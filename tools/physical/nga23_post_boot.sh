#!/bin/bash
set -euo pipefail
if [[ $# != 5 || ! -x $2 || ! -x $3 || -e $5 ]]; then
    echo "Usage: $0 expected-WhateverXe-UUID nga23_compiler metal_features registry-id new-output-dir" >&2
    exit 2
fi
expected=$1 probe=$2 archive_probe=$3 gpu=$4 out=$5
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
        else
            printf '%s\tverified-execution\n' "$mode" >> "$out/native-status.tsv"
        fi
    else
        printf '%s\trejected-or-failed\n' "$mode" >> "$out/native-status.tsv"
        failed=1
    fi
done
mkdir "$out/binary-archives"
for mode in archiveWrite archiveRead archiveMiss; do
    if WEX_ARCHIVE_DIR="$out/binary-archives" WEX_ARCHIVE_ENV="nga23-$loaded" \
        "$archive_probe" "$mode" "$gpu" 3 > "$out/$mode.txt" 2>&1 &&
        grep -Fq "PASS $mode repetitions=3 " "$out/$mode.txt"; then
        printf '%s\tverified-execution\n' "$mode" >> "$out/native-status.tsv"
    else
        printf '%s\trejected-or-failed\n' "$mode" >> "$out/native-status.tsv"
        failed=1
    fi
done
exit "$failed"
