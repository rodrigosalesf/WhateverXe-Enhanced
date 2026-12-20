#!/bin/bash
# A 24-frame HEVC Main10 BT.709 clip, 3840x2160, with a four-surface working set.
set -euo pipefail
[[ $# == 3 ]] || { echo "Usage: $0 metal_probe registry-id hevc4k.mp4" >&2; exit 2; }
probe=$1
registry=$2
clip=$3

for policy in 32 64 96 128 adaptive; do
    if ! receipt=$(WEX_IOSURFACE_CACHE_MIB="$policy" WEX_VT_POLICY=hardware \
        "$probe" --video709-direct-reuse "$registry" 24 3 p010 check "$clip"); then
        printf '%s\n' "$receipt" >&2
        exit 1
    fi
    printf '%s\n' "$receipt"
    grep -Eq '^PASS VT hardware .* 3840x2160 frames=24 .* checked=true ' <<< "$receipt"
    if [[ $policy == adaptive || $policy == 96 || $policy == 128 ]]; then
        grep -Eq '^plane-cache hits=[1-9][0-9]* misses=[1-9][0-9]* retained=[1-4]$' <<< "$receipt"
    fi
    awk -v policy="$policy" '
        $1 == "plane-cache-budget" && $2 == "policy="policy {
            split($3, limit, "="); split($4, retained, "=")
            if (retained[2] <= limit[2] && limit[2] <= 128*1048576) ok=1
        }
        END {exit !ok}
    ' <<< "$receipt"
done
