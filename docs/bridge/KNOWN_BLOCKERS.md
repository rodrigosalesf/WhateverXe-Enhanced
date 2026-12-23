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
  media context/resource/import/submission/fence API. The owner-side cooperative contract now
  exists (`WhateverXeBridge/Core/WexBridgeOwnerService.hpp`, host-tested) but is not yet bound
  to any engine, so it is still not a media backend.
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
  (alongside existing WhateverXe configuration), verify IORegistry `WexBridge*` properties
  (including `WexBridgeTransport` and `WexBridgeSubmissionBackend`), the kernel log lines,
  absence of panics/regressions, and collect probe JSON. This boot is also the first chance
  to exercise `WexBridgeService` with a real `IOConnectCallMethod`, which no host test can
  do. It is also the only place where the registration path can be observed: `init()`,
  `attach(pci)` and `registerService()` now follow the documented lifecycle, but whether
  that provider accepts the child at this point in boot, and whether the service then shows
  up where userspace looks, cannot be established on the host. Check `ioreg -l` for a
  `WexBridgeService` entry under the GPU's PCI device before expecting a connection. No
  physical evidence exists yet for `-wexbridge`. The 2026-12-22 probe evidence
  (`2026-12-22-probe-readonly-090.json`) is from a boot without it.

## B5. Metal/Vulkan interop and zero-copy execution are design-blocked

- Metal plugin/translator/ANV chain depends on XeGfx and non-compatible licenses; upstream
  KNOWN-ISSUES documents ad-hoc plugin failure under full AMFI. Bridge does not implement
  `.metallib` loading, IOSurface mapping, IOMMU/VM bindings or command submission.
- Zero-copy planner can only classify layout; actual sharing needs owner-level IOSurface
  provenance and lifetime binding that does not exist in the bridge yet.

## B6. Kernel hook publishes read-only state and now also a gated owner transport

- The hook itself performs no MMIO, has no watchdog and no hardware action, so it cannot
  drive media/rendering.
- Stage 1 added `WhateverXe/kern_xe_bridge_service.hpp`: a `WexBridgeService` IOService with
  a `WexBridgeUserClient` IOUserClient, registered only when the hook's contract is accepted
  and only behind `-wexbridge`. It accepts one fixed-size in-band request per call, refuses
  out-of-line (descriptor) arguments, and binds the loopback backend
  (`hardwareDispatch = 0`). It allocates no shared memory, maps no memory and submits
  nothing to an engine.
- Its build was verified (DEBUG/RELEASE, frame budget and unresolved-symbol checks passed),
  but runtime publication and the first real `IOConnectCallMethod` on the target with
  `-wexbridge` are unverified (B4).

## B7. No hardware performance evidence; simulation is deterministic only

- No cooperative GPU execution backend exists, so latency/throughput/frame pacing claims
  cannot be made. `wexbridge simulate` demonstrates state-machine ordering only. The native
  VideoToolbox VP9 run demonstrates the existing Apple path, not bridge performance.

## B8. Hardware-side owner interface for the cooperative backend is still missing

- Stage 1 delivered the owner contract (`WhateverXeBridge/Core/WexBridgeOwnerService.hpp`)
  and the IOUserClient transport (`WhateverXe/kern_xe_bridge_service.hpp`), both host-tested.
  What WhateverXe still does not expose is the hardware half: resource allocation/import
  bound to a GPU address space, bounded validated codec submission routed through the
  scheduler/CSB/engine paths, per-operation completion fences tied to real engine
  completion, CPU/GPU coherency transitions, bounded wait/cancel/retirement, and reset/power
  coordination for external media work. Existing `installTGLVDEnc`/CSB/IRQ helpers are
  owner-bound legacy paths, not an external media submission contract.
- **Surface import in the kernel is blocked on an ABI decision, not on code** (measured
  2026-12-23): there is no `IOSurface` API in `MacKernelSDK` or the Kernel SDK, the kext links no
  IOSurface library, and surface ids are task-scoped — an `IOSurfaceLookup(id)` from another
  task returns null both after `fork()` and from an independently spawned process. The only
  supported cross-task handoff is a Mach port, which is exactly the out-of-band capability the
  in-band-only transport refuses. Until the contract accepts a port argument (a deliberate,
  security-relevant change) the kernel transport must keep answering `NotSupported`.
- Partly changed on 2026-12-23: the same contract now executes real work on the physical GPU
  through the owner's Metal driver (`NEXUS_EXECUTION.md`, `HARDWARE_VALIDATED`), so a working
  cooperative execution path exists and is verified. What this does **not** provide is engine
  submission: no VCS/BCS/VECS command stream, no codec, no hardware completion fence from an
  Intel engine. Use of the term "hardware-side owner interface" from here on means that
  engine half only.
- Consequence: an adapter that advertises a functional XeGfx codec backend today would still
  be a simulation or an unsafe detour. Metal-assisted execution is a legitimate executor for
  bounded buffer/surface work and must not be presented as codec-engine execution. Details
  and priority order are in `CHECKPOINT.md`.
