# Implementation status

Updated 2026-12-23 on branch `research/whateverxe-xegfx-native-backend` (derived from
`research/whateverxe-bridge-0.9.0` at `34805abbce126573cf49e0f8968bb739a315c97e`, base tag
`v0.9.0-enhanced-acer.1`, commit `b63fc37f4eb3`). See `CHECKPOINT.md` for the full resume state.
Status terms: implemented (source wired), compiled, unit, integration, simulation, hardware,
partial, blocked, unsupported.

## Component status

| Area | Files | Status | Evidence |
| --- | --- | --- | --- |
| Upstream audit & license map | `docs/bridge/UPSTREAM_AUDIT.md`, `LICENSE_MATRIX.md`, `XeGfxAdapter/WexBridgeXeGfxAdapter.hpp` | implemented, compiled, unit | 13-row table checked by `tests/wexbridge_adapter.cpp`; provenance hashes checked by `tests/wexbridge_assets.py` |
| ABI 1.0 & capability profile | `Core/WexBridgeAbi.hpp`, `Core/WexBridgeCore.hpp` | implemented, compiled, unit | `tests/wexbridge_core.cpp`; host selftest; kernel compile |
| Client/resource/quota/ownership model | `Core/WexBridgeCore.hpp` | implemented, compiled, unit | `tests/wexbridge_core.cpp` including stale handles, quotas, window, overlap |
| Job validation, arbitration, fences, recovery | `Core/WexBridgeCore.hpp` | implemented, compiled, unit, simulation | `tests/wexbridge_core.cpp`, `wexbridge simulate` deterministic trace |
| Kernel read-only hook | `WhateverXe/kern_xe_bridge.hpp`, call in `WhateverXe/kern_xe.cpp` | implemented, compiled (DEBUG + RELEASE) | `python3 tools/build.py --output build/DEBUG` and `--release`; gated by `checkKernelArgument("-wexbridge")`; not loaded/tested on hardware |
| Owner contract (Stage 1) | `WhateverXeBridge/Core/WexBridgeOwnerService.hpp` | implemented, compiled, unit, integration | `tests/wexbridge_owner_service.cpp` under ASan/UBSan: layout/ABI refusals, disabled-service refusal, full E2E submit -> fence -> readback, full-payload round trip, ownership/bounds |
| Kernel IOUserClient transport (Stage 1) | `WhateverXe/kern_xe_bridge_service.hpp` | implemented, compiled (DEBUG + RELEASE) | single selector, 4008/4096-byte in-band records, session binding, `IOLock` serialisation; frames inside the 2048-byte budget (`ownerHandle` 424, `callOwner` 168); registered only from `publishReadOnly()` behind `-wexbridge`; not booted |
| End-to-end loopback proof (Stage 1) | `tests/wexbridge_owner_service.cpp`, `Tools/wexbridge.cpp` (`e2e`) | implemented, compiled, unit, integration | host suite green; `build/tools/wexbridge e2e` returns `"result": "pass"` with `features` bit 11 clear and `hardwareDispatch: 0`; CI step runs it on every push |
| Media parsers (H.264/HEVC/VP9/AV1) | `Media/XeGfxParsers/*` (vendored BSD-2), `Media/WexBridgeMediaParsers.hpp`, `Core/WexBridgeMedia.hpp` | implemented (host), compiled, unit, integration (CPU fixtures) | `tests/wexbridge_parsers.cpp` on real ffmpeg fixtures; 8 file hashes pinned |
| Media session planner | `Core/WexBridgeMedia.hpp` | implemented, compiled, unit | NV12/P010 layout, VCS/VCS2/VECS choice, denials; cross-checked with `validateSurface` and zero-copy |
| H.264/HEVC encode | planner only; XeGfx `xeenc.c` preserved | partial | admission records for VECS; vendored XeGfx source compiles only in an exploratory local probe; no adapter, no hardware backend |
| VP9/AV1 decode | parser + planner only; XeGfx decoders preserved | partial | metadata inspection; vendored XeGfx `xevp9dec`/`xeav1dec` cannot open a Vulkan device without XeGfx DRM ownership; no cooperative backend |
| XeGfx video source preservation | `XeGfxAdapter/Backend/XeGfxVideo/*`, `Compatibility/Vulkan/*`, `XEGFX_VIDEO_ORIGIN.md` | preserved, hashes pinned; exploratory local compile only | 33 upstream files pinned in `tests/wexbridge_assets.py`; no checked-in build script, adapter, package artifact or runtime wiring |
| Native VideoToolbox VP9 control | existing Apple/XeVP9 path (`V9`, `IOGVAXDecode=2`, `-wex-acer-vp9`) | observed on target, not XeGfx | real P0/P2 30/30 frame MD5 match on host; explicitly labelled native VideoToolbox, not cooperative XeGfx execution |
| Display colour math | `Display/WexBridgeColour.hpp` | implemented, compiled, unit (differential) | `tests/wexbridge_colour.cpp` compares bit-exact against vendored `xefb_colour.h.orig`; not wired into kext display path |
| Zero-copy planner | `Core/WexBridgeZeroCopy.hpp` | implemented, compiled, unit | verdict matrix in `tests/wexbridge_core.cpp`; not wired to IOSurface or memory mapping |
| Metal/Vulkan interop | none | unsupported / blocked | dependency chain and licenses documented; no bridge code |
| Host tools | `Tools/wexbridge.cpp`, `Tools/wexbridge-probe.cpp`, `Tools/build_tools.sh`, `Tools/diagnose.sh` | implemented, compiled (host) | `wexbridge selftest` 68 checks pass; `simulate`; read-only probe ran on target and produced evidence JSON |
| Packaging & verification | `Scripts/package_candidate.sh`, `Scripts/verify_candidate.sh`, candidate `INSTALL_USB_EFI.md`/`ROLLBACK.md` | implemented, executed locally | candidate directory built with DEBUG+RELEASE kexts, checksums verified; not installed |
| CI integration | `.github/workflows/ci.yml` bridge steps | implemented, remote run recorded | required bridge tests, host tools/ad-hoc signatures, candidate packaging/upload; run URL and results recorded in TEST_RESULTS.md |
| Physical load/boot/validation | — | blocked | requires maintainer-controlled experimental USB EFI boot and authorization; no boot was modified or performed by this work |

