# Checkpoint 2026-12-22 — experimental XeGfx native backend research

Branch: `research/whateverxe-xegfx-native-backend`, derived from the validated 0.9.0
bridge base `research/whateverxe-bridge-0.9.0` at
`34805abbce126573cf49e0f8968bb739a315c97e` (tag base
`v0.9.0-enhanced-acer.1`, commit `b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`).

This checkpoint preserves the license-compatible XeGfx video source subset that was
vendored during the investigation and records the concrete architectural findings,
the approaches that were rejected, and the exact resume point for the cooperative
backend. No new backend code is wired into the kext or userspace tools in this
checkpoint; no EFI, NVRAM, SIP/AMFI, system kext or system library was modified,
loaded, unloaded or installed.

## 1. What is actually implemented on this branch

### Tracked source preserved at this checkpoint

- `WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/` — vendored XeGfx v0.1.5
  `video/src/` decoder/encoder sources: `xevp9dec.{c,h}`, `xeh264dec.{c,h}`,
  `xehevcdec.{c,h}`, `xeav1dec.{c,h}`, `xevk.{c,h}`, `xeenc.{c,h}`.
- `WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/vt/` — vendored `xevt.c` and
  `xevtenc.c` (VideoToolbox private-SPI decoder/encoder registration glue).
- `WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/third_party/` — preserved
  `SOURCE.nvenc`, `LICENSE.nvenc` and `webkit-spi/CMBaseObjectSPI.h`.
- `WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/` — Khronos Vulkan-Headers
  `v1.4.328` subset (`vulkan/vulkan.h`, `vulkan_core.h`, `vk_platform.h`, and the
  `vk_video/*.h` codec headers) plus `Licenses/Khronos-LICENSE.md`.
- `WhateverXeBridge/XeGfxAdapter/Backend/XEGFX_VIDEO_ORIGIN.md` — provenance,
  per-file SHA-256 pin, license mapping and execution boundary.
- `tests/wexbridge_assets.py` — now pins every vendored video/Vulkan file hash,
  verifies the new origin/notice files and exempts only byte-identical upstream
  files from the SPDX check.
- `tests/wexbridge_adapter.cpp` and
  `WhateverXeBridge/XeGfxAdapter/WexBridgeXeGfxAdapter.hpp` — corrected the
  `kexts/XeGfxIntelFB` license classification to BSD-2/BSD-3 (blocked by display
  ownership, not by PolyForm) and marked the video code files as vendored while
  keeping their execution status blocked.

### Still not implemented on this branch

- No production or host adapter implementation connecting bridge `MediaPlan`,
  clients, resources, fences and jobs to XeGfx code.
- No build script or packaged static/dynamic backend library in the repository.
- No backend probe/selftest CLI and no package or CI evidence extension for the
  vendored backend.
- No GPU-side cooperative API: no resource import into a GPU address space, no
  engine/CSB submission, no hardware completion fence, no coherency or reset/power
  contract. (The owner contract, the IOUserClient transport and the host end-to-end
  loopback proof were added later as Stage 1; see section 6.)
- No commit of generated build artifacts (`build/` remains ignored).

### Existing 0.9.0 bridge functionality preserved

The following remains from the validated `research/whateverxe-bridge-0.9.0` base:
ABI 1.0 state machine, client/resource/quota/ownership validation, engine
arbitration, timeline fences, timeout/recovery state machine, read-only
`-wexbridge` IORegistry publication hook, XeGfx parser and colour-math reuse,
host tools (`wexbridge`, `wexbridge-probe`), candidate packaging and verification,
and all 0.9.0 driver features.

## 2. XeGfx components investigated and license decisions

Pinned upstream reference: `rodgod-rr/XeGfx-intel-drivers` tag `v0.1.5`, peeled
commit `ff43e26ab6442dd3bc33af823a4445c8b834def0`.

