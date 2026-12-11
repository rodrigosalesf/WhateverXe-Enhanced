# Architecture and the GPU owner boundary

## Phase III composition and preserved backend boundary

Phase III continues the verified Phase II revision
`e979495e7f0eefa0e46faab20f51b49d68e349b0` on
`codex/intel-media-bridge-darwin-kpi`. It adds the production
[DarwinMediaKPI](DARWIN-MEDIA-KPI.md), VP9 compressed-header processing and AV1
video syntax state to the existing service, transport, Core and Surface modules.
The eleven portable suites passed locally with ASan/UBSan and leak detection
disabled for the executor limitation. [QUALITY.md](QUALITY.md) records Phase III
macOS build, test and analysis outcomes against their exact source commits and
CI runs. Activated-dext/client runtime and Acer execution remain unqualified;
Phase II CI success is historical evidence.

Phase II supplied the preserved **conditional NativeVideoToolbox consumer**.
The custom iHD/MOS backend remains blocked. NativeVideoToolbox asks the
existing macOS media stack to decode a complete VP9 sample. It does not import
our iHD probability plan into Apple's decoder and cannot enable an unsupported
codec. No physical decode has been qualified. See
[the evaluated alternatives](COOPERATIVE-BACKEND.md).

The shared preparation path is implemented as follows:

1. The signed client connects to the non-PCI `IOUserResources` DriverKit service.
   Each connection has its own bounded `Service` and session namespace.
2. A prepare-only VP9 or AV1 session receives a complete frame through contiguous 2 KiB
   chunks: 32 MiB/frame, 64 MiB/client and 128 MiB/process in-flight quotas.
   DarwinMediaKPI owns the CPU allocation and atomic reservations; failed
   reservations/allocation roll back, and teardown releases both quotas once.
   Exact sizes, version, reserved fields, handles, epochs and transaction IDs
   are checked. No caller pointers or executable command buffers cross this ABI.
3. `Vp9Frontend::prepareCompressed` parses the existing picture state plus
   compressed probability-header updates. `Av1Frontend::prepare` shares the
   still parser and prepares video references, IDs, order hints, inherited
   parameters, grain reuse and CDF dependencies. Their reference slots contain
   syntax metadata; pixels and post-tile entropy state remain unavailable.
4. The service consumes selected iHD Gen12 sizing algorithms through KPI:
   eleven VP9 scratch requirements, or AV1 segment-ID/temporal-MV requirements.
   `RESOURCE_PLAN` exposes the matching pending transaction's sizes. No scratch
   resource is allocated or mapped into a GPU. A known key-frame VP9 context
   can be queried before tile decoding; inter/show-existing contexts reject.
5. Explicit syntax commit advances metadata and releases the transported frame,
   plan and exported probability context. Cancel, flush and teardown also release
   their resources. No syntax transition is represented as GPU completion.

`prepare-vp9` and `prepare-av1` use this real dext path and report zero decoded
frames. The AV1 command queries its resource plan before committing syntax.
`kpi-status` queries the actual service's compiled domain and missing owner
capabilities; it is not a hardware detector. The explicit `decode-vp9` path
continues after VP9 preparation:

1. The client calls `NativeVp9Decoder` on
   macOS. It requires the target accelerator's observed IORegistry identity,
   `RequireHardwareAcceleratedVideoDecoder` and `RequiredDecoderGPURegistryID`.
   Actual decoder properties must confirm the requested GPU and hardware mode.
2. CoreMedia owns an immutable copy; that same snapshot is parsed independently
   and passed to VideoToolbox. Synchronous callback completion validates status,
   timestamps, dimensions, range and the actual IOSurface-backed pixel buffer.
3. The completed native output is retained through `IntelMediaSurface`, read
   under the CoreVideo lock, and exported with active-row CRC32C. No global
   IOSurface-ID lookup, fake GPU mapping, fabricated callback or software decoder
   is used. Physical engine evidence and independent output comparison remain
   separate qualification gates.

