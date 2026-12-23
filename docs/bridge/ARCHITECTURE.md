# WhateverXeBridge architecture

## Principle

WhateverXe remains the sole owner of the physical GPU (`8086:46A3` on the Acer reference).
The bridge is a cooperative, bounded planning/arbitration layer that runs beside the owner.
It never maps MMIO, never programs engines, never writes PCI configuration, never calls into
XeGfx, and never exposes an interface that lets arbitrary userspace submit hardware commands
or access physical memory. Everything is disabled unless the boot argument `-wexbridge` is
present; without it no bridge state is allocated and no registry property is written.

```
                 ┌──────────────────────────────────────────────────────┐
 userspace       │ host tools (wexbridge, wexbridge-probe, diagnose)    │  read-only / CPU only
 (diagnostic)    └──────────────────────────────────────────────────────┘
                                      │ read-only IOKit        ▲ evidence JSON
                                      ▼                        │
┌──────────────────────────────────────────────────────────────────────────────┐
│ WhateverXe.kext (owner: firmware, GGTT, engines, display, media, recovery)   │
│   kern_xe.cpp ──(only if -wexbridge)──► kern_xe_bridge.hpp                   │
│      builds DeviceInfo from IOPCIDevice config, derives capabilities,        │
│      publishes WexBridge* read-only keys on IORegistry root. No writes.      │
└──────────────────────────────────────────────────────────────────────────────┘
                                      │ includes (header-only)
┌──────────────────────────────────────────────────────────────────────────────┐
│ WhateverXeBridge/ (freestanding C++17 except host-only wrappers)             │
│  Core/WexBridgeAbi.hpp        versioned ABI structs, enums, codes            │
│  Core/WexBridgeCore.hpp       capability profile, lifecycle, resources,      │
│                               fences, submission validation, arbitration,   │
│                               timeouts/recovery, stats                      │
│  Core/WexBridgeMedia.hpp      media session admission/planning               │
│  Core/WexBridgeZeroCopy.hpp   pure surface-layout compatibility verdict      │
│  Display/WexBridgeColour.hpp  ported integer colour-stage math               │
│  XeGfxAdapter/...Adapter.hpp  audit/license/coexistence table (static)       │
│  Media/WexBridgeMediaParsers.hpp  host-only namespaced parser wrapper        │
│  Media/XeGfxParsers/*             vendored BSD-2 bitstream parsers           │
│  Media/Fixtures/*                 generated real-stream fixtures             │
│  Tools/*, Scripts/*               host tools, packaging, verification        │
└──────────────────────────────────────────────────────────────────────────────┘
```

## Core model (`Core/WexBridgeCore.hpp`)

- **Capabilities**: `deriveCapabilities(DeviceInfo, DeviceCapabilities&)` admits only audited
  Gen12 family/display/GT combinations. ADL-P (the target) and TGL/RPL-P get all six engines
  (RCS, CCS, VCS, VCS2, BCS, VECS); ADL-N/S and RPL-S get four (RCS, VCS, BCS, VECS).
  Decode codecs are H.264/HEVC/VP9/AV1; encode codecs H.264/HEVC. VP8 and AV1/VP9 encode
  are not advertised. `FeatureNeverAdvertised` (hardware submission, XeGfx kernel coexistence)
  is never set.
- **ABI 1.1**: added `OwnerCreateFlagIOSurface` and `OwnerCreateArgs::surfaceID`
  (`WexBridgeOwnerService.hpp`) plus `ResourceFlagIOSurfaceImport` (`WexBridgeAbi.hpp`). The
  create record grew from 24 to 32 bytes *inside* the argument union, which is sized by
  `OwnerSubmitArgs` (56 bytes), so `OwnerRequest` stays at 4008 bytes and the in-band limit is
  unchanged. Minor 0 requests remain accepted (`minor > AbiMinor` is the refusal), and every
  other create flag is still rejected.
- **ABI 1.0**: 20-byte `AbiHeader` (`WEBR` magic, major 1, minor 0, patch 0, header/struct
  sizes, flags, reserved) validated before negotiation. Unknown feature/engine bits in a
  request are masked to what both sides support. Mismatched major/minor/size/flags/reserved
  are refused with `AbiMismatch`.
- **Clients**: up to 8; handles encode slot index + 24-bit generation, so stale handles are
  detected after slot reuse. Each client has negotiated feature/engine masks, a byte quota
  (default 64 MiB, max 512 MiB) and a resource-count cap (24 of 64 total).