- XeGfx own `video/` code is BSD-2-Clause. `xeh264dec.c`, `xehevcdec.c`,
  `xeav1dec.c` and the VideoToolbox object glue include MIT-licensed picture
  management from `mickys/nvenc`; `CMBaseObjectSPI.h` is WebKit's BSD-2 header.
  All notices are preserved and the files are vendored byte-identically.
- XeGfx `kexts/XeGfxIntelFB/` is BSD-2 (with a BSD-3 backlight curve), not
  PolyForm; it remains blocked for cooperative use because it competes for
  display/framebuffer ownership and was not copied.
- PolyForm Noncommercial components are not incorporated: `plugin/`,
  `kexts/XeGfxAccel/`, `kexts/XeGfxAGDC/`, `kexts/NMIntelFB/`, and NullMoth
  libdrm/Mesa patch components.
- `translator/` is LGPL-3.0 and is not incorporated.
- XeGfx kernel i915/LinuxKPI shim, firmware blobs and DRM/Mesa/libdrm patches are
  not incorporated.
- The Khronos Vulkan headers are Apache-2.0/MIT and are vendored only as the
  compile-time compatibility subset required by the XeGfx video sources.

## 3. Architectural discoveries

### 3.1 XeGfx Vulkan Video path depends on XeGfx kernel ownership

The unmodified XeGfx video implementation executes:

`xe*dec.c` / `xeenc.c` -> Vulkan Video (`VK_KHR_video_*`) -> Mesa ANV
(`libvulkan_intel.dylib`) -> `libdrm.2.dylib` -> XeGfx DRM/i915 nodes under
`/dev/dri` -> `XeGfx.kext` (FreeBSD LinuxKPI + i915 shim).

On the Acer reference boot with WhateverXe owning `8086:46A3`:

- `XeGfx.kext`, `XeGfxAccel.kext`, `XeGfxAGDC.kext` and `XeGfxIntelFB.kext` are
  installed but not loaded; `kmutil showloaded --list-only` reports only Lilu,
  WhateverXe 0.9.0, AppleIntelTGLCompat 0.8.1 and Apple's TGL graphics stack.
- `/dev/dri` does not exist.
- Installed `/Library/GPUBundles/nvmtl-xe/` libraries match XeGfx 0.1.5 release
  hashes (`libnmxvt.dylib`, `libvulkan.dylib`, `libvulkan_intel.dylib`,
  `libdrm.2.dylib`), proving the installed artifacts are the audited release,
  but they are dormant without the XeGfx kernel/DRM stack.
- An exploratory `xevp9dec_open` probe failed cleanly with `-1` after ANV
  reported Vulkan error `-3` (`vkEnumeratePhysicalDevices` initialization
  failure). No XeGfx hardware decode or encode was executed.
- XeGfx's documented install requires a fake PCI device ID `ffff`, `xegfxboot=1`,
  replacement kexts and lowered SIP/AMFI. Loading that stack beside WhateverXe
  would violate the sole-owner invariant and the system protection constraints.

### 3.2 Real media execution observed on the host is native Apple/VideoToolbox

On the same host, the existing 0.9.0 Acer path using Apple's
`AppleIntelTGLGraphicsVADriver.bundle` (`V9`, `TGLVA`, `P`, private VA bundle)
and the published VideoToolbox API decoded real 640x360 VP9 IVFs:

- Profile 0 (8-bit NV12, `420v`): 30/30 frames matched libvpx MD5s; `hw=true`.
- Profile 2 (10-bit P010, `x420`): 30/30 frames matched libvpx MD5s; `hw=true`.

This is real hardware execution through the existing Apple/XeVP9 stack (with
the 0.9.0 `-wex-acer-vp9` / `IOGVAXDecode=2` configuration), not XeGfx Vulkan
Video. It must not be reported as XeGfx backend execution.

