#!/usr/bin/env python3
"""Run the production H.264 installer and admission block with faulted writes.

The exact instruction windows are independent fixed-donor fixtures. Kernel
write protection and concurrent patchers are modeled; the existing native
SurfacePitch replay separately qualifies the actual accelerator and VA donor.
"""

import argparse
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import checked_exec

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler")
parser.add_argument(
    "--sanitizer", default="address,undefined", choices=("address,undefined", "undefined")
)
parser.add_argument("--baseline-root", type=Path)
args = parser.parse_args()
compiler = args.compiler or checked_exec.find_compiler()
source_root = args.baseline_root or ROOT
source = (source_root / "WhateverXe/kern_xe.cpp").read_text()
admission = re.search(
    r'if \(checkKernelArgument\("-wex-h264-pitch-fix"\)\) \{.*?\n {12}\}', source, re.S
)
if admission is None:
    raise SystemExit("missing production H.264 admission block")
fixture = (ROOT / "tests/tgl_h264_pitch_install_fixture.cpp").read_text()
header = (source_root / "WhateverXe/kern_tgl_h264_surface_pitch.inc").read_text()
variants = [("production", header, admission[0], None)]
if not args.baseline_root:
    mutations = (
        ("missing_retry", "header", "attempt < 2", "attempt < 1",
         "owned partial rollback was not recovered"),
        ("overwrite_foreign", "header",
         "if (observed[i] != NativeStore[i] && observed[i] != jump[i])",
         "if (false)", "incomplete rollback was not explicit"),
        ("missing_final_readback", "header",
         "if (!matches(StoreOffset, NativeStore))\n        return Status::RollbackFailed;",
         "if (false)\n        return Status::RollbackFailed;",
         "incomplete rollback was not explicit"),
        ("missing_admission_gate", "admission",
         "candidateReady = candidateReady && !pitchRollbackFailed;",
         "static_cast<void>(candidateReady);",
         "production candidate admission ignored rollback result"),
    )
    for name, target, old, new, expected in mutations:
        text = header if target == "header" else admission[0]
        if text.count(old) != 1:
            raise SystemExit(f"{name}: mutation must identify exactly one production expression")
        variants.append((name, header.replace(old, new, 1) if target == "header" else header,
                         admission[0].replace(old, new, 1) if target == "admission" else admission[0],
                         expected))
with tempfile.TemporaryDirectory(prefix="wex-h264-install-") as temporary:
    directory = Path(temporary)
    cpp = directory / "fixture.cpp"
    for mode in ("normal", "ndebug"):
        flags = ["-DNDEBUG"] if mode == "ndebug" else []
        if args.baseline_root:
            flags.append("-DH264_LEGACY_INSTALLER")
        for name, implementation, integration, expected in variants:
            binary = directory / f"{mode}-{name}"
            (directory / "kern_tgl_h264_surface_pitch.inc").write_text(implementation)
            cpp.write_text(fixture.replace("// PRODUCTION_ADMISSION", integration))
            subprocess.run(
                [compiler, "-std=c++17", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                 f"-fsanitize={args.sanitizer}", "-fno-sanitize-recover=all",
                 "-fno-omit-frame-pointer", *flags,
                 "-I", str(directory), "-I", str(source_root / "WhateverXe"),
                 str(cpp), "-o", str(binary)],
                check=True,
            )
            result = subprocess.run([str(binary)], capture_output=True, text=True, check=False)
            if expected is None:
                if result.returncode:
                    raise SystemExit(f"{mode}/{name}: {result.stdout}{result.stderr}")
                print(result.stdout, end="")
            elif result.returncode != -signal.SIGABRT or expected not in result.stderr:
                raise SystemExit(f"{mode}/{name}: no semantic detection: {result.stdout}{result.stderr}")
            else:
                print(f"DETECTED {mode}/{name}: {expected}")
        print(f"PASS H264 installer {mode}: {compiler}, {args.sanitizer}")
