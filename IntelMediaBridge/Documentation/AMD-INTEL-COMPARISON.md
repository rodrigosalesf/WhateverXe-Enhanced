# AMD VCN versus Intel VDBox: architecture decision

Decision date: 2026-12-11. Target: Alder Lake-P / Xe-LP, configured target identity
`8086:46A3`. This decision extends the Phase II owner audit with the new AMD and
FreeBSD references. It does not reclassify the existing NativeVideoToolbox
consumer as an iHD backend.

## Comparable responsibilities, different implementations

| Responsibility | AMD reference at `79432116c978...` | Intel / Darwin consequence |
| --- | --- | --- |
| Codec preparation | Dedicated AV1/VP9 parsers, separate codec executors and framework wrappers | Reuse IntelMediaCore; add missing portable syntax/state without rebuilding the transport or player |
| Physical engine | AMD VCN and its firmware-message model | Intel Gen12 HCP/AVP, auxiliary buffers and MOS resource dependencies are different; no AMD message or register is reusable |
| Native owner cooperation | Concrete private AMD video-driver context, buffer, submit and query functions | No corresponding authorized Intel context/import/submit/fence service is identified in the inspected WhateverXe/AppleIntelTGLCompat paths |
| VP9 compressed state | AMD firmware/session behavior owns parts of probability processing | iHD's host planning and Intel probability buffers require their own contracts; AMD firmware behavior is not an Intel implementation |
| AV1 grain | AMD-specific driver/firmware path handles the accepted decode workload | The pinned Gen12 iHD path has distinct grain kernel stages and Full-Feature/Free-Kernel restrictions; parsing grain parameters does not replace them |
| Memory description | AMD-specific accepted pitches, DPB and output pool constraints | GmmLib describes Intel layouts; neither an NV12 IOSurface nor a calculated byte size proves GTT binding, tiling, compression or coherency |
| References | Actual retained decoded pictures are checked separately from parser state | Syntax commit remains distinct from pixel completion and backend reference ownership |
| Completion | AMD command status plus returned image | Intel requires an owner-issued operation result, matching identity/generation and independently correct output |
| Sleep/reset | AMD session rebuild policy with documented blocking-call limitations | Need explicit Intel owner invalidation/recovery; do not inherit AMD-specific sleep heuristics or assume an expired timeout canceled DMA |
| Application discovery | Private VideoToolbox plug-in interfaces in the reference | Public MediaExtension is an opt-in route with separate sandbox and pixel-buffer contracts |
| Distribution | Reference installation/loader paths depend on private integration and altered protections | Excluded. IntelMediaBridge remains signed, provisioned SystemExtensions/DriverKit when permissions become available, currently SDK_ONLY |
| Reported physical evidence | Authors/user reports for selected Navi 21 configurations | No IntelMediaBridge physical frame on the Acer; no throughput/energy inference from AMD figures |