An IntelMediaBridge `NativeVp9Decoder::probeTarget` run succeeded on
`8086:46a3` (accelerator registry ID observed), but its `open()` with
`RequiredDecoderGPURegistryID` returned `-12906`. The default
hardware-required VideoToolbox session without the explicit required registry ID
succeeded. This means the native fallback exists, but it does not provide an
owner-issued media context/import/submission API for XeGfx or custom iHD code.

### 3.3 WhateverXe already has owner-bound media hooks, but no cooperative API

Source inspection found the following existing 0.9.0 mechanisms:

- `installTGLVDEnc` / `TGLVDEnc::convert` converts an already owner-allocated and
  relocated AVC VDEnc packet segment, then delegates finalization to Apple's
  existing path. It is a narrow legacy AVC conversion, not a general VP9/AV1/
  HEVC/H.264 submission interface and not an import/context/fence API.
- `tglHost` / CSB host-controlled submission wrappers and
  `kern_xelp_video_irq.hpp` deliver identities/IRK observations to existing
  native consumers. IRQ counts are not per-operation completion fences.
- `kern_xelp_gt_resources.hpp` admits native GT/VCS/VECS resources from fuse
  masks; it does not provision external client contexts or address-space bindings.
- The kernel bridge hook `WhateverXe/kern_xe_bridge.hpp` publishes read-only IORegistry
  properties gated by `-wexbridge`. As of Stage 1 it also registers
  `WhateverXe/kern_xe_bridge_service.hpp`, an IOUserClient transport for the owner
  contract; that transport still has no shared-memory ring, no resource import into a GPU
  address space and no GPU submission.
- `kern_xe.cpp` patches only framebuffer/user-client observation paths; there is
  no general media user client open to userspace.

### 3.4 IntelMediaBridge branches already explored the same boundary

The repository's `origin/codex/intel-media-bridge-*` branches contain a useful
portable foundation and a real bounded DriverKit transport, but not a custom GPU
executor:

- Implemented there: VP9/AV1 syntax preparation, probability/CDF state,
  `DarwinMediaKPI` CPU buffers/quotas/linear layout checks, bounded frame
  transport, and a conditional `NativeVideoToolbox` consumer.
- Explicitly missing there: all eight owner obligations for custom iHD/MOS
  execution: media context, resource import, GPU address-space binding, bounded
  codec submission, completion fence, coherency, bounded wait, and reset/power
  integration.
- A private/privileged unbounded user client or raw MMIO/physical memory/command
  interface is not an acceptable replacement.
- WTLIntelGfx (the underlying FreeBSD LinuxKPI/DRM/i915 work) and IrisXe-style
  drivers likewise require their own PCI/DRM ownership and are not a cooperative
  solution under WhateverXe.

## 4. Approaches considered

### Rejected or unsafe

1. Load `XeGfx.kext` alongside WhateverXe, or use a fake PCI ID/boot arg to make
   both attach. Rejected: two owners of the same PCI function/GGTT/engines; it
   also requires lowering SIP/AMFI and changing the boot stack.
2. Patch private Apple/XeGfx driver detours or fabricate `RequiredDecoderGPURegistryID`
   / completion callbacks to make XeGfx Vulkan open under WhateverXe. Rejected:
   no supported ownership contract, high panic/corruption risk, violates the
   no-private-detour principle.
3. Expose raw physical memory, MMIO registers or arbitrary user command buffers
   to the XeGfx userland stack. Rejected: bridge invariants require bounded,
   typed, owner-validated operations only.
4. Adopt PolyForm or LGPL XeGfx components to get a faster display/accelerator
   shortcut. Rejected: license boundary and ownership conflict.
5. Treat native VideoToolbox VP9 results or XeGfx Vulkan probe failure as proof of
   a completed cooperative backend. Rejected: neither executes through a
   cooperative WhateverXe/XeGfx interface.

### Preserved or promising

1. Keep the validated 0.9.0 bridge core and its read-only kernel publication;
   preserve the license-compatible XeGfx video/Vulkan source subset for later
   integration once an owner API exists.
