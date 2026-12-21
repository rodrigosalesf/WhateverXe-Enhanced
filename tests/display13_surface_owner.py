#!/usr/bin/env python3
"""Exercise the production native scanout owner probe through its GGTT consumer."""

import argparse
from pathlib import Path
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
    "--sanitizer", default="address,undefined", choices=("address,undefined", "undefined", "thread")
)
args = parser.parse_args()
compiler = args.compiler or checked_exec.find_compiler()
source = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
start = source.index("struct Display13SurfaceIO {")
end = source.index("\n};", start) + len("\n};")
fixture = (ROOT / "tests/display13_surface_owner_fixture.cpp").read_text()
exchange_start = source.index("struct XE::ScanoutExchange {")
exchange_end = source.index("\n};", exchange_start) + len("\n};")
fixture = fixture.replace("// SCANOUT_EXCHANGE", source[exchange_start:exchange_end].replace(
    "struct XE::ScanoutExchange", "struct ScanoutExchange", 1))
fixture = fixture.replace("// SURFACE_IO", source[start:end])
start = source.index("static Display13FBMemory::Readout display13FBInspectMemory(")
end = source.index("\n}\n}", start) + len("\n}")
fixture = fixture.replace("// INSPECT_MEMORY", source[start:end])
start = source.index("static bool display13FBAssociations(")
end = source.index("\n}", start) + len("\n}")
fixture = fixture.replace("// IRQ_CONSUMER", source[start:end])
start = source.index("enum class Display13FBScanoutProof ")
end = source.index(";", start) + 1
fixture = fixture.replace("// SCANOUT_PROOF_ENUM", source[start:end])
start = source.index("static IOService *display13FBUpdateScanoutProof(")
end = source.index("\n}", start) + len("\n}")
fixture = fixture.replace("// SCANOUT_PROOF_UPDATE", source[start:end])
setup = source.index("XE::ScanoutResult XE::wrapAlderLakeNScanoutSetup(")
start = source.index("\tif(admitted) {\n\t\tr=display13FBInspectMemory(", setup)
end = source.index("\n\tif(swap[6])swap[22]=c.memoryFaulted;", start)
fixture = fixture.replace("// SETUP_FINAL_OUTCOME", source[start:end])
irq_model = (ROOT / "tests/display13_fb_irq.cpp").read_text()
start = irq_model.index("struct IO {")
end = irq_model.index("\n};", start) + len("\n};")
fixture = fixture.replace("// IRQ_MODEL", irq_model[start:end].replace("assert(", "TEST_REQUIRE("))
irq_methods = []
for signature in (
    "static uint32_t display13FBUnprovenNativePipes(",
    "static TGLFBBinding::Readout adlnInspectPathBinding(",
    "static bool adlnIRQOwner(",
    "static void adlnIRQCache(",
    "static void adlnIRQRecord(",
    "IOReturn XE::wrapDisplay13FBEnableIRQ(",
    "IOReturn XE::wrapDisplay13FBDisableIRQ(",
    "void XE::wrapDisplay13FBConfigureVBL(",
    "bool XE::wrapDisplay13FBProcessIRQ(",
    "void XE::wrapDisplay13FBProcessDE(",
    "bool XE::wrapAlderLakeNScanoutAllocate(",
    "bool XE::adlnAllocateScanout(",
    "XE::ScanoutResult XE::wrapAlderLakeNScanoutSetup(",
):
    start = source.index(signature)
    end = source.index("\n}", start) + len("\n}")
    irq_methods.append(source[start:end])
fixture = fixture.replace("// IRQ_METHODS", "\n".join(irq_methods))

# Panel/clock operations remain modeled leaves. Preserve the real IRQ producer,
# admission, restore and cleanup around them before invoking VBL/IRQ consumers.
lifecycle = (ROOT / "WhateverXe/kern_dsi_adapter_lifecycle.inc").read_text()
stop = lifecycle.index("bool XE::quiesceDSIPath(")
resume = lifecycle.index("bool XE::resumeDSIPath(")
def lifecycle_fragment(begin, finish, origin):
    function = lifecycle[origin:lifecycle.index("\n}", origin) + 2]
    if function.count(begin) != 1:
        raise SystemExit("DSI fragment needs one production anchor: " + begin)
    start = function.index(begin)
    return function[start:function.index(finish, start)]

stop_source = lifecycle[stop:resume]
def stop_fragment(begin, finish):
    if stop_source.count(begin) != 1:
        raise SystemExit("DSI stop fragment needs one production anchor: " + begin)
    start = stop_source.index(begin)
    return stop_source[start:stop_source.index(finish, start)]

fixture = fixture.replace("// DSI_STOP_ADMISSION", stop_fragment(
    "const auto queued=[&](unsigned offset)", "\n        IOSimpleLockUnlockEnableInterrupt(irq.lock,saved);"))
