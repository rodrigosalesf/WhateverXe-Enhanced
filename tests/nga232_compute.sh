#!/bin/bash
# Exercise the original one-binding shader through each runtime route.
set -euo pipefail
if [[ $# != 2 || -e $2 ]]; then
    echo "Usage: $0 registry-id new-output-dir" >&2
    exit 2
fi
gpu=$1 out=$2
root=$(cd "$(dirname "$0")/.." && pwd)
source="$root/tools/physical/nga232-runtime"
mkdir -p "$out"
xcrun swiftc -O -warnings-as-errors "$source/ComputeRuntime.swift" "$source/main.swift" -o "$out/wex_compute"
xcrun metal -std=macos-metal2.3 -c "$source/Compute.metal" -o "$out/Compute.air"
xcrun metallib "$out/Compute.air" -o "$out/Compute.metallib"
for route in direct indirect prefer-icb; do
    "$out/wex_compute" "$gpu" "$out/Compute.metallib" "$route" 12 > "$out/$route.txt" 2>&1
    grep -Eq 'PASS verified_words=768' "$out/$route.txt"
done
grep -Fxq 'route=direct' "$out/direct.txt"
grep -Fxq 'route=indirect' "$out/indirect.txt"
if grep -Fxq 'route=indirect' "$out/prefer-icb.txt"; then
    grep -Exq 'fallback=(Xe compiler unsupported compute state|device could not allocate an indirect command buffer)' "$out/prefer-icb.txt"
else
    grep -Fxq 'route=native-inherited' "$out/prefer-icb.txt"
    ! grep -q '^fallback=' "$out/prefer-icb.txt"
fi
"$out/wex_compute" "$gpu" "$out/Compute.metallib" prefer-icb 12 argument > "$out/prefer-icb-argument.txt" 2>&1
grep -Fxq 'PASS verified_words=768' "$out/prefer-icb-argument.txt"
if grep -Fxq 'fallback=device could not allocate an indirect command buffer' "$out/prefer-icb.txt"; then
    grep -Fxq 'fallback=device could not allocate an indirect command buffer' "$out/prefer-icb-argument.txt"
fi
for route in native-inherited native-explicit native-width; do
    if "$out/wex_compute" "$gpu" "$out/Compute.metallib" "$route" 12 > "$out/$route.txt" 2>&1; then
        grep -Eq 'PASS verified_words=768' "$out/$route.txt"
        printf '%s\texecuted\n' "$route"
    else
        status=$?
        [[ $status == 1 ]]
        grep -Fxq 'error_domain=CompilerError error_code=2' "$out/$route.txt"
        grep -Fq 'Xe compiler unsupported compute state' "$out/$route.txt"
        ! grep -Eq '^(PASS |route=)' "$out/$route.txt"
        printf '%s\tblocked-at-pso\n' "$route"
    fi
done
status=0
"$out/wex_compute" "$gpu" "$out/Compute.metallib" direct 0 > "$out/invalid.txt" 2>&1 || status=$?
[[ $status == 2 ]]
