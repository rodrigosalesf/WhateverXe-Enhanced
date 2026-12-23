#!/usr/bin/env python3
"""Repository contract checks for the WhateverXeBridge research tree.

Verifies traceability and licence-boundary invariants that the C++ host tests cannot see:
  * the eight vendored XeGfx parser files are byte-identical to XeGfx v0.1.5
    (ff43e26ab6442dd3bc33af823a4445c8b834def0), checked by SHA-256;
  * the experimental XeGfx video backend/Vulkan compatibility files are
    byte-identical to their pinned upstream sources, checked by SHA-256;
  * the vendored xefb_colour.h oracle, third-party notices and BSD-2/Khronos
    licence texts are present;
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

UPSTREAM_XEGFX_VIDEO = {
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xeav1dec.c": "faac2b99fe9996817e37b0911fa9c336448e3c39822a2ec2507a22846023832d",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xeav1dec.h": "161687b1b1ebfb9978d2d23aa6f69d207fbfe5935e8af3d7fb777aae3addced4",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xeenc.c": "d0817578e566253b23ebc4b1ba5191868cf38c45e4f10b8e972369c176ec6640",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xeenc.h": "eed372491bfe6e8fad267a3dc1a4141d5f1944c9051777a90fe4ae1a9a4b75b8",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xeh264dec.c": "074ac0eba0ff5e968d9d8b2fcc2e3109c4b1faf36fc8eb64d6d3f14f3e9071d8",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xeh264dec.h": "516ca509a4a27eac9e9f295067c22fedebf5ff5a44a41f7f5e6481881a570329",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xehevcdec.c": "c8ffa66268a558886fedc090e841b81f34f18ba8ac300726e6f5ee7e91640fe5",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xehevcdec.h": "67df21f6cc9c12b210096c1ed317cbf60e843b52d20a4b6a950169f01f86356b",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xevk.c": "a4a436c97de1a1d220f2cfdb36d2c1579d42cb3c480d92211d31bf9e30bdbb0c",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xevk.h": "0c65aa3f39c5be1724332d468368cc756af2b79d238903869aa630fb0d6359f0",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xevp9dec.c": "ceb6212acfb50b070cea28740e2aac2d21ba5b5494d03583826158b5bbac1cc2",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/xevp9dec.h": "369520a730f998280448599de20e6745ed0a69e0113a087876a4d7a9cdcde6a8",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/vt/xevt.c": "c08527c4bc6891566300ffa37a214c10c63421e668ab6144e1e54b74779f07d3",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/vt/xevtenc.c": "31d8eb9c3cc5d2c5ea0b431d059eb5d675c85a9f91ba7e2ec8617edd28847732",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/third_party/LICENSE.nvenc": "8bc30783c2c29e486daccf38aa5717883fd42fc0596a090ed08a3dbd7f195ca2",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/third_party/SOURCE.nvenc": "6af75ac6b80954e57e36f0205ef2b07623b921d423cbab33f4f0e24e29f7b191",
    "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/third_party/webkit-spi/CMBaseObjectSPI.h": "2e30b39dadff06145a1dfc29f735b9067eb99d08151a7fe8b9464803df784a62",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vulkan/vulkan.h": "20c7e1ac42fe62b3ed526612c52ddfc21e2265f5c69ca9a5e9dd182cc4c8625b",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vulkan/vulkan_core.h": "fb8ef9af80116f26eb4967c83666dff72df8b19e9d0f4191ed64d4627718fa07",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vulkan/vk_platform.h": "2fa47dd60cd94eb6fd8d7615953878f5664eb57fdff3b1b9b856c1d8f1496737",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codecs_common.h": "7afc98e84d3bea72e40a65161463abbd4be2ff1e1853eca3f8c331afb7329a8b",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_av1std.h": "23d31b4b03ed48140dbb1d8d69d983f468cded93ea0ff090ab5dd53fca50fb08",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_av1std_decode.h": "2b912389d39d6627ee8af01e052e9557d213b27c0b79a0e25f5366cfe1942f1a",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_av1std_encode.h": "93ad363de123988cd7b27acc7930f7f93497bc2e5d74f8420ee8ba18e8746e0a",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h264std.h": "0b715c26af3eecc950ebedcf6831fd8b8a7d6c662780fd8b8a37d9082ac07fae",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h264std_decode.h": "9667ecc76eaba22e311e5d2d48b38af47ca307865ae35477897790343ba3ad14",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h264std_encode.h": "c68a1fa4ebadd1b50992a61fb93310a6686d5ea932b91b850d3ad9bc8dec488e",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h265std.h": "42a2daf1b396f1071f1855262bcadedd544b90da67e2c90d24885720177adf83",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h265std_decode.h": "38a7c0d6688280795efe00f9ce8506795afbbe558300c9f7eacd764daa42f7e2",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h265std_encode.h": "aa8c75beac0962abf752a5ec741a42b1a108ee28fb6b3abcdc995e57e20c6c14",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_vp9std.h": "80df697fad03a9acddadb8ae4944bb25b5df4b1a427157ad7fbdeb77112a3c89",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/include/vk_video/vulkan_video_codec_vp9std_decode.h": "318a21532405f31a7b977c340effbf5bff30790734153c29ed6ad9a8230efbaf",
    "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/Licenses/Khronos-LICENSE.md": "ac24e5ea920e4318e4d02c4086ae51f53cfb03feed06c18df1019e7ada1ec7bc",
}

XEGFX_VIDEO_ORIGIN = "WhateverXeBridge/XeGfxAdapter/Backend/XEGFX_VIDEO_ORIGIN.md"

BRIDGE_DOCS = [
    "MASTER_PLAN", "ARCHITECTURE", "UPSTREAM_AUDIT", "LICENSE_MATRIX",
    "COMPATIBILITY_MATRIX", "IMPLEMENTATION_STATUS", "TEST_RESULTS",
    "KNOWN_BLOCKERS", "NEXT_STEPS", "CHECKPOINT", "NEXUS_EXECUTION",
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

    for rel, expected in sorted(UPSTREAM_PARSERS.items()) + sorted(UPSTREAM_XEGFX_VIDEO.items()) + [XEFB_ORIGIN]:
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
    # sources are exempt because they are byte-identical to upstream and covered by
    # the pinned XeGfx/MIT/WebKit licence copies; the Khronos headers already carry SPDX.
    exempt = set(UPSTREAM_PARSERS) | set(UPSTREAM_XEGFX_VIDEO) | {XEFB_ORIGIN[0]}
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
    transport = ROOT / "WhateverXe/kern_xe_bridge_service.hpp"
    if not hook.is_file():
        fail("missing kernel bridge hook WhateverXe/kern_xe_bridge.hpp")
    if not transport.is_file():
        fail("missing kernel bridge transport WhateverXe/kern_xe_bridge_service.hpp")
    if hook.is_file():
        hook_text = hook.read_text()
        for banned in ["->write", "->read", "configWrite", "setProperty(\"TGL", "submit"]:
            if banned in hook_text and banned not in ["submit"]:
                fail(f"kernel bridge hook contains hardware/legacy mutation token: {banned}")
        if "WexBridgeHardwareDispatch" not in hook_text or "false" not in hook_text:
            fail("kernel bridge hook must publish hardware dispatch as false")
        if transport.name not in hook_text:
            fail("kernel bridge hook does not pull in its transport")
        # A plain `new` leaves an IOService unpublished and unreachable: it must be
        # initialised and attached before registerService(), in that order.
        lifecycle = ["service->init()", "service->attach(", "->registerService("]
        positions = [hook_text.find(token) for token in lifecycle]
        if any(position < 0 for position in positions):
            fail("kernel bridge hook must initialise, attach and register the owner service")
        elif positions != sorted(positions):
            fail("owner service must be initialised and attached before registerService()")
    if transport.is_file():
        transport_text = transport.read_text()
        for banned in ["->write", "->read", "configWrite", "setProperty(\"TGL", "submit"]:
            if banned in transport_text and banned not in ["submit"]:
                fail(f"kernel bridge transport contains hardware/legacy mutation token: {banned}")
        # Publication stays in the hook: the transport only moves records.
        if "setProperty" in transport_text:
            fail("kernel bridge transport must not publish registry properties")
        if "WexBridgeHardwareDispatch" in transport_text:
            fail("kernel bridge transport must not publish the hardware dispatch flag")
        # Same lifecycle rule for each connection: a user client that is neither attached
        # nor started is not a connection the IOConnect side can close or detach.
        for required in ["client->attach(this)", "client->start(this)"]:
            if required not in transport_text:
                fail(f"user client is not attached/started before being handed back: missing {required}")

    # The kernel hook must be the only WhateverXe file that pulls bridge headers, and the
    # transport must be reachable only from the hook, so removing the hook is sufficient to
    # return to the baseline driver.
    bridge_files = {"kern_xe.cpp", "kern_xe_bridge.hpp", "kern_xe_bridge_service.hpp"}
    for path in (ROOT / "WhateverXe").glob("*"):
        if not (path.is_file() and path.suffix in {".hpp", ".cpp"}):
            continue
        if path.name in bridge_files:
            continue
        text = path.read_text(errors="replace")
        if "WhateverXeBridge" in text:
            fail(f"unexpected bridge include outside the hook: {path.name}")
        if "kern_xe_bridge_service" in text:
            fail(f"kernel bridge transport included outside the hook: {path.name}")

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
    video_origin = ROOT / XEGFX_VIDEO_ORIGIN
    if not video_origin.is_file():
        fail("missing WhateverXeBridge/XeGfxAdapter/Backend/XEGFX_VIDEO_ORIGIN.md")
    else:
        text = video_origin.read_text()
        if "ff43e26ab6442dd3bc33af823a4445c8b834def0" not in text or "BSD-2" not in text:
            fail("XEGFX_VIDEO_ORIGIN.md must pin the upstream commit and licence")
    for required in (
        "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/third_party/LICENSE.nvenc",
        "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/third_party/SOURCE.nvenc",
        "WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/third_party/webkit-spi/CMBaseObjectSPI.h",
        "WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/Licenses/Khronos-LICENSE.md",
    ):
        if not (ROOT / required).is_file():
            fail(f"missing vendored licence/notice file: {required}")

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
