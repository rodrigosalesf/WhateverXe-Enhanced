# Compatibility matrix

Status categories used across bridge documents:
`implemented` (source exists and is wired), `compiled` (builds in the target configuration),
`unit` / `integration` / `simulation` (host CPU evidence), `hardware` (observed on physical
target), `partial`, `blocked`, `unsupported`.

## Platform admission (derived capabilities)

`Core/WexBridgeCore.hpp::deriveCapabilities` is an audited static table, not a hardware probe.
It refuses unknown/mismatched identities instead of guessing.

| Profile | Family/Display/GT admitted | Engines | Decode advertised | Encode advertised | Evidence |
| --- | --- | --- | --- | --- | --- |
| Alder Lake-P (`8086:46A3`, rev 0x0c, subsys 1025:1616, Acer reference) | ADL-P / XeLPD / ADLPMobile | RCS, CCS, VCS, VCS2, BCS, VECS | H.264, HEVC, VP9, AV1 | H.264, HEVC | compiled + unit (`wexbridge_core`, `tools/wexbridge capabilities`), read-only probe identity |
| Tiger Lake / Raptor Lake-P with matching display+GT | admitted | all six | H.264, HEVC, VP9, AV1 | H.264, HEVC | compiled + unit |
| Alder Lake-N / S / Raptor Lake-S with matching GT | admitted | RCS, VCS, BCS, VECS (no CCS/VCS2) | H.264, HEVC, VP9, AV1 | H.264, HEVC | compiled + unit |
| Rocket Lake, unknown family/GT/display, fake/zero device, vendor != 8086, revision > 255 | refused | 0 | none | none | compiled + unit counterexamples |

Never advertised on any profile: `FeatureHardwareSubmission`, `FeatureXeGfxKernelCoexist`,
VP8 codec bit, AV1 encode, VP9 encode. Advertisement means "the audited platform engine
supports this and a planner may admit a session once a backend exists"; the bridge itself
does not decode or encode.

## XeGfx component compatibility

| Component | Can run under WhateverXe ownership? | Can be reused in bridge source? | Bridge status |
| --- | --- | --- | --- |
| XeGfx kernel stack (i915/LinuxKPI) | No — requires PCI/display ownership, fake device ID `ffff`, `xegfxboot=1` | No practical reuse | blocked |
| XeGfxAccel / XeGfxAGDC | No — competing accelerator/display/AGDC stack | No (PolyForm) | blocked |
| XeGfxIntelFB | No — competing display/framebuffer owner; not copied | Yes (BSD-2, backlight curve BSD-3) — corrected classification | blocked by ownership, not license |
| Metal plugin (`NVMTLDriverXe`) | No — depends on XeGfx/ANV/libdrm; KNOWN-ISSUES documents ad-hoc plugin failure with full AMFI | No (PolyForm) | blocked |
| Shader translator | No — coupled LGPL library and depends on ANV | No (LGPL-3.0) | blocked |
| ANV/libdrm shim | No — requires XeGfx DRM nodes and userclient | No practical reuse | blocked |
| VideoToolbox decoder/encoder library | No — runs over Vulkan Video/ANV/libdrm/XeGfx (`/dev/dri` absent under WhateverXe) | Yes for own BSD-2 code (+ MIT/WebKit notices); source vendored unmodified, not wired | blocked for execution; source preserved and hash-pinned |
| Native VideoToolbox XeVP9 path | Yes — existing Apple/TGL VA stack under WhateverXe ownership | Not XeGfx code | real VP9 P0/P2 decode observed on host (30/30 MD5 match each, `hw=true`); labelled native fallback/control, not cooperative XeGfx backend |
| Bitstream parsers | N/A (host/userland pure C) | Yes (BSD-2) | adopted, compiled, unit + fixture integration (CPU) |
| Colour math (`xefb_colour.h`) | N/A (pure integer functions) | Yes (BSD-2) | ported, compiled, differential unit (CPU); not wired into display path |
| Diagnostic probe / colour test | N/A (read-only/userland) | Yes (BSD-2) | behavior/vectors used as reference; WEX tools re-authored |

## Bridge feature matrix