2. Build the cooperative backend inside WhateverXe's ownership model first:
   define a narrow, owner-validated contract for media/GPU work, implemented by
   WhateverXe (not by loading XeGfx's kernel stack), with explicit handles/epochs,
   bounded fixed-size requests, resource import rules, owner-created engine
   contexts, validated command batches, per-operation completion fences, cache
   coherency, timeout/cancel/retirement and reset/power coordination.
3. Use XeGfx codec logic (VP9 P0/P2, AV1, HEVC, H.264; H.264/HEVC encode) on top
   of that owner contract where the code is BSD-2/MIT compatible; use the existing
   native VideoToolbox path as a clearly labelled fallback/control, not as the
   XeGfx backend.
4. Reuse selected portable IntelMediaBridge/KPI ideas only where they directly
   serve the owner contract; avoid expanding simulated tests before the owner
   interface is real.

### Exact missing interface for the next phase

To execute an actual operation through a cooperative bridge, WhateverXe must
provide a scoped owner-side service with at least:

- creation/admission of a media context bound to the owner's existing VCS/VECS
  scheduling and power lifecycle;
- allocation or import of buffers/surfaces with owner-approved pitch/tiling/access
  and lifetime, mapped into the context's GPU address space (GGTT/PPGTT or an
  owner-approved existing path);
- bounded, typed submission of validated codec work (no arbitrary command buffer
  or register exposure), internally routed through existing scheduler/CSB/engine
  paths;
- per-operation completion/fence tied to actual engine completion (not an IRQ
  counter), with timeout/cancel semantics and safe retirement of resources;
- CPU/GPU coherency transitions and readback of completed output, with physical
  validation against a reference decoder;
- reset/power/suspend notifications coordinated with WhateverXe and safe cleanup
  on client close/teardown;
- an explicit opt-in gate (existing `-wexbridge`/bridge configuration model) and
  fail-closed behavior when unavailable.

Stage 1 of that interface (contract + transport + host end-to-end proof) now exists in the
tree; the hardware-side obligations listed above — GPU address-space binding, engine
routing, real completion fences, coherency, reset/power — do not, and implementing a fake
success stub for them would not satisfy the goal.

## 5. Test, compile and execution status at this checkpoint

- Previous validated base (`research/whateverxe-bridge-0.9.0`, commit `34805ab`):
  full local suite 300 passed / 0 failed / 91 skipped; bridge selftest 68 checks /
  0 failures; CI run `51010864072` passed and its `bridge-candidate` verified with
  `verify_candidate: ok`.
- This experimental branch has no production adapter/test wiring yet. Updated
  asset provenance/lint checks are run locally at checkpoint time and recorded in
  `docs/bridge/TEST_RESULTS.md`.
- Exploratory local compile (not checked in, not CI): all vendored `video/src`
  and `video/vt` translation units compiled against the pinned Khronos
  Vulkan-Headers subset and linked in a temporary build; this proves source
  compatibility only. The in-repo shell build attempt failed at zsh argument
  expansion and produced only an empty ignored `build/xegfx-video` directory; it
  is not a successful build and no artifact is committed.
- Real hardware execution observed: only native VideoToolbox VP9 P0/P2 via the
  existing Apple/XeVP9 path (30/30 frames each, MD5 match). XeGfx Vulkan probe:
  compiled host binary failed cleanly because no `/dev/dri`/Vulkan device is
  available under WhateverXe ownership.
- Simulation: existing `wexbridge simulate` state-machine trace remains valid;
  no new simulated backend behavior was added or claimed as hardware execution.

## 6. Stage 1 delivered — owner contract, IOUserClient transport, loopback proof

Added after this checkpoint on the same branch, all gated by `-wexbridge` and all compiled
into both DEBUG and RELEASE.

**Contract — `WhateverXeBridge/Core/WexBridgeOwnerService.hpp`**

