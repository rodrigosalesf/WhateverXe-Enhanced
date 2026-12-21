#!/usr/bin/env python3
"""Execute the production PG credit-capture boundary and its real consumers.

The extracted block comes from adlnPowerReference. NativeBridge::putPG and
Display13DBUF::restoreAllocation consume its state without substituting a
refcount or credit model. Owner admission, stopped-display/IRQ proof and IO are
explicit boundaries; this is not a complete native power-transition replay.
"""

import argparse
from pathlib import Path
import re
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
args = parser.parse_args()
compiler = args.compiler or checked_exec.find_compiler()
source = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
entry = source.index("bool XE::adlnPowerReference(")
start = source.index("        // A bank may be off", entry)
end = source.index("\n\t\tDisplay13FBPowerIO io {c.map};", start)
capture = source[start:end]
consumer = re.search(r"case 2: (result=c\.bridge\.putPG\(io,domain\);)break;", source[entry:])[1]
fixture = (ROOT / "tests/display13_power_release_fixture.cpp").read_text()
fixture = fixture.replace("// CAPTURE_BOUNDARY", capture).replace("// PG_CONSUMER", consumer)

with tempfile.TemporaryDirectory(prefix="display13-pg-credit-") as directory:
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
            "-I" + str(ROOT / "WhateverXe"),
        ]
        if mode == "ndebug":
            command.append("-DNDEBUG")
        command.extend((str(cpp), "-o", str(executable)))
        subprocess.run(command, check=True)
        subprocess.run([str(executable)], check=True)
        print(f"PASS {mode}: {compiler}, {args.sanitizer}", flush=True)
