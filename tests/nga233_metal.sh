#!/bin/bash
# Compare one output binding as a flat buffer and through an argument buffer.
set -euo pipefail
if [[ $# != 2 || -e $2 ]]; then
    echo "Usage: $0 Metal-registry-id new-output-dir" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/.." && pwd)
src="$root/tools/physical/nga232-runtime"
mkdir -p "$2"
xcrun swiftc -O -warnings-as-errors "$src/ComputeRuntime.swift" "$src/main.swift" -o "$2/wex_compute"
xcrun metal -std=macos-metal2.3 -c "$src/Compute.metal" -o "$2/compute.air"
xcrun metallib "$2/compute.air" -o "$2/compute.metallib"
PYTHONPATH="$root" python3 - "$1" "$2" <<'PY'
import sys
from pathlib import Path
from tools.physical.nga233_guard import device_lock, execute, record

gpu, folder = int(sys.argv[1], 16), Path(sys.argv[2]).resolve()
with (folder / "journal.jsonl").open("x") as log, device_lock(gpu, Path("/tmp").resolve()) as lock:
    for mode in ("direct", "native-inherited"):
        for binding in ("flat", "argument"):
            receipt = folder / f"{mode}-{binding}.txt"
            status = execute(log, receipt, [str(folder / "wex_compute"), hex(gpu),
                             str(folder / "compute.metallib"), mode, "3", binding], 30, lock)
            lines = receipt.read_text().splitlines()
            if status == 0 and "PASS verified_words=192" in lines:
                print(mode, binding, "verified-execution")
            elif mode == "native-inherited" and status == 1 and "error_domain=CompilerError error_code=2" in lines:
                print(mode, binding, "blocked-at-pso")
            else:
                record(log, "stopped", reason=f"unqualified result for {mode}/{binding}")
                raise SystemExit(1)
    record(log, "completed")
PY
