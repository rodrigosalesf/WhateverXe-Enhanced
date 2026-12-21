#!/usr/bin/env bash
# Run from the repository root: bash tools/metal_device_matrix.sh [build-dir [results-dir]].
# Requires build/features; every visible GPU gets a separate advanced suite report.
set -euo pipefail

if [[ ${1:-} == --help ]]; then
    echo "Usage: bash tools/metal_device_matrix.sh [build-dir [results-dir]]"
    echo "Lists Metal devices with build-dir/features --list-devices, then runs each in isolation."
    echo "The default results directory is unique under build-dir/results."
    exit 0
fi

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build=${1:-"$repo/build"}
out=${2:-"results/metal-device-matrix-$(date -u +%Y%m%dT%H%M%SZ)"}
if [[ $build != /* ]]; then build="$repo/$build"; fi

cd "$build"
if ! inventory=$(./features --list-devices); then
    printf '%s\n' "$inventory" >&2
    echo "Metal device inventory failed" >&2
    exit 1
fi
if [[ -z $inventory ]]; then
    echo "Metal device inventory was empty" >&2
    exit 1
fi

device_ids=''
seen_ids=' '
while IFS= read -r line; do
    if [[ ! $line =~ ^DEVICE\ registry-id=(0x[[:xdigit:]]+)$ ]]; then
        echo "Invalid Metal device inventory line: $line" >&2
        exit 2
    fi
    id=${BASH_REMATCH[1]}
    case "$seen_ids" in
        *" $id "*) echo "Duplicate Metal registry ID: $id" >&2; exit 2 ;;
    esac
    seen_ids+="$id "
    device_ids+="$id"$'\n'
done <<< "$inventory"

if [[ -e "$out/device-matrix.csv" ]]; then
    echo "Refusing to overwrite existing matrix: $out/device-matrix.csv" >&2
    exit 2
fi
while IFS= read -r id; do
    [[ -n $id ]] || continue
    if [[ -e "$out/$id" ]]; then
        echo "Refusing to overwrite existing device results: $out/$id" >&2
        exit 2
    fi
done <<< "$device_ids"

mkdir -p "$out"
printf '%s\n' 'registry_id,suite_status,exit_code' > "$out/device-matrix.csv"

failed=0
while IFS= read -r id; do
    [[ -n $id ]] || continue
    device_out="$out/$id"
    mkdir -p "$device_out"
    rc=0
    "$repo/tools/advanced_metal.sh" "$id" "$device_out" > "$device_out/runner.log" 2>&1 || rc=$?
    cat "$device_out/runner.log"
    if [[ $rc == 0 ]]; then
        status=required-passed
    else
        status=failed
        failed=1
    fi
    printf '%s,%s,%s\n' "$id" "$status" "$rc" >> "$out/device-matrix.csv"
    echo "DEVICE_RESULT registry-id=$id status=$status exit=$rc"
done <<< "$device_ids"

exit "$failed"
