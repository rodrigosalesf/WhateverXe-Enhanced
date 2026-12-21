#!/usr/bin/env bash
# Run from build/. Each invocation is a new process, including both warm starts.
set -euo pipefail
gpu=${1:?registry ID}
out=${2:?output directory}
mkdir -p "$out"
WEX_ARCHIVE_DIR=$(mktemp -d)
export WEX_ARCHIVE_DIR
trap 'rm -rf "$WEX_ARCHIVE_DIR"' EXIT
failed=0
echo 'mode,trial,status,exit' > "$out/advanced.csv"
probe() {
    local feature=$1 trial=$2 count=$3 required=$4 rc=0 status
    local log="$out/$feature-$trial.txt"
    /usr/bin/time -l ./features "$feature" "$gpu" "$count" > "$log" 2>&1 || rc=$?
    cat "$log"
    if [[ $rc == 0 ]] && grep -q "^PASS $feature " "$log"; then
        status=verified
    elif [[ $required == optional && $rc == 1 ]] && grep -q '^FAIL ' "$log" &&
         ! grep -Eq '^submitted|unexpected-cache-hit|pixel-|timeout|execution' "$log"; then
        status=unverified
    else
        status=failed
        failed=1
    fi
    echo "$feature,$trial,$status,$rc" >> "$out/advanced.csv"
}
probe archiveWrite 1 3 optional
if grep -q '^archiveWrite,1,verified,' "$out/advanced.csv"; then
    probe archiveRead 1 3 required
    probe archiveRead 2 3 required
    probe archiveMiss 1 3 required
else
    printf '%s\n' 'archiveRead,1,blocked,' 'archiveMiss,1,blocked,' >> "$out/advanced.csv"
fi
probe render 1 1 required
probe renderICB 1 1 optional
probe heapTexture 1 1 optional
probe directSample 1 3 required
probe argumentSample 1 3 optional
for trial in 1 2 3 4; do
    case "$trial" in
        1) modes=(fresh pool batch ring) ;;
        2) modes=(pool batch ring fresh) ;;
        3) modes=(batch ring fresh pool) ;;
        4) modes=(ring fresh pool batch) ;;
    esac
    for feature in "${modes[@]}"; do
        probe "$feature" "$trial" 320 required
    done
done
# Partial final batch after wraparound exercises draining all three pending slices.
probe ring 5 101 required
cat "$out/advanced.csv"
exit "$failed"