- 11 fixed-size operations (`OwnerOpen`, `OwnerQuery`, `OwnerClose`, resource create/destroy/
  map/unmap, submit, fence wait, fence signal, shutdown) over `OwnerRequest` (4008 bytes) and
  `OwnerResponse` (4096 bytes). Envelope checks magic, ABI major/minor and `structBytes`;
  anything malformed is refused before it reaches the state machine.
- Owner-side address window (`AddressWindowBase`/`AddressWindowSize`), first-fit allocation,
  per-client quota and ownership checks, all in fixed arrays with no heap, no STL, no
  exceptions.
- `OwnerBackend` vtable with `hardwareDispatch` as an explicit field. The only backend bound
  today is `loopback` (`hardwareDispatch = 0`): a bounded copy inside owner storage that
  proves submit -> fence -> readback without touching hardware.
- `OwnerMaxPayload` was reduced to 3912 bytes so that `sizeof(OwnerRequest)` stays at 4008
  and `sizeof(OwnerResponse)` at 4096. This is not cosmetic: XNU's `io_struct_inband_t` is
  4096 bytes and Apple's `IOKitLib` sends anything larger out-of-line, over pages the caller
  still owns. The larger records of the first draft would never have crossed the safe path.

**Transport — `WhateverXe/kern_xe_bridge_service.hpp`**

- `WexBridgeService : IOService` owns the single `OwnerService` (registry record and
  transport describe the same state machine), binds the loopback backend, allocates resource
  bytes with `IOMallocZero` and serialises every call behind one `IOLock`.
- `WexBridgeUserClient : IOUserClient` overrides `externalMethod` directly: one selector,
  exact-size in-band records only, `structureInputDescriptor`/`structureOutputDescriptor`
  rejected, scalars rejected. The connection's session handle overwrites `req.client`, a
  second `OwnerOpen` returns `kIOReturnExclusiveAccess`, and a session-less call other than
  `OwnerOpen`/`OwnerQuery` returns `kIOReturnNotOpen`.
- Registered from `publishReadOnly()` only after the contract was accepted, so a refused
  identity never exposes a service. `WexBridgeTransport="iokit-userclient"` and
  `WexBridgeSubmissionBackend="loopback"` are published at that point; `WexBridgeHardwareDispatch`
  stays `false`.
- Lifecycle follows the IOKit contract instead of assuming it: `init()` and `attach(pci)`
  before `registerService()`, each connection attached and started before it is handed back,
  and every refusal path detaching before releasing. Without `init()`/`attach()` the service
  is not in the service plane at all, so no `IOServiceMatching` could ever reach it; the
  source lint now enforces both steps and the user client's `attach`/`start`.
- Neither record is ever built on the stack: the DEBUG frame budget is 2048 bytes per
  function, so the records live in static storage inside the service object. Observed frames:
  `ownerHandle` 424, `callOwner` 168, `publishReadOnly` 344.

**Proof — `tests/wexbridge_owner_service.cpp` and `wexbridge e2e`**

- Host test under ASan/UBSan: record layout, ABI refusals, disabled-service refusal, full
  submit -> fence -> readback loop, a full-payload round trip of `OwnerMaxPayload` bytes,
  ownership/bounds refusals and storage bounds.
- `build/tools/wexbridge e2e` emits deterministic JSON with `"result": "pass"`,
  `backend: loopback`, `hardwareDispatch: 0` and no hardware-submission feature bit.
- CI runs `wexbridge_owner_service` in the required test list and runs `wexbridge e2e`,
  failing the job if the JSON result is not `pass`.

**What Stage 1 does not do**: no MMIO, no register access, no mapping, no engine, no codec,
no device node. It proves the contract and the transport; hardware evidence is still
pending.

## 7. Exact resume point and priority next steps

Resume from the checkpoint commit after this document on
`research/whateverxe-xegfx-native-backend`. Do not load XeGfx, do not modify
EFI/NVRAM/SIP/AMFI, and do not treat the native VideoToolbox path as the XeGfx
backend.

