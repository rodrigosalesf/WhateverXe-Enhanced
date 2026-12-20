#!/bin/bash
# Observe the loaded graphics stack and run bounded offscreen work. No installation.
set -euo pipefail
if (( $# != 1 )); then
    echo "Usage: $0 output-directory" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$1"
out=$(mktemp -d "$1/acer-metal.XXXXXXXX")
echo "Acer Metal evidence: $out"
sw_vers > "$out/system.txt"
system_profiler SPDisplaysDataType > "$out/displays.txt"
grep -Eiq 'Device ID: 0x46a3' "$out/displays.txt" || {
    echo 'Intel PCI device 0x46a3 not found' >&2
    exit 2
}
kmutil showloaded 2>/dev/null | grep -Ei 'WhateverXe|AppleIntelTGL|Lilu' > "$out/loaded.txt"
if revision=$(git -C "$root" rev-parse HEAD 2>/dev/null); then
    printf '%s\n' "$revision" > "$out/probe-source.txt"
else
    shasum -a 256 "$root/tools/metal_probe.swift" > "$out/probe-source.txt"
fi
xcrun swiftc -O -swift-version 5 -target x86_64-apple-macos11.0 \
    "$root/tools/metal_probe.swift" -o "$out/metal_probe"
python3 - "$out" <<'PY'
from pathlib import Path
import subprocess
import sys

out = Path(sys.argv[1]).resolve()
probe = out / "metal_probe"

def run(name, *args):
    with (out / (name + ".log")).open("w") as log:
        subprocess.run([probe, *args], stdout=log, stderr=subprocess.STDOUT,
                       timeout=90, check=True)

run("self-test", "--self-test")
run("device", "--select-device")
device = (out / "device.log").read_text().strip()
for suite, iterations in (("standard", 10), ("readback", 1), ("planar", 10)):
    run(suite, "--registry-id", device, "--suite", suite, "--iterations", str(iterations))
PY
