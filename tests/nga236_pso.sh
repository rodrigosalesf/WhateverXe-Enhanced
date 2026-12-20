#!/bin/bash
set -euo pipefail
if [[ $# != 4 || -e $4 ]]; then
    echo 'Usage: nga236_pso.sh registry-id wex_pso Compute.metallib new-output-dir' >&2
    exit 2
fi
gpu=$1 probe=$2 library=$3 out=$4
mkdir -p "$out"
"$probe" --self-test > "$out/host.txt"
for binding in flat argument; do
    for process in 1 2; do
        "$probe" "$gpu" "$library" "$binding" > "$out/$binding-$process.txt"
        grep -Fxq 'PASS typed-pso output_words=64 sentinel_words=16 stride=4' "$out/$binding-$process.txt"
    done
done
for mode in wrong-member wrong-kind missing-function; do
    rc=0
    "$probe" "$gpu" "$library" "$mode" > "$out/$mode.txt" || rc=$?
    [[ $rc == 1 ]]
    case $mode in
        missing-function) grep -Fq 'FAIL functionMissing ' "$out/$mode.txt" ;;
        *) grep -Fq 'FAIL bindingMismatch ' "$out/$mode.txt" ;;
    esac
done
for mode in native-flat native-argument; do
    rc=0
    "$probe" "$gpu" "$library" "$mode" > "$out/$mode.txt" || rc=$?
    case $rc in
        0) grep -Fxq 'PASS native-pso-only compatible=true' "$out/$mode.txt" ;;
        1) grep -Fq 'domain=CompilerError code=2' "$out/$mode.txt" ;;
        *) exit 1 ;;
    esac
done
