# Existing media implementation and reuse boundaries

Audit date: 2026-12-11. The development base is the explicitly requested
`835547e1ed352aefc2eb24a508c1a39a77d8d8ea`, on `research/intel-media-bridge`.
Its parent is main `bd1e78084d614b59dabb66390b267b23c779ebd0`. The base contains
the architectural specification, but does **not** contain the later Lote 6
branch series. No Lote 6 branch was silently merged into this development base.

## Revisions inspected

| Work | Exact revision inspected | Evidence and scope |
| --- | --- | --- |
| Lote 6 IRQ candidate / CI788 | `523b3fa0c981d7b3fff9351ac90b159b6621f381` | [CI788](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48460100486), success. PR [#89](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/89) now has a later head `6c6b80bd836d3cd2cddac5fb293fd7585bdb6159`; these identities are distinct. |
| Phase II / CI798 | `c67b87bdad09df49851ba3a4604d95dffbdf239f` | `codex/ama-runtime-memory-power`, [PR #92](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/92), [CI798](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48477254548), success. |
| Phase III / CI810 | `c508fa3b5bcef9f7345f3ffceb1eca4fd03b9648` | `codex/ama-advanced-media-performance`, [PR #93](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/93), [CI810](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48550589923), success. |
| Subsequent media IRQ work / CI813 | `8b885de16221d8a860b58c8d5818ac0415815793` | `codex/ama-4k-next-generation-codecs`, [CI813](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48566669162), success. The branch name does not establish new codec implementations. |
| Planar presentation / CI818 | `34dc7ff9cc5b4692d67f726407b73b72d87ea10c` | `codex/ama-phase-v`, [CI818](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48636121186), success. |
| Hardware-required VideoToolbox playback / CI820 | `53aa1ed842bfb63a4138b39f6d6e5e3be709727f` | `codex/native-codec-acceleration-4k60`, [CI820](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48699584232), success. |
| Original WhateverXe | `9092eb48c4865df1136d5f472339ae5c8c735e5c` | [Original source](https://github.com/b00t0x/WhateverXe/tree/9092eb48c4865df1136d5f472339ae5c8c735e5c). |
| Original WhateverXe Graphics | `85767abfcebaa200b4fee22a1a198d08c9bdb1b0` | [Packaging/source notices](https://github.com/b00t0x/WhateverXe-Graphics/tree/85767abfcebaa200b4fee22a1a198d08c9bdb1b0). |

The CI statuses above are historical build/test observations, not hardware
qualification of IntelMediaBridge or physical validation on the Acer.
The installed kext's exact SHA on the Acer was not observed in this environment.

## Production paths and their limitations

Unless otherwise specified, paths below refer to the CI820 revision above.

| Existing path / symbols | What it actually does | Reuse boundary |
| --- | --- | --- |
| `WhateverXe/kern_host.cpp`, `XeHost::processKext`, `XeHost::processKernel` | Finds the physical GPU, chooses the adaptation profile and dispatches existing Apple driver/dependency adaptation. IOSurface getters establish the expected donor ABI. | No independent GPU-owner service, client allocation ABI or dext transport. Reusing a discovered native symbol is not a supported client contract. |
| `WhateverXe/kern_xe.cpp`, `tglInstallSonomaSurfaceABI` | Adapts the accepted native driver's IOSurface field access, including coupled-installation validation in later branches. | Native donor-specific compatibility work; it does not create a transferable IOSurface-to-GPU mapping API. |
| `WhateverXe/kern_xe.cpp`, `xelpVideoIRQ`, `xelpIRQRetry`, `XELPVideoIRQ::service` | Routes VCS/VECS identities to the existing driver's consumers, preserves shared-latch ownership, retries unresolved obligations and retires them during lifecycle transitions. | IRQ accounting is not evidence that a new client submitted and completed a specific decode. No new submission interface. |
| `WhateverXe/kern_xelp_gt_resources.hpp` and native ADL-P media routing | Decodes physical resource masks and selects admitted native media routes. | A fuse/capability result is not a codec pipeline or an externally callable scheduler. |
| `WhateverXe/kern_tgl_h264_surface_pitch.inc`, `TGLH264SurfacePitch::install` | Optional, default-off correction of duplicate pitch handling in the accepted Tahoe native H.264 encoding path; Phase III adds bounded partial-install recovery. | Not a VP9/AV1 decoder. Exact donor/input checks remain essential. This component is not imported into IntelMediaBridge. |
| `WhateverXe/kern_wxge_surface_pitch_receipt.hpp` | Encodes installation state, physical PCI identity and source revision in a fixed receipt. | Installation state is not a hardware completion receipt. |
| `AppleIntelTGLCompat/AppleIntelTGLCompat.cpp`, `xelpConfigureDisplay`, `xelpProbeCapabilities`, `tglSetupDSB` | Provides display-specific compatibility exports consumed by the existing native stack, with owner binding and lifecycle assumptions. | Does not export a media context, protected VM/resource allocator, codec submit operation or media fence protocol for a dext. |
| `tools/video_decode_probe.swift` | Submits real H.264/HEVC compressed samples to VideoToolbox, checks callbacks, bounded counts, drain and hardware-selection property in required mode. | Useful H.264/HEVC regression client; explicitly excludes engine attribution and pixel-content correctness. It rejects other codecs. |
| `tools/lab/planar_playback.swift`, `HardwareDecode`, `PresentationQueue` | Uses AVAssetReader and optionally a hardware-required VideoToolbox session, checks NV12/P010 IOSurface allocations, presentation timestamps and bounded presentation/reorder queues. | An experimental client of existing VideoToolbox. Contains no iHD backend or dext client. Its hardware-selection property is not independent physical-engine proof. |

The `newUserClient` and `doAttribute` references in `kern_xe.cpp` wrap native
framebuffer behavior. They do not define a new media service with a public
session/resource/submission ABI. A source search plus inspection of these
call sites did not find a validated cooperative API providing the set needed by
iHD: GPU context creation, address-space ownership, protected resource mapping,
submission, fences, cancellation, recovery and surface export.

The existing VideoToolbox probe documentation explicitly keeps VP8, VP9 and AV1
unsupported or unqualified until a separate real test proves them. See
[`docs/V1-VIDEO-DECODE-QUALIFICATION.md`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/53aa1ed842bfb63a4138b39f6d6e5e3be709727f/docs/V1-VIDEO-DECODE-QUALIFICATION.md).
Successful Lote 6 tests do not change that status.

### Later original-project native media work

The original WhateverXe revision `9092eb48...` also contains
`WhateverXe/kern_tgl_vdenc.hpp` (`TGLVDEnc::convert`) and the coupled
`tglVDEncEnd` / `installTGLVDEnc` path in `kern_xe.cpp`. These convert a marked
legacy AVC VDEnc command range within the existing native media context and
delegate finalization to its original owner. The Graphics project's
[source report](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/SOURCES.md)
identifies its iHD basis at
`54492c0d175f298c8a2ef90955febeef30837792` and describes matching AVC shader,
reference and status handling. This is a concrete example of a *coupled native
owner adaptation*. It does not publish the resource/session/submission interface
required by IntelMediaBridge, and its hardware observations apply only to the
reported configurations. It was not merged or imported here.

The same Graphics source report says its incomplete Gen12 VPHAL VEBox/SFC
context is rejected before allocation, while native codec-scaler selection and
documented higher-level conversion paths retain their own behavior. Thus that
packaged stack cannot be assumed to provide a generic VEBox/SFC backend either.

## Concrete reuse decisions

- Preserve the existing kext and original player without modification. Importing
  the whole later branch stack would conflate this isolated backend effort with
  unrelated graphics, display and power changes.
- Reuse the established distinction between native admission, submission,
  completion and physical qualification; preserve independent pixel validation.
- IntelMediaSurface implements native CoreVideo/IOSurface ownership using public
  APIs. Its active-row layout checks apply the same fundamental stride and
  lifetime requirements as the player, but its C++ implementation is new source.
- The player's future adapter must consume actual completed backend surfaces.
  It must not create a separate VideoToolbox session and label that session as
  IntelMediaBridge/iHD execution.
- A complementary WhateverXe backend still requires a reviewed, bounded,
  owner-authorized media interface. None was found in the inspected revisions.
  No raw register, arbitrary memory or private-command passthrough was added.

## Licenses and distribution

WhateverXe retains the BSD-3-Clause license and copyright notices of
WhateverGreen. AppleIntelTGLCompat has file-specific BSD-2-Clause notices.
WhateverXe Graphics' BSD-2-Clause license covers its packaging tools and CI;
its Apple/Intel-derived binary payloads have separate rights and are explicitly
excluded by its [third-party notices](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/THIRD_PARTY.md).
No Apple driver binary, patch payload, signing material, firmware image or
existing private ABI adapter was imported into IntelMediaBridge.
