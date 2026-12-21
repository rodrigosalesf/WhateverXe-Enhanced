#!/usr/bin/env python3
"""Exercise the real E6 identity producer and RGB modeset consumer.

Native object storage, boot arguments and serialized MMIO are modeled leaves.
The exact donor pipe writer remains covered by display13_boot_handoff_native.
Mutation failures require their specific contract diagnostic in both builds;
compiler or sanitizer failures never count as detection.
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


def function(source, signature):
    match = re.search(re.escape(signature) + r".*?\n\}", source, re.S)
    if match is None:
        raise SystemExit(f"missing production function: {signature}")
    return match[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler")
    parser.add_argument("--sanitizer", default="address,undefined",
                        choices=("address,undefined", "undefined"))
    args = parser.parse_args()
    compiler = args.compiler or checked_exec.find_compiler()
    source = read_source(ROOT / "WhateverXe/kern_xe.cpp")
    cache = re.search(r"struct TGLPanelDepthCache .*?static TGLPanelDepthCache tglPanelDepthCache\[2\];",
                      source, re.S)
    if cache is None:
        raise SystemExit("missing production panel cache")
    methods = "\n".join(function(source, signature) for signature in (
        "uint32_t XE::tglPanelDepthPort(", "void XE::cachePanelDepth(",
        "void XE::resetPanelDepth(", "bool XE::e6SpatialDither(",
        "uint8_t *XE::display13SSTPort(", "bool XE::prepareDisplay13RGBMode(",
    ))
    header = (ROOT / "WhateverXe/kern_e6_display_quality.hpp").read_text()
    fixture = (ROOT / "tests/e6_color_pipeline_fixture.cpp").read_text()
    mutations = (
        ("lost_ci829_precision", "header", "((st2?ST2:ST1)&Display13DitherMask)|PipePrecision;",
         "((st2?ST2:ST1)&Display13DitherMask);",
         "reference precision plan was lost"),
        ("lost_retention_guard", "methods", "if (!match) return false;", "(void)match;",
         "retained mode ignored color register loss"),
        ("identity_from_depth_only", "methods",
         "maximum==6 && E6DisplayQuality::referencePanel(data,128)", "maximum==6",
         "unqualified panel received reference policy"),
        ("stale_edid_after_error", "methods", "if(block!=1)return;", "if(block!=1 || result)return;",
         "unqualified panel received reference policy"),
        ("lost_pci_guard", "methods", "tglDeviceId!=0x46A3 || ", "",
         "foreign or disabled path received reference policy"),
        ("lost_opt_in", "methods", '!checkKernelArgument("-wex-e6-spatial") || ', "",
         "foreign or disabled path received reference policy"),
        ("lost_spatial_precision", "header", "RetainedColorMask=PixelTruncate|PipePrecision;",
         "RetainedColorMask=PixelTruncate;",
         "spatial retention ignored native precision or rounding"),
    )
    variants = [("production", header, methods, None)]
    for name, target, old, new, diagnostic in mutations:
        text = header if target == "header" else methods
        if text.count(old) != 1:
            raise SystemExit(f"{name}: mutation must identify one production expression")
        variants.append((name, header.replace(old, new, 1) if target == "header" else header,
                         methods.replace(old, new, 1) if target == "methods" else methods,
                         diagnostic))
    with tempfile.TemporaryDirectory(prefix="wex-e6-color-") as temporary:
        directory = Path(temporary)
        cpp = directory / "fixture.cpp"
        for mode in ("normal", "ndebug"):
            for name, implementation, production, diagnostic in variants:
                (directory / "kern_e6_display_quality.hpp").write_text(implementation)
                cpp.write_text(fixture.replace("// PRODUCTION_CACHE", cache[0])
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
            print(f"PASS E6 color pipeline {mode}: {compiler}, {args.sanitizer}")


if __name__ == "__main__":
    main()
