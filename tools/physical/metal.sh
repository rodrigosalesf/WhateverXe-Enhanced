#!/bin/bash
# A unique directory per invocation. Never reuse an archive after a failed write.
set -euo pipefail
bin=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
out=$(mktemp -d "$1/metal.XXXXXXXX")
echo "Metal evidence $out"
[[ -x "$bin/metal" && -x "$bin/metal_features" ]] || exit 2
export WEX_ARCHIVE_ENV
WEX_ARCHIVE_ENV=$(shasum -a 256 "$bin/metal_features" | cut -d' ' -f1)
if [[ -x /usr/bin/kmutil ]]; then
    /usr/bin/kmutil showloaded 2>/dev/null | grep -Ei 'Intel.*(Graphics|Framebuffer)|WhateverXe|Lilu|AppleIntelTGLCompat' | sed -E 's/0x[0-9A-Fa-f]+/ADDR/g' > "$out/drivers.txt" || :
    WEX_ARCHIVE_ENV="$WEX_ARCHIVE_ENV:$(shasum -a 256 < "$out/drivers.txt" | cut -d' ' -f1)"
fi
# Limit each process, even during library compilation, device discovery or a driver hang.
child=
trap 'if [[ -n $child ]]; then kill -KILL "$child" 2>/dev/null || :; fi; exit 130' INT TERM HUP
bounded() {
    "$@" &
    child=$!
    local deadline=$((SECONDS + 45))
    rc=0
    while kill -0 "$child" 2>/dev/null; do
        if ((SECONDS >= deadline)); then
            kill -KILL "$child" 2>/dev/null || :
            rc=124
            break
        fi
        sleep 0.1
    done
    if ((rc == 124)); then
        echo "watchdog-timeout"
    else
        wait "$child" || rc=$?
    fi
    child=
}
bounded "$bin/metal_features" --list-devices > "$out/devices.txt" 2>&1
if ((rc != 0)); then exit "$rc"; fi
grep -Eq '^DEVICE registry-id=0x[0-9a-f]+$' "$out/devices.txt" || exit 2
printf 'registry,feature,trial,status,exit\n' > "$out/results.csv"
failed=0
probe() {
    local tool=$1 feature=$2 count=$3 trial=$4
    local log="$out/$gpu/$feature-$trial.log"
    bounded "$bin/$tool" "$feature" "$gpu" "$count" > "$log" 2>&1
    if ((rc == 0)) && grep -q "^PASS $feature " "$log"; then
        status=verified
    elif ((rc == 65)) && grep -Eq '^FAIL .*Failure.*(pixel-|rgb-)' "$log"; then
        # Completed command, numerical mismatch. Preserve the failure and
        # continue independent processes. A GPU error or hang still stops.
        status=diverged
        failed=1
    elif ((rc == 77)) || grep -q 'blocked-.*PV' "$log"; then
        status=blocked
    elif ((rc >= 124)) || grep -Eq 'timeout|pixel-|unexpected-cache-hit|^submitted' "$log"; then
        status=stopped
    else
        status=unverified
        failed=1
    fi
    echo "$gpu,$feature,$trial,$status,$rc" | tee -a "$out/results.csv"
    if [[ $status == stopped ]]; then
        if ((rc >= 124)); then exit "$rc"; fi
        exit 125
    fi
}
while read -r gpu; do
    export WEX_ARCHIVE_DIR="$out/$gpu/archive"
    mkdir -p "$WEX_ARCHIVE_DIR"
    for feature in directSample argument argumentSample simd threadgroup array event fence sharedEvent \
                   heapTexture render renderICB indirect dispatchBuffer archive archiveWrite; do
        probe metal_features "$feature" 3 1
    done
    if [[ $status == verified ]]; then
        probe metal_features archiveRead 3 1
        probe metal_features archiveRead 3 2
        probe metal_features archiveMiss 3 1
    else
        for mode in archiveRead archiveMiss; do
            echo "$gpu,$mode,1,blocked," >> "$out/results.csv"
        done
    fi
    for feature in minimalCompute minimalFlag computeFlag renderFlag; do probe metal_features "$feature" 3 1; done
    for feature in warmPipeline repeatedPipeline; do probe metal_features "$feature" 64 1; done
    for feature in shared managed private heap; do probe metal_features "$feature" 64 1; done
    for feature in fresh pool batch ring; do probe metal_features "$feature" 101 1; done
    probe metal directP010 64 1
    probe metal directNV12 64 1
    probe metal directRGBP010 3 1
    for fmt in NV12 P010; do
        for mode in tableNamed rotateNamed table tableIndexedFixed tableIndexedY tableIndexedUV tableHybrid table24 directIndexedFixed directIndexedY directIndexedUV directIndexed24 directIndexedSplit tableSplit directIndexedHeap directIndexed heap nestedNamed nested; do
            probe metal "$mode$fmt" 64 1
        done
        for mode in nested table tableNamed direct; do probe metal "$mode$fmt" 64 2; done
        for mode in direct directIndexed directIndexedY tableNamed table tableHybrid; do
            XE_ALIGN=1 probe metal "$mode$fmt" 3 aligned
            XE_TALL=1 probe metal "$mode$fmt" 3 tall
            XE_WIDE=1 probe metal "$mode$fmt" 3 wide
            XE_FLAT=1 probe metal "$mode$fmt" 3 flat
        done
        probe metal "direct24$fmt" 3 1
        probe metal "direct30$fmt" 3 1
    done
done < <(sed -n 's/^DEVICE registry-id=\(0x[0-9a-f]*\)$/\1/p' "$out/devices.txt")
exit "$failed"