Priority order for the next session (cooperative backend first, codecs/tools
secondary):

1. **Physical validation of Stage 1 on an experimental USB EFI** (maintainer step):
   boot with `-wexbridge`, confirm `WexBridgeTransport`/`WexBridgeSubmissionBackend` in
   `wexbridge-probe` output, and make the first real `IOConnectCallMethod` against
   `WexBridgeService`. Expected: `WexBridgeState=active`, `WexBridgeHardwareDispatch=false`,
   no panic, no change to display/accel.
2. **Find and bind to an existing safe owner primitive** for a first real
   operation. Prefer an already-owned engine/CSB path and an owner-approved
   buffer/surface from WhateverXe's existing memory/display infrastructure.
   Validate one small concrete operation end to end (submission -> completion ->
   readback) before adding codecs. Keep all new behavior gated and fail-closed.
3. **Stage 2: a bounded userspace surface** (`/dev/dri` node + validated DRM ioctl
   subset) sized for out-of-line arguments, which the current in-band contract refuses by
   design. Do not expose unrestricted memory/MMIO.
4. **Connect XeGfx media codec logic to that owner interface** incrementally:
   first VP9 P0/P2 decode path or a simpler validated engine operation, then
   H.264/HEVC encode, AV1/HEVC decode. Keep codec parsers/state within the
   existing license-compatible subset and add real fixtures/reference hashes.
5. **Add only essential integration tests and a real backend probe** (capability
   probe must fail closed without owner service; asset/hash/license checks remain
   required). Avoid expanding simulated tests ahead of real hardware evidence.
6. **Physical validation of submission/completion/fence/output** remains a manual
   maintainer step on an experimental USB EFI with authorization; record honestly whether
   evidence is native VideoToolbox or successful XeGfx/cooperative execution.

Immediate non-goals until the owner interface runs on hardware: packaging XeGfx binaries,
registering XeGfx VideoToolbox decoders system-wide, adding Metal/Vulkan interop,
or claiming performance numbers from simulation.

## 8. NEXUS First Light — cooperative execution on the reference GPU (2026-12-23)

The bridge stopped being transport-only: a deterministic operation originated by the owner
contract executed on the physical Intel Xe-LP GPU of the reference machine and was verified
against an independent CPU reference. Full record in `NEXUS_EXECUTION.md`.

- **Route**: `OwnerBackend` bound to `metal-compute` instead of `loopback`. The contract,
  admission, fences, address window and quota are unchanged code; only `execute` differs.
- **Evidence**: 20 dispatches, 1 187 840 bytes transformed, **0 mismatches**, a deliberately
  wrong expectation rejected 4096/4096, exact reproduction on a repeated stage, 0 owner bytes
  live after close, 0 timeouts. The Metal device's registry ID equals the entry ID of Apple's
  `IGPU@2/IntelAccelerator`, so the work ran on the object the desktop uses.
- **Honesty boundary**: `hardwareDispatch` remains 0. The Apple driver dispatched; this
  bridge submits no VCS/BCS/VECS command stream, so no engine, codec or zero-copy claim
  follows from this result.
- **Not done here**: the boot-time half of Stage 1 (service registration and a first
  `IOConnectCallMethod`) still needs the physical boot recorded in B4, and the engine path
  remains blocked on an authorized owner interface.

ABI 1.1 followed: a producer `IOSurface` can be imported as an owner resource
(`OwnerCreateFlagIOSurface`), so the surface is addressed, quota-accounted, submitted into and
released by the session instead of existing beside it. The create record grew inside the
argument union, so `OwnerRequest` is still 4008 bytes. The kernel transport binds a backend
without an import hook and answers `NotSupported` there until in-kernel `IOSurface` lookup is
implemented and tested on hardware.

Transport hardening in the same change: `newUserClient` now requires administrator privilege
before it will hand out a connection, so the contract is not reachable by an unprivileged
task that merely finds the service.
