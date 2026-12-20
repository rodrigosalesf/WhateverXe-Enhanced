#!/usr/bin/env python3
"""Execute production gamma wrappers through the GMBus write consumer.

Native curve generation, locks/threads and MMIO are host boundaries. This
checks propagation of exact source curves and units, not optical calibration.
"""

import argparse
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile

from production_source import read_source

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import checked_exec


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler")
    parser.add_argument("--sanitizer", default="address,undefined",
                        choices=("address,undefined", "undefined"))
    args = parser.parse_args()
    compiler = args.compiler or checked_exec.find_compiler()
    source = read_source(ROOT / "WhateverXe/kern_xe.cpp")
    start = source.index("struct AlderLakeNGammaObservation {")
    end = source.index("static bool adlnArbitrationSerialize(", start)
    state = source[start:end]
    methods = []
    for name in ("wrapAlderLakeNPreGamma", "wrapAlderLakeNGammaTable",
                 "wrapAlderLakeNGamma10", "wrapDisplay13GMBusWrite"):
        match = re.search(r"void XE::" + name + r"\(.*?\n\}", source, re.S)
        if match is None:
            raise SystemExit(f"missing production wrapper: {name}")
        methods.append(match[0])
    methods = "\n".join(methods)
    header = (ROOT / "WhateverXe/kern_display13_color.hpp").read_text()
    fixture = (ROOT / "tests/e6_gamma_pipeline_fixture.cpp").read_text()
    mutations = (
        ("duplicate_table_admitted", "header", "tableCalls==1 &&", "tableCalls>=1 &&",
         "incomplete upload changed endpoint units"),
        ("unverified_table_admitted", "header", "verifiedWrites==1024", "verifiedWrites<=1024",
         "incomplete upload changed endpoint units"),
        ("nested_upload_admitted", "header", "!nested &&", "nested<=1 &&",
         "incomplete upload changed endpoint units"),
        ("endpoint_left_in_u10", "methods", "value=Display13Color::gamma10MaxToU16(value);", "value=value;",
         "valid endpoint units changed"),
        ("rounded_lut_truncated", "header", "uint64_t(value)*k+2)/4", "uint64_t(value)*k)/4",
         "near-black gamma precision was truncated"),
        ("null_pre_owner_admitted", "methods", "const bool associated=p && fb && display13FBPower.access &&",
         "const bool associated=p && fb &&", "missing access owner authorized LUT conversion"),
        ("post_owner_redirected", "methods",
         "FunctionCast(wrapDisplay13GMBusWrite,callbackXE->orgDisplay13GMBusWrite)(access,reg,value);",
         "FunctionCast(wrapDisplay13GMBusWrite,callbackXE->orgDisplay13GMBusWrite)(display13FBPower.access,reg,value);",
         "post-gamma index destination or value changed"),
    )
    variants = [("production", header, methods, None)]
    for name, target, old, new, diagnostic in mutations:
        text = header if target == "header" else methods
        if text.count(old) != 1:
            raise SystemExit(f"{name}: mutation must identify one production expression")
        variants.append((name, header.replace(old, new, 1) if target == "header" else header,
                         methods.replace(old, new, 1) if target == "methods" else methods,
                         diagnostic))
    with tempfile.TemporaryDirectory(prefix="wex-e6-gamma-") as temporary:
        directory = Path(temporary)
        cpp = directory / "fixture.cpp"
        for mode in ("normal", "ndebug"):
            for name, implementation, production, diagnostic in variants:
                (directory / "kern_display13_color.hpp").write_text(implementation)
                cpp.write_text(fixture.replace("// PRODUCTION_STATE", state)
                               .replace("// PRODUCTION_METHODS", production))
                binary = directory / f"{mode}-{name}"
                subprocess.run(
                    [compiler, "-std=c++17", "-O1", "-g", f"-fsanitize={args.sanitizer}",
                     "-fno-sanitize-recover=all", "-fno-omit-frame-pointer",
                     *(["-DNDEBUG"] if mode == "ndebug" else []),
                     "-I", str(directory), "-I", str(ROOT / "WhateverXe"),
                     str(cpp), "-o", str(binary)], check=True,
                )
                result = subprocess.run([str(binary)], capture_output=True, text=True, check=False)
                if diagnostic is None:
                    if result.returncode:
                        raise SystemExit(f"{mode}/{name}: {result.stdout}{result.stderr}")
                    print(result.stdout, end="")
                elif result.returncode != -signal.SIGABRT or diagnostic not in result.stderr:
                    raise SystemExit(f"{mode}/{name}: no semantic detection: {result.stdout}{result.stderr}")
                else:
                    print(f"DETECTED {mode}/{name}: {diagnostic}")
            print(f"PASS E6 gamma pipeline {mode}: {compiler}, {args.sanitizer}")


if __name__ == "__main__":
    main()
