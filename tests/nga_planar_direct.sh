#!/bin/bash
# Supply the physically identified Metal registry ID and a compiled metal_probe.
set -euo pipefail
if [[ $# != 2 && $# != 4 ]]; then
    echo "Usage: $0 /path/to/metal_probe registry-id [h264.mp4 hevc-main10.mp4]" >&2
    exit 2
fi
probe=$1
registry=$2
for suite in planar planar-direct planar-direct-reuse; do
    if ! receipt=$("$probe" --registry-id "$registry" --suite "$suite" --iterations 4); then
        printf '%s\n' "$receipt" >&2
        exit 1
    fi
    printf '%s\n' "$receipt"
    grep -Fq "NV12 and P010 pixels verified" <<< "$receipt"
    grep -Eq "stage=$suite-709 metric=host-submit samples=8" <<< "$receipt"
    if [[ $suite == planar-direct-reuse ]]; then
        grep -Fxq 'plane-cache hits=6 misses=2 retained=2' <<< "$receipt"
    fi
done
if [[ $# == 4 ]]; then
    for format in nv12 p010; do
        clip=$3
        [[ $format != p010 ]] || clip=$4
        for mode in --video709 --video709-direct --video709-direct-reuse; do
            if ! receipt=$(WEX_VT_POLICY=hardware "$probe" "$mode" "$registry" 24 3 "$format" check "$clip"); then
                printf '%s\n' "$receipt" >&2
                exit 1
            fi
            printf '%s\n' "$receipt"
            grep -Eq '^PASS VT hardware .* frames=24 .* checked=true ' <<< "$receipt"
            grep -Eq '^RGB .* channels=5832 ' <<< "$receipt"
            if [[ $mode == --video709-direct ]]; then
                grep -Fxq 'plane-import=iosurface-direct' <<< "$receipt"
            elif [[ $mode == --video709-direct-reuse ]]; then
                grep -Fxq 'plane-import=iosurface-direct-reuse' <<< "$receipt"
                grep -Eq '^plane-cache hits=[1-9][0-9]* misses=[1-9][0-9]* retained=[1-4]$' <<< "$receipt"
            fi
        done
    done
fi
