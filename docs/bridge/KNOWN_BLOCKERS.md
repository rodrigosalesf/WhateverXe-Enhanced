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

## B2. No kernel media backend (blocks real H.264/HEVC encode & VP9/AV1 decode)

- Bridge has parser + admission planner only. XeGfx `video/` is a userspace VideoToolbox
  library over Vulkan Video -> ANV -> patched libdrm -> XeGfx DRM nodes; it cannot run without
  XeGfx. WhateverXe's existing media engines are owned by WhateverXe and were not exposed
  through a new command interface in this experiment.
- Therefore "H.264/HEVC encoding support" is limited to admission metadata. No bitstream is
  produced, no hardware session is created, no throughput is claimed.

## B3. License blockers for XeGfx userland/Metal/display components

- PolyForm Noncommercial 1.0.0: `plugin/`, `kexts/XeGfxAccel/`, `kexts/XeGfxAGDC/`,
  `kexts/NMIntelFB/`, `kexts/XeGfxIntelFB/` (except BSD-2 colour math), NullMoth libdrm/Mesa
  patches, NullMoth dma-buf files. Incompatible with this BSD-3 repo.
- LGPL-3.0: `translator/`. Not incorporated.
- Intel firmware blobs: not redistributed here.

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

- No GPU execution backend exists, so latency/throughput/frame pacing claims cannot be made.
  `wexbridge simulate` demonstrates state-machine ordering only.
