#!/usr/bin/env python3
"""Exercise the production native scanout owner probe through its GGTT consumer."""

import argparse
from pathlib import Path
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
setup = source.index("void XE::wrapAlderLakeNScanoutSetup(")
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
    "void XE::wrapAlderLakeNScanoutSetup(",
):
    start = source.index(signature)
    end = source.index("\n}", start) + len("\n}")
    irq_methods.append(source[start:end])
fixture = fixture.replace("// IRQ_METHODS", "\n".join(irq_methods))

with tempfile.TemporaryDirectory(prefix="display13-surface-owner-") as directory:
    directory = Path(directory)
    cpp = directory / "fixture.cpp"
    cpp.write_text(fixture)
    for mode in ("normal", "ndebug"):
        executable = directory / mode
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
        subprocess.run([str(executable)], check=True)
        print(f"PASS {mode}: {compiler}, {args.sanitizer}", flush=True)
