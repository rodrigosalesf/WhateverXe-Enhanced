# Implementation and evidence status

## Current delivery — 0.3.1

Continues exactly from `fd15841929b1c58ce0e355a778531ea2f4e81b3f`, isolated on
`codex/intel-media-bridge-owner-integration`. The baseline
[CI 48725540689](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48725540689)
was verified successful at `246aea1691907cfdbc72553f5fcdc58663d7d94e`; the next
baseline commit changes only the roadmap. Historical results below remain tied
to their own sources.

| Roadmap delivery | Current result |
| --- | --- |
| Connect WhateverXe + IntelMediaBridge to the GPU owner | Still blocked for media execution. The native diagnostic now consumes WhateverXe's existing physical-identity report on the actual accelerator's PCI ancestor, including donor policy 9A49; this does not create a context or execute an owner-managed media operation. |
| Decode a real iHD VP9 P0/NV12 frame | Not achieved. No owner context/import/bind/submit/retire interface, activated dext or physical Acer result is available. |
| Expand codecs, performance and applications | Held behind the first-frame prerequisite; no unrelated AV1/CDF/player work added. |

Concrete changes are the identity correction, post-operation identity recheck,
proper 0.3.1/build-4 bundle versions and legitimate local provisioning/signing
of the existing products. The signer checks the complete bundle inventory and
profiles, signs inside out and records success only after signature/hash checks.
No certificate, profile, signed artifact, activation or notarization is fabricated.

WTLIntelGfx, IrisXe, i915/LinuxKPI, original TGLVDEnc and AMD VCN were traced to
their actual owners. WTL/IrisXe require their own i915/GEM/GT; AMD exposes an
AMD-specific video interface; TGLVDEnc adapts an already-owned AVC operation.
None supplies the missing AppleIntel cooperative service. The eight obligations
and concrete unblock requirement are in [COOPERATIVE-BACKEND.md](COOPERATIVE-BACKEND.md).

All existing tests remain. New tests cover the real CF property parser and
signing preflight/orchestration with modeled Apple signing commands. Local
portable CTest passed 12/12 with GCC/ASan/UBSan (`detect_leaks=0`); native tests
and build artifacts require their own exact-revision CI. Neither test category
qualifies activation or physical decoding. See [QUALITY.md](QUALITY.md) and
[SIGNING-DISTRIBUTION.md](SIGNING-DISTRIBUTION.md).

## Historical Phase III — 0.3.0 SDK and software qualification

Phase III continues exactly from
`e979495e7f0eefa0e46faab20f51b49d68e349b0` on
`codex/intel-media-bridge-cooperative-backend`. The branch was checked before
editing; no later Phase II commit was present. Its
[CI 48720067578](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48720067578)
was successful. The new work is isolated on
`codex/intel-media-bridge-darwin-kpi`; main, EFI and the stable graphical owner
are not changed.

Implementation **`b75946e88f9a4656c7ec600090b886a40cc44e03`** passed
[CI 48724390097](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097)
on 2026-12-11. Portable, Darwin Debug and Darwin Release jobs all completed
successfully. This result belongs to that exact implementation; later commits
retain their own workflow identity.

**DarwinMediaKPI now executes production CPU resource and codec preparation.
No custom iHD GPU backend or physical VP9/AV1 frame on the Acer is available.**
The native VideoToolbox reference route remains separate. Its preexisting
conditional behavior is not attributed to the new compatibility layer.