AMD file-level observations and license boundaries are recorded in
[VCN-REFERENCE-STUDY.md](VCN-REFERENCE-STUDY.md). Intel references remain pinned
in [INTEL-SOURCE-MAP.md](INTEL-SOURCE-MAP.md), especially media-driver
[`1b5e6626308a50878b2cd593f7fddc63902597bd`](https://github.com/intel/media-driver/tree/1b5e6626308a50878b2cd593f7fddc63902597bd)
and GmmLib
[`733c91a19baa65c40f4b1cf95a3991cc8c84d866`](https://github.com/intel/gmmlib/tree/733c91a19baa65c40f4b1cf95a3991cc8c84d866).

## A, B and C

The alternatives are not mutually exclusive layers. An eventual MediaExtension
front end still needs a decoder executor; a WhateverXe companion still needs a
defined owner service. Adding a wrapper to either cannot supply the missing
execution interface.

| Criterion | A: dext + DarwinMediaKPI + authorized backend | B: A + cooperative WhateverXe component | C: A + native decoder / MediaExtension integration |
| --- | --- | --- | --- |
| Present technical viability | Portable resource and planning contracts are implementable now; NativeVideoToolbox remains a separate conditional reference backend | Requires a demonstrated owner API; no implementation may be inferred from existing hooks | Public registration mechanism exists; a real new decoder and permitted sandbox transport are still absent |
| Security and trust | Bounded caller admission, opaque resources and explicit backend identity | Must preserve the current owner, validate requests and hold no generic register/memory/command door | Factory must refuse unsupported formats; sandbox/entitlement policy must permit every operation |
| Resources | Host buffers and image leases keep their distinct meanings; GPU allocation remains owner work | Owner must issue mappings, references and completion tokens under its existing scheduler | Output must satisfy `MEVideoDecoderPixelBufferManager`; arbitrary privately allocated output is insufficient |
| Dependencies | Existing Core/HAL/Surface and selective MOS-compatible calculations | Exact authorized kernel/owner interface and lifecycle compatibility | Public MediaExtension entitlement, provisioning, enabled extension, application opt-in, usable executor |
| Stability | Small reusable layer; explicit unavailable status before execution | Kernel mistakes could affect all graphics; demands proven suspend/reset/teardown semantics | Process isolation helps, but queue/reentrancy/format changes and sandbox constraints remain |
| Maintenance | Pinned source subset and differential/oracle validation | Every supported owner revision needs contract validation | Public APIs reduce private ABI dependence; each consuming application still needs verification |
| Application reach | Explicit signed client path today | Same client path until a higher-level integration exists | Potential for opted-in professional applications; browsers are not promised |
| New physical acceleration | Possible only once the authorized iHD backend exists | Potentially supplies the missing bridge, but no such service is demonstrated | Exposes real decoder output to consumers; cannot create a VDBox execution route on its own |

The public framework constraints come from
[MEVideoDecoder](https://developer.apple.com/documentation/mediaextension/mevideodecoder),
[pixel-buffer management](https://developer.apple.com/documentation/mediaextension/mevideodecoderpixelbuffermanager)
and [professional decoder registration](https://developer.apple.com/documentation/videotoolbox/vtregisterprofessionalvideoworkflowvideodecoders()).
The exclusive PCI boundary remains the documented
[PCIDriverKit Open contract](https://developer.apple.com/documentation/pcidriverkit/iopcidevice/open).

## Selected implementation boundary

**Implement the reusable portion of A now.** DarwinMediaKPI is a production
dependency of existing frame preparation/resource handling, with real bounded
CPU allocation, quota accounting, checked layout arithmetic and selective Intel
scratch-resource planning. These operations can be completed and validated
without claiming GPU ownership. Their exact source/API/test coverage belongs to
[DARWIN-MEDIA-KPI.md](DARWIN-MEDIA-KPI.md) and
[MOS-GMMLIB-INTEGRATION.md](MOS-GMMLIB-INTEGRATION.md).

Keep the dext's existing product role: authorized clients send bounded complete
frames, and the service maintains per-client transactions, session state and
preparation. Resource plans accompany this work. The dext does not become a
redundant wrapper around a client-side VideoToolbox call, nor does it impersonate
a kernel graphics owner.

**B remains blocked on a concrete service.** A legitimate implementation needs:

1. An owner-issued media context with target identity, supported codecs and a
   reset/suspend generation.
2. Owner-validated resource allocation/import, addressing, layout, compression
   and CPU/GPU access transitions.
3. A bounded codec-specific operation through the existing scheduler.
4. Operation-specific completion/error reporting and safe retention through
   timeout, cancellation, reset and teardown.
5. A way to export the completed surface while preserving its access rights
   and lifetime.

These are related requirements, not independent success flags that a caller can
set to make the backend available. `TGLVDEnc::convert` remains an example of
delegation within an already-owned AVC operation; it is not the missing external
VP9/AV1 service. The Phase II audit in
[COOPERATIVE-BACKEND.md](COOPERATIVE-BACKEND.md) is retained as the baseline.

**C is a later consumer of a real executor.** No VP9/AV1 decoder is registered
while only preparation is implemented. A wrapper that re-enters
NativeVideoToolbox for the same codec risks recursive selection and still adds
no iHD capability. Public MediaExtension sandbox behavior must be demonstrated
for the chosen authorized transport before adopting that route. See
[NATIVE-INTEGRATION.md](NATIVE-INTEGRATION.md).

## Acceptance consequence

The portable work can be classified as implemented, compiled and software
validated only to the extent shown by the actual revision's tests. Architecture
A's custom iHD execution, B's owner service and C's registered decoder remain
separate blocked/not-implemented capabilities. Neither AMD reports, Intel source
capability bits, GmmLib arithmetic, IOSurface allocation nor successful CI closes
the physical gate.

The first accepted physical milestone still requires a correlated submitted
operation, its real completion, the target accelerator identity and correct
pixels compared with an independent decoder. H.264/HEVC, framebuffer, sleep/wake
and sustained sessions then need their own Acer observations. No alternate PCI
driver, graphics-kext replacement, EFI edit, protection change or encoder patch
is part of this decision.
