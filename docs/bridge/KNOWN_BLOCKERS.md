# Known blockers

## B1. XeGfx cannot coexist with WhateverXe at kernel level (hard architectural blocker)

- Evidence: XeGfx v0.1.5 `README.md`/`docs/INSTALL.md` require a fake PCI device ID `ffff`
  and `xegfxboot=1`, plus replacing kexts and lowering SIP/AMFI. `XeGfx.kext` embeds Linux
  i915/LinuxKPI and takes the PCI function, GGTT, engine submission and display state.
- Consequence: no in-kernel call into XeGfx, no shared hardware queue, no XeGfx media backend
  can be attached while WhateverXe owns `8086:46A3`. `evaluateCoexistence` reports
  `KernelConflict` when both are loaded; only installed-but-dormant is safe.
- What would change it: a clean-room submission/media interface implemented inside
  WhateverXe itself (not XeGfx), with its own hardware validation and recovery design.

## B2. No cooperative owner media backend (blocks real XeGfx decode/encode)

- Bridge has parser + admission planner only. The license-compatible XeGfx video source
  subset is now preserved and hash-pinned on `research/whateverxe-xegfx-native-backend`
  (exploratory compile only, no checked-in build/adapter). XeGfx `video/` remains a userspace
  VideoToolbox library over Vulkan Video -> ANV (`libvulkan_intel.dylib`) -> `libdrm.2.dylib`
  -> XeGfx DRM/i915 nodes under `/dev/dri` -> `XeGfx.kext`.
- On the target boot with WhateverXe owning `8086:46A3`, XeGfx kexts are installed but dormant
  and `/dev/dri` is absent; an exploratory `xevp9dec_open` fails cleanly (`-1`, Vulkan error
  `-3`). WhateverXe's existing media engines are owner-bound Apple paths and do not expose a
  media context/resource/import/submission/fence API. The owner-side cooperative contract in
  `CHECKPOINT.md` is the missing prerequisite.
- Native VideoToolbox VP9 P0/P2 works on the host through Apple's XeVP9/VA stack (30/30
  MD5-matched frames, `hw=true`), but it is not XeGfx execution and does not unlock a custom
  XeGfx or iHD executor.
- Therefore "H.264/HEVC encoding support" remains limited to admission metadata. No cooperative
  bitstream is produced, no bridge hardware session is created, no throughput is claimed.

## B3. License and ownership boundaries for XeGfx userland/Metal/display components

- PolyForm Noncommercial 1.0.0: `plugin/`, `kexts/XeGfxAccel/`, `kexts/XeGfxAGDC/`,
  `kexts/NMIntelFB/`, NullMoth libdrm/Mesa patches, NullMoth dma-buf files. Incompatible with
  this BSD-3 repo; not incorporated.
- `kexts/XeGfxIntelFB/` is BSD-2-Clause (with a BSD-3 backlight curve), not PolyForm, but is
  still blocked for cooperative use because it competes for display/framebuffer ownership; it
  was not copied.
- LGPL-3.0: `translator/`. Not incorporated.
- Intel firmware blobs: not redistributed here.
- XeGfx `video/src`, `video/vt` and third-party notices are BSD-2/MIT/WebKit-BSD and were
  vendored only as source for the experimental backend; their execution remains blocked by
  ownership/DRM dependency, not by license.

## B4. Physical validation requires maintainer action (not performed)

- Building/loading a new kext into the live system, modifying SSD EFI, writing NVRAM
  (`boot-args`), lowering SIP/AMFI, or rebooting are explicitly out of bounds for this work.
- To test the kernel hook: boot an experimental USB EFI with `-wexbridge` added to boot-args
  (alongside existing WhateverXe configuration), verify IORegistry `WexBridge*` properties,
  kernel log line, absence of panics/regressions, and collect probe JSON. No physical evidence
  exists yet for `-wexbridge`. The 2026-12-22 probe evidence (`2026-12-22-probe-readonly-090.json`) is from a boot without it.

## B5. Metal/Vulkan interop and zero-copy execution are design-blocked

- Metal plugin/translator/ANV chain depends on XeGfx and non-compatible licenses; upstream
  KNOWN-ISSUES documents ad-hoc plugin failure under full AMFI. Bridge does not implement
  `.metallib` loading, IOSurface mapping, IOMMU/VM bindings or command submission.
- Zero-copy planner can only classify layout; actual sharing needs owner-level IOSurface
  provenance and lifetime binding that does not exist in the bridge yet.

## B6. Kernel hook is a read-only publication only

- It does not allocate a user client, does not open a control path for userspace, and has no
  watchdog or hardware action. It cannot be used to drive media/rendering. Its build was
  verified (DEBUG/RELEASE, unresolved-symbol checks passed), but runtime publication on the
  target with `-wexbridge` is unverified (B4).

## B7. No hardware performance evidence; simulation is deterministic only

- No cooperative GPU execution backend exists, so latency/throughput/frame pacing claims
  cannot be made. `wexbridge simulate` demonstrates state-machine ordering only. The native
  VideoToolbox VP9 run demonstrates the existing Apple path, not bridge performance.

## B8. Exact missing owner interface for the cooperative backend

- WhateverXe exposes no owner-side API for: media context creation, resource allocation/import
  and GPU address-space binding, bounded validated codec submission, per-operation completion
  fences, CPU/GPU coherency transitions, bounded wait/cancel/retirement, or reset/power
  coordination for external media work. Existing `installTGLVDEnc`/CSB/IRQ helpers are
  owner-bound legacy paths, not an external media submission contract.
- Consequence: any adapter that advertises a functional XeGfx backend today would be a
  simulation or an unsafe detour. The next implementation phase must define and validate this
  owner contract before connecting XeGfx codec logic. Details and priority order are in
  `CHECKPOINT.md`.