The dext has an implemented production role in this path: receiving full frames
and preparing their state. It does not own the native GPU context, execute VideoToolbox, or attest
that a client actually submitted its result. The native executor's separate
parser closes the input snapshot boundary; it is not a privilege boundary around
VideoToolbox. DriverKit authorization remains enforced by the OS.

## Resource and lifecycle limits

The native decoder initially supports serial visible VP9 P0 8-bit frames at a
fixed size/range/colorspace, with `show_existing_frame` handled by the native
stack after checked reference admission. The CLI first-frame operation accepts
only one visible key frame. Hidden frames are rejected; format changes require
reopening. `flush` drains, `seek` recreates the session, and EOS drains then closes
admission. A native failure cancels the candidate and invalidates that session.
No hard timeout, asynchronous cancellation or owner reset API is implemented.

Eight exported `NativeVp9Frame` leases / 256 MiB are allowed per decoder object,
including across reopen. This is not a total GPU-memory cap: native decoder
internals and independent CVPixelBuffer/ReadLock retains are outside the count.
The CLI exports serially. Callers serialize each decoder and preserve buffer
lifetime until consumers finish. No zero-copy or sustained-memory claim is made.

## Custom iHD submission remains blocked

Intel iHD invokes MOS for GPU contexts, resources, synchronization and submission.
GmmLib describes layouts; it does not provide VM binding, scheduling, power or
completion. See exact source revisions in [INTEL-SOURCE-MAP.md](INTEL-SOURCE-MAP.md).
KPI's original linear descriptor adapter now serves the existing Surface
validator, but it supplies no GMM tiled/CCS allocation or owner import. The
[selective MOS/Gmm inventory](MOS-GMMLIB-INTEGRATION.md) records those distinctions.

Apple documents that
[`IOPCIDevice::Open`](https://developer.apple.com/documentation/pcidriverkit/iopcidevice/open)
grants exclusive access. A second independent PCI owner is not compatible with
preserving the existing graphics owner. The inspected WhateverXe hooks convert
already-owned AVC work or service existing IRQ/recovery paths; they do not
export the following missing cooperative contracts:

| Contract | Required behavior for our own iHD workload |
| --- | --- |
| Context/VM and admission | Owner-issued media context, physical engine availability and isolated mappings |
| Resource import | Owner-approved tiling, compression, offsets, allocation and coherency |
| Submission | Internally validated codec-specific batches through the original scheduler |
| Completion | Per-operation terminal status and owner-issued fence, distinct from IRQ counts |
| Recovery and power | Cancellation/reset/suspend within the owner's existing lifecycle |
| Physical qualification | Correlated submission, engine observation, completion and correct output |

KPI contract version 1 reports all eight owner capability bits missing and
returns `OwnerUnavailable` for owner-dependent requests. The target IDs identify
the configured 8086:46A3 scope, not an observed accelerator. No capability is
enabled by successful NativeVideoToolbox work.

No speculative companion kext, privileged memory/register interface, alternate
PCI ownership or protection bypass was added. The old dext `hardware-open` and
`require-hardware` path still returns `backend_unavailable` for custom submission.

## Framework separation and application scope

Core, CPU KPI and bounded HAL service are included in the macOS and DriverKit
build targets. The dext identifies `DriverKitProcess` through `IMB_DRIVERKIT`;
the application identifies `UserProcess`. No kernel version of this KPI exists.
DriverKit's serial queue owns session access; atomic quotas coordinate capacity
across clients and are neither DMA barriers nor GPU fences. NativeVideoToolbox,
SurfaceDarwin and DarwinClient compile only for macOS and link public frameworks;
they are not linked into the DriverKit target. The host uses SystemExtensions
for legitimate activation/deactivation. Native output does not register a new
system decoder or integrate browsers/MediaExtension. Architecture A supplies the
implemented portable foundation; B awaits owner services, while C awaits a real
decoder and an authorized sandbox-compatible service route. The
[AMD comparison](AMD-INTEL-COMPARISON.md),
[Linux/FreeBSD/Darwin matrix](LINUX-DARWIN-COMPATIBILITY.md) and
[native integration study](NATIVE-INTEGRATION.md) explain that decision.
