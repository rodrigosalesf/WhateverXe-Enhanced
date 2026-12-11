# WhateverXe cooperation and the missing GPU-owner interface

Current work continues from `fd15841929b1c58ce0e355a778531ea2f4e81b3f` on
`codex/intel-media-bridge-owner-integration`. **No custom iHD executor is
connected.** The existing WhateverXe implementation adapts operations owned by
AppleIntel; it does not export a media context/resource/submission API to the
IntelMediaBridge service. The three-delivery roadmap remains unchanged.

## WTLIntelGfx changes the portability evidence, not the ownership contract

[WTLIntelGfx at 137618a](https://github.com/watchthelight-labs/WTLIntelGfx/tree/137618a55b8ae067b44596a7fe759c25b5f1a99b)
implements FreeBSD kernel services on XNU, then builds FreeBSD LinuxKPI and
DRM/i915 over them. `shim/` supplies newbus/PCI, VM, DMA, scheduling and devfs;
`xkpi/` supplies selected overlays; `userland/` connects libdrm and Mesa to those
DRM nodes; `kexts/` supplies its own graphical integration. Its request path
requires its own `drm_i915_private`, GEM objects, GT and submission machinery.
Starting from IOResources and disabling i915 display do not make that GT owner
cooperate with the existing AppleIntel accelerator.

The [46A3 report](https://github.com/watchthelight-labs/WTLIntelGfx/issues/3#issuecomment-6529881723)
is an HP/i7-12650H report: shim/probe/newbus steps passed, then i915 attachment
panicked; the maintainer discussed a fix and remaining firmware work. It is not
a VP9 decode result, nor an Acer qualification. WTL's current README separately
records actual GPU execution on other hardware; that result is not transferred
to 46A3 or to the WhateverXe ownership model.

| Required service | Concrete WTL/i915 implementation | Dependency still missing in the AppleIntel/WhateverXe path |
| --- | --- | --- |
| Media context | GEM/`intel_context` bound to the driver's engine and `drm_file` | A supported owner-created VDBox context with session/task lifetime |
| Validated resource import | `xg_i915_map.c`: VMA permission checks, bounds, pins and retained GEM objects | Owner-issued resources/imports with checked access, format and lifetime |
| GPU address space | i915 PPGTT/GGTT and VMA residency | Binding these resources into that same media context's address space |
| Codec submission | `intel_engine_create_kernel_request` followed by `i915_request_add` | An owner entry accepting bounded validated VP9 work and relocations |
| Completion fence | `i915_request`, `dma_fence`, syncobj and reservation objects | Completion tied to the submitted operation, not an IRQ count |
| Coherency | GEM domains, cache policy and required visibility transitions | Owner-managed CPU/GPU access transitions for imported/output buffers |
| Bounded wait and retirement | Request wait plus retained request/object/pin lifetimes | A timeout/cancel protocol that establishes when DMA access has ended |
| Reset and power | i915 GT/GuC/runtime-PM coordination | Invalidation and retirement coordinated with the existing native owner |

The reusable principles are ownership checks, retained resources until safe
retirement, bounded waits, explicit cache transitions and checking output after
completion. Copying an i915 fence, allocator or mutex adapter without its owner
would not implement the corresponding AppleIntel service. WTL's `_stop` also
refuses teardown after initialization; its DMA documentation records a physical
address/IOMMU assumption. Neither is adopted as this product's lifecycle model.

The [IrisXe decoder](https://github.com/zep245/IrisXe-macos-driver/blob/f17db822daaf4a055417e2e32a4c8c7b15f70fb6/tools/video/ixdec_vt.c)
uses FFmpeg Vulkan Video, Mesa ANV and its own NMXGPU/i915 path. It explicitly
disables default VP9 registration after a Tiger Lake video-engine hang. Its
VideoToolbox wrapper is not an iHD executor or a cooperative AppleIntel API.

The AMD comparison reaches a different boundary: VCN's native AMD owner service
already supplies video-session/buffer submission operations. The Intel code
reviewed here does not supply an equivalent exported contract. Private decoder
registration alone would not create it. Public MediaExtension is an application
integration point after correct decoded output exists; DriverKit, MacKernelSDK,
Lilu and XNU provide transport/compatibility primitives, not a ready Intel VP9
owner implementation.

The original `TGLVDEnc::convert` remains a useful ownership precedent: convert
an admitted AVC range already allocated and relocated by its owner, then
delegate finalization. It is absent from this branch and does not provide VP9
contexts/imports/submission. The existing `adlnKernelContextTrial` is restricted
to a native render context and stamp operation. Reusing its function addresses
for arbitrary media work would invent an unsupported contract.

**Concrete unblock requirement:** establish and validate a scoped AppleIntel
media-context creation/import/bind/submit/retire interface for the accepted
driver revision, with reset/power ownership intact. Only then can selected iHD
commands consume the prepared resources. Neither a new discovery-only broker
nor more parser/CDF work supplies that interface; no such substitute is added.

Per-component licensing and reference-only status are recorded in
[THIRD_PARTY_NOTICES](../THIRD_PARTY_NOTICES.md) and the dependency lock. No WTL,
IrisXe, DRM or proprietary driver code is copied into IntelMediaBridge.

## Preserved implementation baseline

Historical Phase II source baseline:
`ae26bc1aee3c27436d23c180840dbe2ce68c1e46`, developed on
`codex/intel-media-bridge-cooperative-backend`. Phase III derives from its verified
tip `e979495e7f0eefa0e46faab20f51b49d68e349b0` on
`codex/intel-media-bridge-darwin-kpi`. The historical owner audit below is retained;
new source studies and production contracts are identified separately.

### CPU KPI and owner status

The new [DarwinMediaKPI](DARWIN-MEDIA-KPI.md) is consumed by real HAL frame
allocation, quota accounting, picture resource preparation and Surface
validation. It adapts selected portable MOS/Gmm semantics and Gen12 scratch-size
algorithms. `KPI_STATUS` reports contract version 1, the execution domain, CPU
memory kind and an owner capability mask of zero. No owner endpoint has been
connected; custom `hardware-open` remains `backend_unavailable`.

The additional [VCN source study](VCN-REFERENCE-STUDY.md) found an AMD-specific
native video-owner interface plus private decoder/driver integration. Its
resource and session architecture informs separation of codec logic from the
owner; it does not establish an equivalent Intel VDBox interface. Security
weakening and privileged generic interfaces from reference experiments are not
adopted. The [FreeBSD/LinuxKPI study](LINUX-DARWIN-COMPATIBILITY.md) likewise
retains the requirement for a real native owner underneath compatibility code.

| Architecture | Phase III decision | Remaining prerequisite |
| --- | --- | --- |
| A: dext + DarwinMediaKPI + authorized backend | Implement the reusable CPU foundation and consume it in production now | Owner-issued context/resources, VM binding, validated submission, completion, coherency, bounded wait and reset/power lifecycle |
| B: A + cooperative WhateverXe component | Preserve the owner-delegation principle; no speculative companion added | A demonstrated, scoped owner service rather than inferred compatibility from symbols, IRQ routes or SDK headers |
| C: A + compatible VideoToolbox/MediaExtension decoder | Document public discovery, buffer-manager and sandbox contracts; no decoder registration | A functioning decoder and proven service access in the extension sandbox, followed by application-specific validation |

The detailed comparison is in [AMD-INTEL-COMPARISON.md](AMD-INTEL-COMPARISON.md)
and [NATIVE-INTEGRATION.md](NATIVE-INTEGRATION.md). Eleven portable suites passed
locally under ASan/UBSan (`detect_leaks=0`). See [QUALITY.md](QUALITY.md) for
Phase III macOS compilation, test and analysis outcomes tied to exact commits
and CI runs. Activated-dext/client runtime and Acer execution remain unqualified.
CPU test results establish none of the owner prerequisites above.

## Preserved conditional public route

`ClientPipeline.cpp` connects to the actual authorized DriverKit service,
opens a prepare-only VP9 session, transfers one complete compressed frame in
bounded chunks and obtains parsed picture metadata. Phase III upgrades this
service's VP9 preparation to compressed probability headers and adds separate
`prepare-av1` video transactions using the same transport. These preparation
commands remain CPU operations with zero decoded frames. `NativeVp9Decoder.cpp`
then submits an immutable copy through public CoreMedia/VideoToolbox APIs.
There is no in-process replacement for the dext in the product CLI.

The backend is explicitly named **NativeVideoToolbox**. It is a consumer of the
existing OS decoder, not an iHD/MOS implementation and not a newly registered
VideoToolbox codec. It cannot enable VP9 if the installed native stack refuses it.
This is a conditional cooperative route with real API calls, not physical proof.

The native backend observes an `IOGraphicsAccelerator2` service and takes one
property snapshot of its nearest PCI ancestor. It requires Intel/display class
and either policy device `46A3`, or policy `9A49` together with WhateverXe's
`N97PhysicalIdentity=0x46A38086` on that same node. A present conflicting,
malformed or noninteger WhateverXe report rejects even if policy is `46A3`.
This consumes the existing `adlnBootstrap` config-space report without changing
WhateverXe or adding an endpoint. Registry properties are observed OS identity,
not an independent raw-fuse/physical-device attestation. The client records the
policy ID, reported identity and source separately; no iHD capability is enabled.
It requests the accelerator's registry ID (not the PCI parent's ID), requires
hardware decoding and checks `UsingHardwareAcceleratedVideoDecoder` plus
`UsingGPURegistryID` at session creation and after each decode. Missing/ambiguous identity,
unavailable property or another GPU rejects explicitly.

VP9 configuration uses the published vpcC FullBox payload. Native allocation,
GPU mapping, scheduling, cache handling, decoder references and power stay with
the native owner. The bridge does not submit its linear pool as a pretend GPU
allocation. A real successful callback supplies the retained CVPixelBuffer.
Its NV12 format/range, dimensions, two planes, IOSurface storage, offsets and
lifetime are validated with the existing Surface implementation. The client
locks it for raw active-row export and records CRC32C. Copies exist in this
path; zero-copy is not claimed.

Flags are zero in `VTDecompressionSessionDecodeFrame`: Apple's documented
synchronous contract completes the callback before return. One pending operation
has monotonic identity, expected PTS and exactly one successful callback. Drop,
missing output, duplicate/mismatched callback, invalid layout or changed target
closes the native session, because native references may already have changed.
Syntax references commit only after successful native completion in this path.
The prepare-only VP9/AV1 CLI commits **syntax metadata** without decoding; its
responses explicitly record zero decoded frames. AV1 also queries its selected
scratch plan before commit; that plan contains no allocation, mapping or fence.

The first-frame command requires a visible P0 key frame and exact dimensions.
The native library also supports serial visible P0 references/show-existing,
but these have no physical qualification. Hidden frames and configuration
changes reject. Flush drains native work; seek recreates the native session;
EOS drains and rejects new decode until reset. No hard timeout is imposed on a
synchronous OS decoder call; a stalled native driver can block that call. There
is no new reset, forcewake, IRQ, fence-forging or cancellation implementation.

## Alternatives investigated

| Alternative | Evidence | Decision / missing dependency |
| --- | --- | --- |
| Independent PCIDriverKit owner | Apple `IOPCIDevice::Open` grants exclusive access; existing graphics owner must retain shared PCI resources | Rejected: violates cooperative ownership |
| Raw command/memory/register user client | Would expose privileged implementation without owner validation, VM binding and lifecycle | Rejected; no such interface added |
| Existing WEX GT/VCS/VECS routes | `kern_xelp_gt_resources.hpp` admits native resources from fuse masks; native route selects existing schedulers | Reuse ownership constraints only; no external context/import/submit API |
| WEX IRQ/retry | `xelpVideoIRQ`, `xelpIRQRetry`, `XELPVideoIRQ::service` deliver identities to existing native consumers | IRQ counts are not a newly submitted operation's completion |
| Surface ABI/pitch receipts | `kern_host.cpp`, `tglInstallSonomaSurfaceABI`, pitch installer/receipt adapt accepted donor consumers | Not a surface import ABI; receipt is installation state, not a GPU fence |
| Original coupled VDEnc | WEX `9092eb48...`, `kern_xe.cpp` tglVDEncEnd/installTGLVDEnc and `kern_tgl_vdenc.hpp` convert a marked AVC range already allocated/relocated by its owner, then delegate finalization | Sound owner-delegation principle, but no VP9 pipeline or external resource/session API to reuse |
| AppleIntelTGLCompat | Owner-bound display compatibility exports; no media VM, allocate/submit/fence contract | No speculative media complement added |
| Public NativeVideoToolbox | Documented hardware-required session, GPU selection and completed image callback | Implemented, conditional on actual native VP9 support; cannot supply custom iHD submission |
| Selective DarwinMediaKPI adaptation | Real CPU buffer/quota lifetimes, checked linear metadata and selected Gen12 resource-size algorithms are consumed by HAL/Surface | Implemented portable subset; no owner capability enabled and no MOS GPU callback replaced with success |
| Full iHD MOS port | Gen12 callbacks require real context, resource binding, submit, wait/signal and status resources | Still blocked on authorized Darwin owner ABI; no success-returning stubs |

The original Graphics revision `85767abf...` documents paired AVC shader/reference/
status handling and an incomplete Gen12 VPHAL path rejected before allocation.
Its packaging license does not grant rights to its Apple/Intel binary payloads;
none are imported.

## Historical Phase II Lote 6 reuse audit

Inspected CI788 `523b3fa...`, CI798 `c67b87b...`, CI810 `c508fa3...`,
CI813 `8b885de...`, CI818 `34dc7ff...`, CI820 `53aa1ed...` and available branch
heads. No later media owner submission implementation was found in the inspected
refs. The production branch remained `ae26bc1...` before work began.

788→798 develops IRQ masks and bounded resource/power observations;
798→810 improves ownership/lifecycle rollback of pitch adaptation;
810→813 preserves unmask/snapshot order, deadlines and retries per present engine;
813→818 checks the IOSurface ABI transaction and adds planar playback;
818→820 adds hardware-required VideoToolbox client work. These revisions preserve
native ownership but do not export custom iHD submission. No wholesale branch
merge or stable kext change was made. Their CI success is historical software
evidence, not a new IntelMediaBridge hardware result.

## Primary contracts

- [Hardware-required decoder selection](https://developer.apple.com/documentation/videotoolbox/kvtvideodecoderspecification_requirehardwareacceleratedvideodecoder)
- [Required decoder GPU ID](https://developer.apple.com/documentation/videotoolbox/kvtvideodecoderspecification_requireddecodergpuregistryid)
- [Observed decoder GPU ID](https://developer.apple.com/documentation/videotoolbox/kvtdecompressionpropertykey_usinggpuregistryid)
- [Synchronous decode/callback contract](https://developer.apple.com/documentation/videotoolbox/vtdecompressionsessiondecodeframe(_:samplebuffer:flags:framerefcon:infoflagsout:))
- [VP9 ISO BMFF configuration](https://www.webmproject.org/vp9/mp4/)
- [Original WEX owner adapter](https://github.com/b00t0x/WhateverXe/tree/9092eb48c4865df1136d5f472339ae5c8c735e5c)
- [Original Graphics source record](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/SOURCES.md)