| Feature | State | Evidence / limit |
| --- | --- | --- |
| ABI header validation & negotiation (1.0) | implemented, compiled, unit | `wexbridge_core.cpp`; rejects major/minor mismatch, bad magic/size/flags/reserved and unknown feature/engine bits are masked |
| Client lifecycle, generation handles, quotas | implemented, compiled, unit | `wexbridge_core.cpp`; stale/reused handle, per-client/total quota, cleanup on close |
| Abstract resource table (buffer/surface/context/fence/media session) | implemented, compiled, unit | address window 1 GiB at `0x100000000`, 64-byte alignment, non-overlap, per-client ownership |
| Job submission validation | implemented, compiled, unit | bounded 64 KiB, queue depth 8/engine, source/destination overlap, fence monotonic, timeout bounds; no command buffer is emitted |
| Engine arbitration | implemented, compiled, unit, simulation | round-robin across clients, FIFO per client; `wexbridge simulate` deterministic trace |
| Timeline fences & waiters | implemented, compiled, unit | monotonic signal, pending/satisfied/timeout, error poisoning, waiter cap 32 |
| Timeout handling & recovery state machine | implemented, compiled, unit, simulation | two consecutive timeouts or `DeviceLost` -> Recovering; finish success/failure; no GPU reset is performed by the bridge |
| Secure/trusted isolation | partial | state-machine isolation only; no kernel user client/IOKit interface exists yet, so no userspace can reach it (no arbitrary MMIO/physical memory/commands) |
| Kernel hook (read-only publication) | implemented, compiled (DEBUG/RELEASE), not hardware-tested | `WhateverXe/kern_xe_bridge.hpp` gated by `-wexbridge`; compiles into kext; emits only IORegistry root keys; default boot unchanged |
| Media bitstream metadata | implemented, compiled, unit, integration (CPU) | real H.264 High/HEVC Main10/VP9/AV1 fixtures parsed through vendored parsers |
| XeGfx video source preservation | preserved, hashes pinned; exploratory local compile only | `XeGfxAdapter/Backend/XeGfxVideo/*` + `Compatibility/Vulkan/*`; 17 video + 15 Vulkan files pinned; no adapter, build script or packaged artifact |
| Media session planning (NV12/P010, VCS/VCS2/VECS, quota) | implemented, compiled, unit | plans only; no cooperative hardware media backend |
| H.264/HEVC encode | partial | admission/plan only + preserved XeGfx `xeenc` source; hardware encoding blocked (no owner context/resource/submission/fence API; XeGfx path cannot coexist) |
| VP9/AV1 decode | partial | metadata + admission + preserved XeGfx decoders; XeGfx `xevp9dec_open` fails cleanly without `/dev/dri`; native VideoToolbox VP9 observed separately, not XeGfx |
| Cooperative owner backend (contexts/memory/submission/fences) | blocked | No owner-side contract exists yet; see `CHECKPOINT.md` and B8 |
| Display colour math | implemented, compiled, differential unit | ported math only; no display register/pipe integration; hardware display output unvalidated |
| Metal/Vulkan interop | unsupported / blocked | no Metal plugin, no Vulkan/ANV bridge, no shader translation; license and ownership barriers |
| Zero-copy planner | implemented, compiled, unit | pure verdict planner (Direct/BlitRequired/ConversionRequired/Rejected); no IOSurface handle sharing, mapping or GPU copy implemented |
| Hardware zero-copy scan-out | blocked | requires owner-side IOSurface/display integration not present in this experiment |
| Performance | not measured | deterministic simulation only; no hardware benchmark possible without backend |
| Physical kext load/boot with `-wexbridge` | blocked | requires maintainer-authorized experimental USB EFI boot; never auto-reboot/change SSD EFI |
| XeGfx coexistence while WhateverXe loaded | unsupported | `evaluateCoexistence` reports kernel-conflict; only installed-but-not-loaded is "dormant" |

## Keeps the experimental branch honest

The `research/whateverxe-xegfx-native-backend` checkpoint preserves the licensed XeGfx
video/Vulkan source subset and pins its hashes, but no cooperative backend is wired. XeGfx
kernel kexts remain dormant under WhateverXe ownership; `/dev/dri` is absent and the
unmodified Vulkan Video path cannot open a device. Native VideoToolbox VP9 P0/P2 hardware
decode on the host is Apple/XeVP9 execution, not XeGfx Vulkan execution. The priority next
step is the owner-side cooperative context/resource/submission/fence contract, not more
simulated tests or codec wrapping.

## Workspace host observations (read-only, 2026-12-22)

Read-only probe evidence collected on the development workstation boot; it is not a
physical validation of the bridge or of the target Acer unit.

Captured with `WhateverXeBridge/Tools/wexbridge-probe` and `kmutil showloaded --list-only`:

- OS: macOS 26.7.3 (25G342), `hw.model` reported as `MacBookPro16,2` (platform spoof).
- Display PCI function: `IOService:/.../IGPU@2`, vendor `0x8086`, device `0x46a3`, revision
  `0x0c`, subsystem `0x1025:0x1616`, class `0x030000` — same reported identifiers as the Acer reference.
- Accelerator: `IntelAccelerator` with `MetalPluginName = AppleIntelTGLGraphicsMTLDriver`
  and `IOGLBundleName = AppleIntelTGLGraphicsGLDriver` (WhateverXe path).
- Loaded kexts: `as.vit9696.Lilu 1.7.3`, `org.b00t0x.WhateverXe 0.9.0`,
  `org.b00t0x.AppleIntelTGLCompat 0.8.1`; no `org.watchthelight.XeGfx` loaded.
- Boot-arg flags include existing `-wex-*` experimental flags; `-wexbridge` was absent.
  `WexBridge*` root properties were absent, so the kernel hook was not exercised in this boot.
- Neither physical video decode/encode through the bridge nor display/colour integration is
  claimed from this observation. Loaded kext versions on this boot were WhateverXe 0.9.0 and
  AppleIntelTGLCompat 0.8.1; the integrated 0.9.0 branch now builds WhateverXe 0.9.0 and
  AppleIntelTGLCompat 0.8.1, matching the Acer release baseline. The preinstalled signed
  AppleIntelTGLCompat 0.8.1 lives in `/Library/Extensions` and is not an EFI kernel-add entry.
