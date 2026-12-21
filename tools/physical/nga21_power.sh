#!/bin/bash
# Run interactively as the desktop user. Only powermetrics needs elevation.
set -euo pipefail
if [[ $# != 4 || ! -x $1 || ! -r $2 || ! -r $3 || -e $4 ]]; then
    echo "Usage: $0 /path/to/metal_probe avc-bt709.mp4 hevc-main10-4k.mp4 new-output-directory" >&2
    exit 2
fi
probe=$1
avc=$2
hevc=$3
output=$4
gpu=$("$probe" --select-device)
sudo -v
mkdir -m 700 "$output"
{
    date -u
    sw_vers
    pmset -g batt
    pmset -g therm
    system_profiler SPDisplaysDataType
    printf 'brightness-note=%s\n' "${NGA_BRIGHTNESS:-unrecorded}"
    printf 'metal-registry-id=%s\n' "$gpu"
} > "$output/conditions.txt"

worker=
trap 'if [[ -n $worker ]]; then kill "$worker" 2>/dev/null || true; fi' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

sample() {
    local label=$1
    shift
    if [[ $# != 0 ]]; then
        (
            deadline=$((SECONDS + 24))
            while (( SECONDS < deadline )); do
                "$@"
            done
        ) > "$output/$label.workload.txt" 2>&1 &
        worker=$!
    fi
    sudo -n /usr/bin/powermetrics --samplers cpu_power -i 1000 -n 20 > "$output/$label.power.txt"
    if [[ -n $worker ]]; then
        wait "$worker"
        worker=
    fi
    pmset -g therm > "$output/$label.thermal.txt"
    grep -i 'package power' "$output/$label.power.txt" > "$output/$label.package.txt" || true
    sleep 4
}

sample idle
sample avc-1080-corevideo "$probe" --video709 "$gpu" 24 3 nv12 timed "$avc"
sample hevc-4k-corevideo "$probe" --video709 "$gpu" 24 3 p010 timed "$hevc"
sample hevc-4k-fixed-96 env WEX_IOSURFACE_CACHE_MIB=96 "$probe" --video709-direct-reuse "$gpu" 24 3 p010 timed "$hevc"
sample hevc-4k-adaptive env WEX_IOSURFACE_CACHE_MIB=adaptive "$probe" --video709-direct-reuse "$gpu" 24 3 p010 timed "$hevc"
sample metal-compute-render "$probe" --registry-id "$gpu" --suite standard --iterations 100

python3 - "$output" <<'PY'
from pathlib import Path
from statistics import median
import re
import sys

paths = Path(sys.argv[1])
with (paths / "package-summary.tsv").open("w") as out:
    print("sample\tcount\tmedian_W\tMAD_W", file=out)
    for receipt in sorted(paths.glob("*.package.txt")):
        samples = []
        for digits, units in re.findall(r"Package Power:\s*([0-9.]+)\s*(mW|W)\b", receipt.read_text(), re.I):
            samples.append(float(digits) / (1000 if units.lower() == "mw" else 1))
        if samples:
            center = median(samples)
            deviation = median(abs(sample - center) for sample in samples)
            print(f"{receipt.stem.removesuffix('.package')}\t{len(samples)}\t{center:.3f}\t{deviation:.3f}", file=out)
        else:
            print(f"{receipt.stem.removesuffix('.package')}\t0\tunavailable\tunavailable", file=out)
PY