fixture = fixture.replace("// DSI_STOP_PARK", stop_fragment(
    "record[8]=irq.handlers;", "\n            IOSimpleLockUnlockEnableInterrupt(irq.lock,saved);"))
fixture = fixture.replace("// DSI_STOP_RESTORE", stop_fragment(
    "irq.quiescing=false;irq.blockedPipes=0;", "\n        }\n    }\n    if(masked)dsiIRQParked="))
fixture = fixture.replace("// DSI_RESUME_ADMISSION", lifecycle_fragment(
    "const auto queued=[&](unsigned offset)", "\n        IOSimpleLockUnlockEnableInterrupt(irq.lock,saved);", resume))
restore = lifecycle_fragment("const auto wells=irqIO.read(Display13FBIRQ::Driver);",
    "\n                if(restored && cursor && owned())", resume)
fixture = fixture.replace("// DSI_RESUME_RESTORE", restore + "\n    }")
fixture = fixture.replace("// DSI_RESUME_CLEANUP", lifecycle_fragment(
    "irq.quiescing=false;irq.blockedPipes=0;", "\n            complete=restored", resume))
start = lifecycle.index("const auto unproven=display13FBUnprovenNativePipes(", resume)
end = lifecycle.index("\n                    irqReceipt[15]", start)
fixture = fixture.replace("// DSI_RESUME_IRQ", lifecycle[start:end])

variants = [("production", fixture, None)]
# Move only the atomic refusal bit before the IRQ lock. Publication and the
# non-atomic proof tuple remain locked: TSan alone cannot detect this ordering.
withdrawal = "  __atomic_fetch_or(&c.nativeScanoutBlocked,1U<<pipe,__ATOMIC_RELEASE);\n"
lock_acquire = " const auto lock=irq.lock;const auto saved=lock ? IOSimpleLockLockDisableInterrupt(lock) : 0;\n"
if fixture.count(withdrawal) != 1 or fixture.count(lock_acquire) != 1:
    raise SystemExit("refusal-mask mutation must identify one production update and lock")
mutant = fixture.replace(withdrawal, "", 1)
mutant = mutant.replace(lock_acquire,
    " if(action==Display13FBScanoutProof::Withdraw)\n" + withdrawal + lock_acquire, 1)
variants.append(("refusal_before_irq_lock", mutant, "!race.armedAfterWithdrawal"))
# Admission must reject a warm disabled owner before any restoration writes.
owner_guard = "(irq.state.enabled || coldStage==5)"
master_guard = "((master&Display13FBIRQ::Enable) || coldStage==5)"
if fixture.count(owner_guard) != 1 or fixture.count(master_guard) != 1:
    raise SystemExit("warm admission mutation must identify both production guards")
mutant = fixture.replace(owner_guard, "true", 1).replace(master_guard, "true", 1)
variants.append(("warm_disabled_admitted", mutant, "!result.admitted"))

with tempfile.TemporaryDirectory(prefix="display13-surface-owner-") as directory:
    directory = Path(directory)
    cpp = directory / "fixture.cpp"
    for mode in ("normal", "ndebug"):
        for name, implementation, expected in variants:
            cpp.write_text(implementation)
            executable = directory / f"{mode}-{name}"
            command = [
                compiler,
                "-std=c++17",
                "-O1",
                "-g",
                "-Wall",
                "-Wextra",
                "-Werror",
                f"-fsanitize={args.sanitizer}",
                "-fno-sanitize-recover=all",
                "-fno-omit-frame-pointer",
                "-pthread",
                "-I" + str(ROOT / "WhateverXe"),
                "-I" + str(ROOT / "tests"),
            ]
            if mode == "ndebug":
                command.append("-DNDEBUG")
            command.extend((str(cpp), "-o", str(executable)))
            subprocess.run(command, check=True)
            result = subprocess.run([str(executable)], capture_output=True, text=True, check=False)
            if expected is None:
                if result.returncode:
                    raise SystemExit(f"{mode}/{name}: {result.stdout}{result.stderr}")
                print(result.stdout, end="")
            else:
                diagnostics = ("WARNING: ThreadSanitizer", "FATAL: ThreadSanitizer",
                    "ERROR: AddressSanitizer", "ERROR: LeakSanitizer", "runtime error:")
                if (result.returncode != -signal.SIGABRT or expected not in result.stderr or
                        any(marker in result.stderr for marker in diagnostics)):
                    raise SystemExit(f"{mode}/{name}: no semantic detection: {result.stdout}{result.stderr}")
                print(f"DETECTED {mode}/{name}: {expected}", flush=True)
        print(f"PASS {mode}: {compiler}, {args.sanitizer}", flush=True)