- **Resources**: buffers, surfaces, contexts, fences and media-session placeholders.
  Buffers must lie inside the abstract window `[0x100000000, +1 GiB)`; mapped ranges must not
  overlap; sizes are bounds-checked with overflow-safe arithmetic. Surfaces validate format
  (NV12, P010, BGRA8, RGB10A2), dimensions, 64-byte stride alignment, ordered non-overlapping
  planes, declared size and IOSurface provenance for tiling. Contexts carry a non-empty subset
  of the client's negotiated engines. Resources are owned by one client and cannot be used or
  released by another. Release refuses live references (`Busy`) and stale handles.
- **Fences**: monotonic 64-bit timeline per fence. Waiting registers a bounded waiter with a
  deadline; signal satisfies waiters at or below the new value. Failed/cancelled/timed-out jobs
  poison the fence (`fenceError`), fail waiters and require recovery before reuse.
- **Jobs and arbitration**: `SubmitRequest` is fixed-size with explicit structure size. The
  bridge validates context/client ownership, engine bit, source/destination kind/ownership/
  mapping/bounds/overlap, 64 KiB per-direction job cap, fence ownership/monotonicity, timeout
  bounds and queue depth (8 queued per engine, 32 live jobs). Submission stores metadata only;
  no command buffer is generated. `dispatchOne` selects one waiting job for an engine using
  round-robin over clients and FIFO within a client, records a deadline, and returns the
  validated addresses/offsets/fence value. `completeJob` retires it and signals the fence, or
  poisons the fence and enters recovery on `DeviceLost`. Only one job per engine is "running";
  running work is non-preemptive and cannot be cancelled; queued work can be cancelled.
- **Timeouts and recovery**: `tick(now)` expires waiters and running jobs whose deadline
  elapsed. Two consecutive job timeouts (or `DeviceLost`) move the bridge to `Recovering` and
  cancel waiting work. Every mutating API returns `RecoveryRequired` until `finishRecovery`.
  Success bumps `recoveryEpoch`; failure latches `Failed` (`DeviceLost` on further calls), while
  close/shutdown still release resources. Within `Recovering` or `Failed` there is no partial
  progress or hidden hardware action.
- **Limits**: all arrays are fixed-size, no heap allocation, no STL, no exceptions/RTTI. The
  same headers compile in host C++17 (with ASan/UBSan tests) and in the kext translation unit.

## Kernel integration (`WhateverXe/kern_xe_bridge.hpp`)

Included only from `WhateverXe/kern_xe.cpp`. `XE::wrapTGLAcceleratorStart` calls
`WexBridgeKernel::publishReadOnly(pci, bar0Bytes)` after recording BAR0 only when
`checkKernelArgument("-wexbridge")` is true. It runs once, reads the physical PCI config
identifiers (vendor `0` + `2`, revision `0x08`, subsystem `0x2c`), maps `XELP::Family/Display/GT`
to ABI codes, starts the owner service, and publishes scalar properties plus a fixed-layout
`WexBridgeRecord` on the IORegistry root. It publishes `WexBridgeHardwareDispatch=false`,
`WexBridgeSubmissionBackend="loopback"`, `WexBridgeTransport="iokit-userclient"` and
`WexBridgeEvidenceClass="kernel-publication"`. It performs no MMIO access, no engine
programming, no memory mapping, no recovery action and does not alter the accelerator start
result. Default boot is byte-for-byte behaviorally unchanged (the publication function is
not called).

## Owner transport (`WhateverXe/kern_xe_bridge_service.hpp`)

Registered from the same hook, and only after the contract published above was accepted; an
identity the bridge refuses never exposes a service. Two classes:

- `WexBridgeService : IOService` owns the single `OwnerService` instance (so the registry
  record and the transport always describe the same state machine), binds the loopback
  backend with `hardwareDispatch = 0`, allocates resource bytes with `IOMallocZero`, and
  serialises every contract call behind one `IOLock`.
- `WexBridgeUserClient : IOUserClient` is created per connection and overrides
  `externalMethod` directly. There is exactly one selector, one fixed-size request
  (`OwnerRequest`, 4008 bytes) in and one fixed-size response (`OwnerResponse`, 4096 bytes)
  out.

Transport rules, all fail-closed:

