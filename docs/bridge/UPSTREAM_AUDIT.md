# Upstream audit — XeGfx v0.1.5

## Pinned inputs

- Principal repository: `rodrigosalesf/WhateverXe-Enhanced`, branch
  `research/whateverxe-bridge-0.9.0`, based on tag `v0.9.0-enhanced-acer.1` at
  `b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8` (release/acer1-vp9).
- Reference repository: `rodgod-rr/XeGfx-intel-drivers`, tag `v0.1.5`, peeled commit
  `ff43e26ab6442dd3bc33af823a4445c8b834def0`. `main` was `cf98f0c` (three documentation
  commits after the tag). Release archive `XeGfx-0.1.5` was also inspected for layout.
- Target reference: Acer Aspire 5 A515-57, i5-12450H (Alder Lake-P), Intel UHD
  `8086:46A3`, macOS 26.7.3 (25G342), internal N156HGA-EA3 plus Philips HDMI.

## What XeGfx is (source evidence)

From `README.md`, `NOTICE`, `KNOWN-ISSUES.md` and `docs/HOW-IT-WORKS.md` at v0.1.5:

- The core is Linux i915 on FreeBSD LinuxKPI (`shim/`, `xkpi/`, built into
  `XeGfx.kext`). It enumerates engines, allocates GEM/GGTT objects, runs GuC submission, and
  owns the PCI/command interface.
- Metal goes through Apple AIR -> SPIR-V translator (`translator/`, LGPL-3.0) -> Mesa ANV
  (Vulkan, MIT) -> patched libdrm -> XeGfx DRM device nodes -> GPU.
- Video decoding/encoding is implemented as a VideoToolbox plugin/userland library
  (`video/`, `libnmxvt.dylib`) that uses Vulkan Video through ANV, libdrm and XeGfx.
  README documents H.264, HEVC (Main, Main 10), VP9 and AV1 (Main, 8/10-bit) decode and
  H.264/HEVC (8/10-bit) encode; AV1 film grain is not supported by this GPU generation.
  VP8 is not listed.
- Display is a competing stack: `XeGfxAccel.kext` (accelerator/zero-copy scan-out),
  `XeGfxIntelFB.kext` (panel/brightness/colour), `XeGfxAGDC.kext` (display policy).
- Installation deliberately matches a fake PCI device ID `ffff` and requires
  `xegfxboot=1`. `docs/INSTALL.md` instructs replacing `.kext` files, rebuilding the
  AuxKC, lowering SIP/AMFI, installing a LaunchDaemon, and using a second USB EFI.

### Coexistence finding

XeGfx cannot share the GPU with WhateverXe. Its panics/quirks and core probe need:
one PCI function owner, its own GGTT/GEM state, its own display pipe, and a fake device ID
that conflicts with WhateverXe's physical `8086:46A3` match and owner state. The bridge
therefore never attempts to load or call XeGfx kernel/userland components. Capability
facts are reused as records; nothing from XeGfx is called at runtime.

### Documented upstream evidence used by the bridge

- `KNOWN-ISSUES.md` v0.1.5: release binaries are ad-hoc signed; with AMFI fully on the Metal
  plugin does not load and the screen may stay black. `docs/INSTALL.md` repeats this and
  says the installer does not change SIP/AMFI.
- `README.md` v0.1.5 GPU table: Alder Lake-U `46a8` works on one ASUS Vivobook 15 (issue 1);
  Tiger Lake `9a49` on 0.1.3 stayed at the boot logo (issue 2), with a likely 0.1.5 fix not
  yet confirmed. These are upstream status references, not bridge validation.
- `docs/HOW-IT-WORKS.md`: WindowServer's sandbox refuses `/dev/dri`; XeGfx connects through
  the accelerator IOKit user client instead. This is not a design the bridge copies.
- Zero-copy scan-out is implemented inside `XeGfxAccel`/`XeGfxIntelFB`; it depends on XeGfx
  kext ownership and cannot be reused as an independent library.

## Component inventory and decisions