## Classification summary

- **Implemented + compiled + CPU-tested**: ABI/core/zero-copy/media planner, colour math,
  parser wrapper with vendored parsers, adapter audit table, host tools, asset/provenance lint,
  kernel publication hook (compiled into both configurations), owner contract and IOUserClient
  transport (compiled into both configurations, exercised host-side only).
- **Preserved source only**: XeGfx v0.1.5 video/Vulkan compatibility files are byte-identical,
  hash-pinned and locally compiled in an exploratory temporary build; they are not wired into the
  kext, host tools, candidate package or CI build. See `CHECKPOINT.md`.
- **Simulation**: deterministic arbitration/fence/timeout/recovery trace (`wexbridge simulate`);
  explicitly not hardware execution.
- **Hardware-validated execution (new)**: `build/tools/wexbridge-firstlight` ran a
  deterministic transformation through the owner contract on the physical Intel Xe-LP GPU via
  Metal, matched an independent CPU reference byte for byte (0 mismatches in 1 187 840 bytes),
  rejected a deliberately wrong expectation, reproduced exactly, and released all owner
  storage. `hardwareDispatch` stays 0: the Apple driver dispatched, the bridge submitted no
  engine command stream. See `NEXUS_EXECUTION.md`.
- **Hardware**: read-only probe identity/loaded-kext evidence, plus real native VideoToolbox
  VP9 P0/P2 decode through the existing Apple/XeVP9 stack (30/30 frames each, MD5 match).
  No cooperative XeGfx backend, bridge hardware submission, encode, display colour, zero-copy
  scanout or recovery was observed.
- **Partial**: media admission exists without cooperative backend; colour math exists without
  display wiring; kernel hook and owner transport exist but were never booted with
  `-wexbridge`; native VP9 path works and is explicitly not XeGfx execution.
- **Blocked**: XeGfx Vulkan execution under WhateverXe ownership/coexistence, direct engine
  (VCS/BCS/VECS) submission from this bridge, custom hardware decode/encode through our own
  executor, Metal/Vulkan interop,
  GPU zero-copy, physical validation boot.
- **Unsupported**: VP8 decode advert, AV1/VP9 encode, hardware submission, XeGfx kernel coexistence.

## Non-regression statement

WhateverXe's existing driver paths were not replaced or refactored. The only production file
changed is `WhateverXe/kern_xe.cpp` (one gated call plus include); default behavior without
`-wexbridge` is unchanged, and existing baseline tests remain part of `python3 tools/test.py`.
