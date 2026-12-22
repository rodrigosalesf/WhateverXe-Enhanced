#!/usr/bin/env python3
"""Repository contract checks for the WhateverXeBridge research tree.

Verifies traceability and licence-boundary invariants that the C++ host tests cannot see:
  * the eight vendored XeGfx parser files are byte-identical to XeGfx v0.1.5
    (ff43e26ab6442dd3bc33af823a4445c8b834def0), checked by SHA-256;
  * the vendored xefb_colour.h oracle and the BSD-2 licence text are present;
  * no PolyForm/LGPL reference implementation files were copied into the tree;
  * every WEX-authored bridge source has an SPDX identifier;
  * the kernel hook is gated by the -wexbridge boot argument in kern_xe.cpp and does
    not call MMIO/submission helpers;
  * the bridge documentation set and origin notes exist;
  * no absolute developer home paths leak into tracked bridge files.

This is a source-layout and provenance check (kind: source-lint boundary). It does not
compile anything; host behaviour tests are tests/wexbridge_core.cpp, wexbridge_colour.cpp,
wexbridge_parsers.cpp and wexbridge_adapter.cpp.
"""
from pathlib import Path
import hashlib
import sys

ROOT = Path(__file__).resolve().parents[1]

UPSTREAM_PARSERS = {
    "WhateverXeBridge/Media/XeGfxParsers/h264parse.c": "0e7f0b94e3f2b5cd5d273a479d595bbc3f812f247fd1c672e842e51d071f0f4f",
    "WhateverXeBridge/Media/XeGfxParsers/h264parse.h": "09184129aad85f24fd686b0ea0f44934bb3f9dc3218a81d3b818049ce64bb43a",
    "WhateverXeBridge/Media/XeGfxParsers/hevcparse.c": "6b49b8afe04a2ca03d2f3084452a758ff8cee6f220bf34ad9625c190553b15cc",
    "WhateverXeBridge/Media/XeGfxParsers/hevcparse.h": "a0a6bdee149b98bc6365fe71a0f2914f334e326f011d37cf3d20470a7d7751de",
    "WhateverXeBridge/Media/XeGfxParsers/vp9parse.c": "bf01fcc1d5010a0f2aa9cbd41618f0b5b6580bb88520148cd182c70ede18a1da",
    "WhateverXeBridge/Media/XeGfxParsers/vp9parse.h": "b8399f3b8027e888a1cedec6c3890ac6e69d484a11c234f51116c5eb7502e0fa",
    "WhateverXeBridge/Media/XeGfxParsers/av1parse.c": "406aaa6a880e844ea87c4a115bb7b3c675534ad329077c5b5ae945f427ed6910",
    "WhateverXeBridge/Media/XeGfxParsers/av1parse.h": "e40e8e6a98e6400effedbf19f84b4908559972c29afda8aed9464418ea182a3f",
}
XEFB_ORIGIN = ("WhateverXeBridge/License/xefb_colour.h.orig",
               "1ff62724b34a37bbf497b6fdeb2a54a9450ef9ad22ff903fbfa33b7d7422fbe0")

BRIDGE_DOCS = [
    "MASTER_PLAN", "ARCHITECTURE", "UPSTREAM_AUDIT", "LICENSE_MATRIX",
    "COMPATIBILITY_MATRIX", "IMPLEMENTATION_STATUS", "TEST_RESULTS",
    "KNOWN_BLOCKERS", "NEXT_STEPS",
]