| Deliverable | Current classification | Observed software scope | Remaining gate |
| --- | --- | --- | --- |
| DarwinMediaKPI CPU runtime | Implemented; compiled in DEBUG/RELEASE and validated by portable/native software tests | Real owned allocations, client/process reservations, rollback, moves/destruction, concurrent capacity accounting and checked arithmetic; consumed by HAL transport | Activated DriverKit runtime not exercised; no kernel implementation or GPU allocation |
| Selected Intel MOS resource calculations | Implemented; compiled and validated by software tests | Eleven Gen12 VP9 scratch sizes against independently executed iHD; AV1 segment-ID/MV sizing; actual prepared transactions export plans | Resource allocation/import, address binding and execution by the owner |
| Gmm-style linear metadata boundary | Implemented; compiled and validated by software tests | Existing Surface producer/validator consume KPI pitch, plane extent, overflow and memory-kind contracts | GmmLib tiling/CCS, GPU residency and coherency remain unavailable |
| VP9 compressed headers | Implemented for admitted P0/P2 subset; compiled and validated by software tests | Boolean reader and complete compressed update grammar; nine real frames match independent libvpx context bytes; all modes and remapping boundaries covered | Tile decoding and persistent/adapted inter entropy contexts |
| VP9 prepared key context | Implemented; compiled and validated by software tests | Production dext service initializes known iHD key defaults, applies parsed updates and exposes the transaction-bound before-tile context | Exported CPU bytes are not decoded entropy feedback, pixels or a GPU resource |
| AV1 video preparation | Partially functional as a bounded preparation frontend; compiled and validated by software tests | Main 8/10-bit key/inter/intra-only/switch syntax, temporal metadata, IDs/order hints, parameter/grain reuse, tiles, reconfiguration and lifecycle; actual HAL/CLI path | Nonidentity global motion and other documented parser exclusions; CDF bytes/adaptation, pixels and execution unavailable |
| ABI/session/client integration | Implemented; DEBUG/RELEASE SDK build and in-process service dispatch validated | ABI-1 additive KPI/resource/AV1/key-context selectors; shared 32 MiB frame transport and existing quotas; authorized-client AV1 preparation and KPI query compiled unsigned | Authorized client-to-activated-dext runtime not exercised |
| NativeVideoToolbox reference backend | Preserved; current SDK/native admission tests passed; physically unqualified | Native/software suites passed in both macOS configurations; no native decode result | First qualified native operation on the Acer |
| AMD/FreeBSD/Darwin interoperability study | Completed as source-based architecture research | Selective A architecture chosen; B owner service and C decoder integration assessed with concrete dependencies and license boundaries | No AMD private driver/registration/protection-changing mechanism imported |
| Custom iHD owner backend | Blocked; not implemented | KPI reports zero available owner capabilities and eight concrete missing obligations; hardware requests fail explicitly | Authorized context/import/VM/submit/fence/coherency/wait/reset-power service |
| MediaExtension decoder | Not implemented | Public factory, sandbox, output pool, entitlements and application opt-in investigated | Real decoder output and permitted sandbox transport must exist first |
| Acer physical qualification | Not performed | No frame, performance, energy or regression result inferred from software checks | Signing/activation, actual operation/completion/accelerator identity and independent correct output |

The successful Phase III CI ran **11/11 portable CTest suites** with ASan/UBSan
and **12/12 native/software suites in each macOS configuration**, with no skipped
tests. All **10 portable** and **13 standalone Darwin** analyzed production
units had zero findings. Debug Xcode analysis verified **27 gated invocations**
(13 Host and 14 Client). DEBUG and RELEASE built and packaged the x86_64 dext,
host and client as unsigned SDK_ONLY products. The license check passed with
**21 pinned references, six imported destination files and seven hashed
notices**. [QUALITY.md](QUALITY.md) records job links, inspected artifacts,
toolchain provenance and the initial failed run plus its correction.

Separately, all 11 suites also passed locally with GCC 14.2 and ASan/UBSan,
with `detect_leaks=0` for the executor's ptrace limitation. Runner-native
allocation/admission and in-process software tests do not establish an
activated dext, successful authorized IPC, native decoded output or hardware
qualification. Phase II CI counts remain historical below.

The product remains **0.3.0 SDK_ONLY**. No measured FPS, 4K30/4K60, zero-copy,
CPU/power reduction, ten-minute stability or target H.264/HEVC regression result
is available. Detailed boundaries are in [DarwinMediaKPI](DARWIN-MEDIA-KPI.md),
[MOS/Gmm integration](MOS-GMMLIB-INTEGRATION.md),
[VP9 compressed headers](VP9-COMPRESSED-HEADERS.md), [AV1 video](AV1-VIDEO.md),
[capabilities](CAPABILITIES.md) and [limitations](LIMITATIONS.md).

## Historical Phase II ledger — 2026-12-11, before Phase III

The following record describes the Phase II implementation and its own source
revisions. Its former gaps are historical; the Phase III table above is current.
Its CI results do not qualify modifications introduced in 0.3.0.

Phase II starts exactly at `ae26bc1aee3c27436d23c180840dbe2ce68c1e46`.
The production branch was checked before editing and had no later commit.
Its [CI 48711111495](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48711111495)
completed successfully. Work is isolated on
`codex/intel-media-bridge-cooperative-backend`; main, the production branch,
WhateverXe, AppleIntelTGLCompat and EFI are unchanged.

