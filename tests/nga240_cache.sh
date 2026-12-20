#!/bin/bash
set -euo pipefail
if [[ $# != 3 || -e $3 ]]; then
    echo 'usage: nga240_cache.sh 0xregistry-id rounds new-output-dir' >&2
    exit 2
fi
root="$(cd "$(dirname "$0")/.." && pwd)"
module="$root/tools/physical/nga240-cache"
mkdir -p "$3"
out="$(cd "$3" && pwd)"
WEX_CACHE_DEVICE_REGISTRY="$1" swift test --package-path "$module" --scratch-path "$out/build" -c release -Xswiftc -warnings-as-errors     2>&1 | tee "$out/xctest.txt"
swift build --package-path "$module" --scratch-path "$out/build" -c release -Xswiftc -warnings-as-errors     --product wex_pipeline_cache
bin="$(swift build --package-path "$module" --scratch-path "$out/build" -c release --show-bin-path)"
cp "$bin/wex_pipeline_cache" "$out/"
cp "$bin/libWexComputeCache.a" "$bin/Modules/WexComputeCache.swiftmodule" "$out/"
xcrun metal -std=macos-metal2.3 -c "$module/CacheWorkload.metal" -o "$out/CacheWorkload.air"
xcrun metallib "$out/CacheWorkload.air" -o "$out/CacheWorkload.metallib"
"$out/wex_pipeline_cache" "$1" "$out/CacheWorkload.metallib" "$2" | tee "$out/physical.txt"
grep -Eq '^PASS verified_words=[0-9]+ retained_after_invalidation=verified$' "$out/physical.txt"