- Both records are `<= io_struct_inband_t` (4096 bytes), so XNU copies the argument into
  kernel memory before dispatch. `structureInputDescriptor` / `structureOutputDescriptor`
  (the out-of-line path, where the caller keeps owning the pages) are rejected outright
  rather than read, and the size must match exactly. There is no pointer, no raw address
  and no variable-length payload anywhere in the record.
- The connection's session handle is bound by the service and overwrites the request's
  `client` field, so a connection can only act on the session it opened. A second
  `OwnerOpen` on a live connection returns `kIOReturnExclusiveAccess` instead of
  orphaning the first session; a call without a session (other than `OwnerOpen`/
  `OwnerQuery`) returns `kIOReturnNotOpen`.
- One request in flight at a time. Neither record is ever built on the stack: the DEBUG
  per-function frame budget (2048 bytes) does not allow a record-sized frame, so the
  transport keeps static storage inside the service object.
- No MMIO, no register, no mapping, no engine. The transport reaches the owner state
  machine and nothing else, and the loopback backend it binds reports
  `hardwareDispatch = 0` by construction.

## Media layer (`Core/WexBridgeMedia.hpp`, `Media/…`)

- Bitstream inspection is host-only: `WexBridgeMediaParsers.hpp` includes the four vendored
  C parsers in nested namespaces and exposes bounded H.264/HEVC/VP9/AV1/IVF inspectors that
  fill `MediaStreamInfo` (dimensions, bit depth, chroma format, profile/level, keyframe flag,
  tile counts, inspected unit count). Parsers are read-only; no bytes are modified.
- `planMediaSession` requires `FeatureMediaSessionPlan`, an advertised codec/direction,
  even non-zero dimensions <= 4096, 4:2:0, 8 or 10 bits, a suitable engine in both platform
  and client masks (VCS preferred, VCS2 fallback for decode; VECS for encode), and enough
  client quota for `surfaceCount * frameBytes`. It computes aligned linear NV12/P010 layout
  (`yStride = align64(width*bpp)`, `uvOffset = align64(yStride*height)`) and never allocates
  surfaces or emits commands. `planSurfaceDesc` feeds the same validator as the core.
- There is no kernel media backend. XeGfx video uses Vulkan Video via ANV -> patched libdrm
  -> XeGfx DRM nodes, which requires XeGfx ownership. Hardware decode/encode therefore remains
  blocked. This is documented rather than simulated as success.

## Zero-copy planner (`Core/WexBridgeZeroCopy.hpp`)

Pure comparison of two validated `SurfaceDesc` values:
1. Protected content in either surface is always `Rejected` (never bridged, not even via blit).
2. External storage without IOSurface provenance in either description is `Rejected`.
3. Invalid surfaces/bounds are `Rejected` with the validation status.
4. Different format or dimensions -> `ConversionRequired`.
5. Different tiling, stride or plane offsets -> `BlitRequired`.
6. Identical geometry/tiling/layout -> `Direct` (handle sharing still requires owner binding).
The planner does not copy, map or submit anything and does not verify both descriptors name
the same allocation.

## Colour layer (`Display/WexBridgeColour.hpp`)

C++ port of XeGfx's `xefb_colour.h` integer math: float-to-fixed (`fix`), unit clamp (`unit`),
CSC coefficient/offset encoding (`cscCoeff`, `cscOffset`), 10-bit LUT sampling (`lutAt`,
`lut10`), identity matrix detection (`cscIdentity`) and `bpcLevels`, plus WEX-added
`StageMeta` validation. It is not called by the kext; wiring into WhateverXe's display
pipeline is intentionally out of scope until a hardware-qualified color-management design
exists.

## Security and safety boundaries

- The only userspace entry point is the `WexBridgeService` IOUserClient, reachable solely
  behind `-wexbridge`; it accepts fixed-size in-band records only and exposes no shared
  memory, no device node and no sysctl. Published IORegistry keys are read-only
  observations.
- Boot-arg gated; no nvram/EFI mutation; no SIP/AMFI changes; no kext loading/unloading by tools.
- Address validation is over an abstract window, not physical addresses; no physical memory
  is mapped or interpreted.
- Only bounded loops/arrays; job bytes capped at 64 KiB; parser inputs are length-bounded and
  tested with ASan/UBSan.
- License boundary prevents PolyForm/LGPL material from entering the repository; only the
  audited BSD-2 parser files and colour-math port are reused.