**No physical VP9/AV1 frame has been observed on the Acer.** Phase II implements
a conditional public native backend; it does not provide a new iHD GPU backend
or add VP9 support to a native decoder that does not already expose it.

| Work | Implemented | Software verification | Physical status |
| --- | --- | --- | --- |
| VP9 P0/P2 picture preparation | Complete uncompressed header, segmentation, quantization, filter parameters, tiles, reference syntax, resolution changes, show-existing, transactional commit/cancel, flush/seek/EOS | GCC C++17, ASan/UBSan, independent libvpx/FFmpeg fixtures and iHD probability-plan oracle passed locally | No entropy decoding or GPU output by this front-end |
| iHD portable state | DetermineInternalBufferUpdate decision port; preserved probability initializer; four normative WebM dequantization tables | Original iHD method compiled independently for ten state transitions; source hashes/notices audited | GPU probability writes/save/restore and entropy feedback remain absent |
| DriverKit frame transport | Additive ABI-1 selectors; 32 MiB frames in 2 KiB chunks; 64 MiB/client and 128 MiB/process limits; isolated transactions and syntax state | Actual Service::dispatch tested with 76 KiB VP9, replay/stale/cross-client rejection, quotas, cancel, flush and EOS | Activated dext transport not executed |
| NativeVideoToolbox VP9 P0 backend | Required hardware selection, observed registry identity 8086:46A3, required accelerator ID, synchronous native callback, retained completed NV12 IOSurface, bounded export leases | Debug/Release x86_64 SDK build and native admission tests passed in CI48719104317; no decode test | Conditional native decoder support; no target execution |
| Product client path | Authorized dext prepare -> native backend -> actual callback -> syntax commit -> locked raw NV12 export | DriverKit, host and client Debug/Release compiled; 21 Xcode analysis invocations passed | First visible key frame command not run on Acer |
| AV1 Main 8/10-bit portable work | Full retained sequence state; complete reduced-still picture header, tile groups, segmentation/filter/restoration and film-grain parameters | Six real libaom streams, FFmpeg header traces, malformed/truncated inputs and ASan/UBSan passed locally | Video/inter references, entropy decode and grain synthesis absent |
| Independent VP9 reference | Shipped 1080p encoded test pattern, reproducible software reference helper and fixed NV12 SHA/CRC | FFmpeg native software decoder produced 3,110,400 bytes with recorded SHA and CRC32C | Reference only, never reported as product or hardware output |
| Native surfaces | Existing pools preserved; retain/validate an externally completed native buffer through public CoreVideo/IOSurface APIs | Native allocation/retention tests passed in both macOS configurations | No generic GPU import, private mapping or zero-copy claim |
| Signing/install | Existing authorized host/client lifecycle retained; build version raised to 2 | Unsigned SDK_ONLY packaging remains explicit | Apple certificates/profiles absent; not installed |
| Custom iHD/MOS cooperative owner | Alternatives and missing operations traced in native code and Lote 6 | See cooperative analysis | Blocked: no authorized owner context/resource/submit/fence ABI found |

The complete local CMake build and all **7 portable CTest suites** passed with
GCC 14.2 and ASan/UBSan (`detect_leaks=0`, executor ptrace limitation). Clang and
Apple SDKs are absent locally. The implementation at
`c0dbc2c33b1691694d008208da68bfc5a503d57c` then passed
[CI48719104317](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48719104317):
7/7 portable CTests and 8/8 native/software CTests in each Darwin configuration,
Debug Xcode analysis (21 gated invocations), 10 standalone Darwin production
units, license audit and Debug/Release SDK_ONLY packaging. These are actual CI
results; they do not qualify activation or physical decoding. Artifact manifests
retain each subsequent build's exact source identity. Failed/cancelled attempts
and their corrections are recorded in [QUALITY.md](QUALITY.md).

The public native backend is a useful owner-managed execution route, with a
strict first-frame admission path. It preserves native resource allocation,
scheduling, cache management and reference ownership. Hidden frames and native
configuration changes reject explicitly. The synchronous native call has no
application-enforced deadline; it is not an asynchronous recovery scheduler.

No FPS, 4K30/4K60 stability, energy, thermals, WindowServer regression, physical
engine activity or target H.264/HEVC regression result has been measured.
Historical Phase I CI evidence remains in [QUALITY.md](QUALITY.md).