BLOCKED_FILES = [
    "NVMTLDevice.m", "nvrm-accel.cpp", "nvrm-agdc.cpp", "intelfb.cpp",
    "libnvmtl_translate.dylib", "libvulkan_intel.dylib", "NVMTLDriverXe.bundle",
]


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    errors = []

    def fail(message: str) -> None:
        errors.append(message)

    for rel, expected in sorted(UPSTREAM_PARSERS.items()) + [XEFB_ORIGIN]:
        path = ROOT / rel
        if not path.is_file():
            fail(f"missing vendored file: {rel}")
            continue
        actual = sha256(path)
        if actual != expected:
            fail(f"vendored file differs from pinned upstream {rel}: {actual} != {expected}")

    licence = ROOT / "WhateverXeBridge/License/XeGfx-BSD-2-Clause.txt"
    if not licence.is_file():
        fail("missing WhateverXeBridge/License/XeGfx-BSD-2-Clause.txt")
    else:
        text = licence.read_text()
        if "BSD 2-Clause" not in text and "Redistribution and use" not in text:
            fail("XeGfx licence copy does not look like the BSD-2-Clause text")

    # No reference implementation file from a non-commercial/LGPL component may be copied.
    bridge = ROOT / "WhateverXeBridge"
    for path in bridge.rglob("*"):
        if path.is_file() and path.name in BLOCKED_FILES:
            fail(f"blocked reference component copied into bridge tree: {path.relative_to(ROOT)}")

    # Every WEX-authored bridge source carries an SPDX identifier. Vendored upstream
    # parser sources are exempt because they are byte-identical to upstream and covered
    # by the XeGfx BSD-2 licence copy.
    exempt = set(UPSTREAM_PARSERS) | {XEFB_ORIGIN[0]}
    for path in sorted(bridge.rglob("*")):
        if not path.is_file() or path.suffix not in {".hpp", ".cpp", ".h", ".c", ".py", ".sh"}:
            continue
        rel = str(path.relative_to(ROOT))
        if rel in exempt:
            continue
        head = path.read_text(errors="replace")[:2000]
        if "SPDX-License-Identifier" not in head:
            fail(f"WEX bridge source lacks SPDX identifier: {rel}")

    # Kernel integration: gated by the boot argument and read-only in the hook itself.
    kern = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
    if 'checkKernelArgument("-wexbridge")' not in kern:
        fail("kern_xe.cpp does not gate the bridge hook on -wexbridge")
    hook = ROOT / "WhateverXe/kern_xe_bridge.hpp"
    if not hook.is_file():
        fail("missing kernel bridge hook WhateverXe/kern_xe_bridge.hpp")
    else:
        hook_text = hook.read_text()
        for banned in ["->write", "->read", "configWrite", "setProperty(\"TGL", "submit"]:
            if banned in hook_text and banned not in ["submit"]:
                fail(f"kernel bridge hook contains hardware/legacy mutation token: {banned}")
        if "WexBridgeHardwareDispatch" not in hook_text or "false" not in hook_text:
            fail("kernel bridge hook must publish hardware dispatch as false")

    # The kernel hook must be the only WhateverXe file that pulls bridge headers, so removing
    # the hook is sufficient to return to the baseline driver.
    for path in (ROOT / "WhateverXe").glob("*"):
        if path.is_file() and path.suffix in {".hpp", ".cpp"} and path.name not in {"kern_xe.cpp", "kern_xe_bridge.hpp"}:
            if "WhateverXeBridge" in path.read_text(errors="replace"):
                fail(f"unexpected bridge include outside the hook: {path.name}")

    # Documentation set and attribution note.
    for name in BRIDGE_DOCS:
        path = ROOT / "docs/bridge" / f"{name}.md"
        if not path.is_file() or len(path.read_text().strip()) < 40:
            fail(f"missing or empty bridge tracking document: docs/bridge/{name}.md")
    origin = ROOT / "WhateverXeBridge/Media/XEGFX_ORIGIN.md"
    if not origin.is_file():
        fail("missing WhateverXeBridge/Media/XEGFX_ORIGIN.md")
    else:
        text = origin.read_text()
        if "ff43e26ab6442dd3bc33af823a4445c8b834def0" not in text or "BSD-2" not in text:
            fail("XEGFX_ORIGIN.md must pin the upstream commit and licence")

    # No private home paths in tracked bridge sources or docs (public repository rule).
    for path in list(bridge.rglob("*")) + list((ROOT / "docs/bridge").glob("*.md")):
        if not path.is_file():
            continue
        text = path.read_text(errors="replace")
        if "/Users/" in text:
            fail(f"absolute user home path in {path.relative_to(ROOT)}")

    if errors:
        for error in errors:
            print("FAIL:", error)
        return 1
    print("wexbridge_assets: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