| Component (v0.1.5) | Path | License | Bridge decision | Class |
| --- | --- | --- | --- | --- |
| GPU driver / LinuxKPI i915 | `shim/`, `xkpi/`, `XeGfx.kext` | Mixed (BSD/MIT/per-file; NullMoth dma-buf PolyForm) | Blocked: claims PCI, rewrites GGTT/display; cannot coexist | blocked |
| Accelerator | `kexts/XeGfxAccel/accel/nvrm-accel.cpp` | PolyForm Noncommercial 1.0.0 | Blocked: license and XeGfx transport dependency | blocked |
| Framebuffer/display | `kexts/XeGfxIntelFB/intelfb.cpp` | PolyForm Noncommercial 1.0.0 | Blocked: license and competing display ownership | blocked |
| AGDC policy | `kexts/XeGfxAGDC/nvrm-agdc.cpp` | PolyForm Noncommercial 1.0.0 | Blocked: license and XeGfx stack | blocked |
| Metal plugin | `plugin/NVMTLDevice.m` | PolyForm Noncommercial 1.0.0 | Blocked: license, XeGfx/ANV/libdrm dependency, AMFI issue | blocked |
| Shader translator | `translator/` | LGPL-3.0 | Blocked: separate-work/coupled license | blocked |
| Mesa ANV Vulkan | `userland/patches/mesa-*.patch` | MIT (Mesa) | Blocked: requires XeGfx DRM nodes | blocked |
| NullMoth libdrm patch | `userland/patches/libdrm-macos.patch` | PolyForm Noncommercial 1.0.0 | Blocked: license and XeGfx node ioctls | blocked |
| VideoToolbox codecs | `video/` (excluding parsers) | BSD-2 for own code | Blocked for execution: Vulkan/ANV/XeGfx path; not a kernel backend | blocked |
| Bitstream parsers | `video/src/{h264,hevc,vp9,av1}parse.{c,h}` | BSD-2-Clause | Adopted verbatim, wrapped in `Media/WexBridgeMediaParsers.hpp` | compiled + unit/integration (CPU) |
| Colour math | `kexts/XeGfxIntelFB/xefb_colour.h` | BSD-2-Clause | Math ported with attribution; original kept as test oracle | compiled + differential unit (CPU) |
| GuC/HuC firmware | package kext resources | Intel firmware license | Not redistributed; owner driver already handles firmware | blocked / out of scope |
| Diagnostic tools/tests | `tools/xgprobe.c`, `tools/test_xefb_colour.c` | BSD-2-Clause | Reference for probe behavior and colour vectors | reference |

## Implemented from the audit (not copied)

- `WhateverXeBridge/XeGfxAdapter/WexBridgeXeGfxAdapter.hpp`: machine-readable 13-component
  table with license/coexistence predicates and pinned source commit. Checked by
  `tests/wexbridge_adapter.cpp`.
- `WhateverXeBridge/Display/WexBridgeColour.hpp`: clean C++ port of the integer stage math.
  Bit-identical differential check in `tests/wexbridge_colour.cpp`.
- `WhateverXeBridge/Media/XeGfxParsers/`: eight unmodified upstream parser files with
  SHA-256 provenance rechecked by `tests/wexbridge_assets.py`.
- `WhateverXeBridge/Media/WexBridgeMediaParsers.hpp`: namespaced include glue and
  deterministic H.264/HEVC/VP9/AV1/IVF metadata inspectors; real ffmpeg fixtures tested in
  `tests/wexbridge_parsers.cpp`.

## Experimental branch addendum (2026-12-22)

On `research/whateverxe-xegfx-native-backend`, further source inspection confirmed:

- `kexts/XeGfxIntelFB/` is BSD-2-Clause (with a BSD-3 backlight curve), not PolyForm;
  it remains blocked for cooperative use because it competes for display ownership and was
  not copied.
- XeGfx `video/src` and `video/vt` compile locally against Khronos Vulkan-Headers `v1.4.328`
  in an exploratory build and are preserved byte-identically under
  `WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/` with MIT/WebKit notices.
- The unmodified video backend always opens Vulkan Video through ANV/libdrm to `/dev/dri`
  provided by `XeGfx.kext`. On the target with WhateverXe owning `8086:46A3`, XeGfx kernel
  kexts are dormant, `/dev/dri` is absent, and `xevp9dec_open` fails cleanly (`-1`, Vulkan
  error `-3`). No XeGfx hardware execution occurred.
- Real VP9 P0/P2 hardware decode was observed only through the existing Apple/XeVP9
  VideoToolbox path (30/30 MD5-matched frames each); it is not XeGfx Vulkan execution.
- Existing WhateverXe owner-bound hooks (`installTGLVDEnc`/`TGLVDEnc::convert`, CSB host
  submission, `kern_xelp_video_irq.hpp`, GT resource admission, read-only `-wexbridge`
  publication) do not provide an external media context/resource/submission/fence API.
- `origin/codex/intel-media-bridge-*` branches contain portable KPI/Core/DarwinMediaKPI and a
  bounded DriverKit transport with a conditional NativeVideoToolbox consumer, but explicitly
  report all eight owner obligations missing and provide no custom GPU executor.
- See `CHECKPOINT.md` for the exact resume point and priority next steps.

## Audit gaps and limits

- Upstream issue discussions themselves were not fetched; only repository-pinned text was
  used. Hardware/issue claims are therefore documented as upstream statements.
- No XeGfx code was executed, benchmarked or loaded during this work.
- XeGfx v0.1.5 has newer `main` documentation commits only; the pinned tag remains the source
  of record.
