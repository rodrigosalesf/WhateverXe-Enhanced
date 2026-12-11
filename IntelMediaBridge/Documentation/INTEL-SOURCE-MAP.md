# Intel source map and Darwin boundary

Inspected 2026-12-11. Revisions, roles and imported-file hashes are recorded in
[`Dependencies/lock.json`](../Dependencies/lock.json). A reference-only entry is
not a library linked into IntelMediaBridge. Inspection of upstream source does
not establish execution on the Acer or compatibility with an Apple driver ABI.

## Baseline selection

The latest non-prerelease quarterly release returned by Intel media-driver's
release API at inspection was **26.3.5**, published 2026-09-30. Its published
dependency set is GmmLib **22.10.2** and libva **2.24.1**. Intel VPL GPU Runtime
26.3.5 publishes the same stack. The newer media-driver tag **26.4.4** exists at
`56103ea61e4aa086c7d93ed18ee7e87784292ff3`; it was not substituted for the release
baseline used by the imported code.

Primary sources: [iHD release](https://github.com/intel/media-driver/releases/tag/intel-media-26.3.5),
[VPL release](https://github.com/intel/vpl-gpu-rt/releases/tag/intel-onevpl-26.3.5).

## ADL-P capabilities versus implemented product capabilities

The iHD revision
[`1b5e6626308a50878b2cd593f7fddc63902597bd`](https://github.com/intel/media-driver/tree/1b5e6626308a50878b2cd593f7fddc63902597bd)
explicitly registers PCI device **0x46A3** as `adlpGt2Info` in
`media_driver/linux/gen12/ddi/media_sysinfo_g12.cpp`. The record selects
`IGFX_ALDERLAKE_P`, Gen12 render/display families and TGL media-system initializers.
The README groups ADL-P under TGLx; that grouping alone does not prove every TGL
feature on ADL-P.

| Codec/feature | Intel source evidence at the pinned revision | IntelMediaBridge position |
| --- | --- | --- |
| VP9 Profile 0, 8-bit 4:2:0 | `FtrIntelVP9VLDProfile0Decoding8bit420`; TGLx NV12 decode, up to 8K in `docs/media_features.md` | Probability initialization, framing and prefix inspection implemented; hardware backend absent |
| VP9 Profile 2, 10-bit 4:2:0 | `FtrVP9VLD10bProfile2Decoding`; TGLx P010 decode | Prefix admission implemented; 12-bit and profiles 1/3 intentionally rejected by initial product scope |
| AV1 Main, 8/10-bit | `FtrIntelAV1VLDDecoding8bit420`/`10bit420`; TGLx NV12/P010, up to 8K | OBU framing and sequence inspection implemented; frame/tile/reference decode and film grain are not implemented |
| AV1 Free Kernel Build | README leaves TGLx AV1 decode empty for Free Kernel; `tglCodecInfo.adv0Decoding/adv1Decoding` use `SET_STATUS_BY_FULL_OPEN_SOURCE(1,0)` | Do not assume an all-open-source drop-in AV1 pipeline from iHD; no closed shader/firmware imported |
| VP8 | README and media_features restrict TGLx VP8 decode to TGL. `InitAdlpMediaSku` nevertheless inherits TGL's `vp8Decoding=1`, without ADL-S's explicit disable | Conflicting documentation/flag evidence is not physical proof. VP8 is not advertised for 46A3 |
| H.264/HEVC | Existing Intel decode paths and target's separately reported existing Apple acceleration | No modifications to the existing path; no new hardware qualification claimed |
| 4K60 | Dimensions and format support are documented; the source table is not a throughput measurement | Sustained decode, dropped frames, latency and power remain unmeasured |

Sources: [README matrix](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/README.md),
[format/resolution matrix](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/docs/media_features.md),
[PCI identity](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/linux/gen12/ddi/media_sysinfo_g12.cpp),
[SKU initialization](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/linux/gen12/ddi/media_sku_wa_g12.cpp).

## Decode path and the missing owner contract

All iHD paths below refer to the pinned 26.3.5 commit.

| Layer | Files / symbols inspected | Responsibility and Darwin consequence |
| --- | --- | --- |
| VA-API decode entry | `media_driver/linux/common/codec/ddi/media_ddi_decode_vp9.cpp`, `media_ddi_decode_av1.cpp` | Consumes already parsed picture/slice/tile parameters and bitstream buffers from VA clients. iHD is not a complete raw VP9/AV1 parser that can simply be linked into a dext |
| Platform dispatch | `media_driver/media_interface/media_interfaces_m12_adlp/media_interfaces_g12_adlp.{h,cpp}`; TGL-LP interface counterparts | Selects ADL-P/TGL-derived codec and hardware implementations; it does not claim the PCI device independently |
| VP9 codec state | `media_driver/agnostic/common/codec/hal/codechal_decode_vp9.cpp`; `CodechalDecodeVp9::ContextBufferInit`, `CtxBufDiffInit`, `SetFrameStates`, `DetermineInternalBufferUpdate` | Probabilities, reference bookkeeping and resource updates. Only the two probability initialization algorithms are ported now |
| Gen12 VP9 | `media_driver/agnostic/gen12/codec/hal/codechal_decode_vp9_g12.cpp` | Calls MOS `pfnCreateGpuContext`, `pfnAllocateResource`, `pfnResourceWait`, `pfnSubmitCommandBuffer`, `pfnResourceSignal`; these callbacks need a real owner implementation |
| AV1 pipeline | `media_driver/media_softlet/agnostic/gen12/codec/hal/dec/av1/pipeline/decode_av1_pipeline_g12.cpp`, `decode_av1_pipeline_adapter_g12.cpp` | Decode packet scheduling, reference/picture state and status reporting; not ported |
| AV1 film grain | Same Gen12 tree, `decode_filmgrain_presubpipeline_g12.cpp`, `decode_filmgrain_postsubpipeline_g12.cpp`; `Av1DecodeFilmGrainG12` | Separate noise-generation/regression/apply kernel stages. VDBox decode completion alone does not establish correct film-grain output |
| MHW / engines | `media_driver/agnostic/gen12/hw/vdbox/` (HCP/AVP/MI), Gen12 VEBox and SFC implementations | Hardware packet construction for decode, processing and scaling. No command packets/registers are exposed by this product |
| MOS allocation / submit | `media_driver/linux/common/os/mos_os_specific.c`, `mos_graphicsresource_specific.cpp`, `mos_gpucontext_specific.cpp` | OS contracts bind allocations, GPU virtual addresses, contexts, wait/signal and submissions to Linux DRM |
| Linux buffer manager | `media_softlet/linux/common/os/i915/mos_bufmgr_api.c`, related bufmgr code | `mos_bo_alloc`, context creation, execution and synchronization terminate in Linux DRM interfaces, not portable DriverKit calls |

A cooperative owner must supply **all** of allocation/import ownership, GPU
address-space binding, bounded codec submissions on the appropriate engine,
completion fences, cache/coherency transitions, cancellation/teardown and reset
generation. These cannot be implemented by returning success from MOS callbacks.
An IOSurface ID by itself does not grant GPU address-space ownership or a fence.
A PCI BAR mapping by itself does not join the Apple's driver's scheduler.

The public Linux contract provides an architectural comparison:
[`Documentation/gpu/i915.rst`](https://github.com/torvalds/linux/blob/7d0a66e4bb9081d75c82ec4957c50034cb0ea449/Documentation/gpu/i915.rst),
[`include/uapi/drm/i915_drm.h`](https://github.com/torvalds/linux/blob/7d0a66e4bb9081d75c82ec4957c50034cb0ea449/include/uapi/drm/i915_drm.h),
and the `drivers/gpu/drm/i915/gem` context/execbuffer implementation at Linux
v6.18. No GPL kernel code or Linux ioctl implementation has been imported.

## Memory and pipeline dependencies

| Reference | Inspected contract | Reuse decision |
| --- | --- | --- |
| [GmmLib](https://github.com/intel/gmmlib/tree/733c91a19baa65c40f4b1cf95a3991cc8c84d866) | `Source/GmmLib/Texture/GmmGen12Texture.cpp`, `GmmTexture.cpp`, ResourceInfo and platform data: format-dependent pitch, alignment, plane offsets, Y/Yf tiling, compression/auxiliary surfaces | Reference only. A linear NV12/P010 host layout must not be labeled an iHD tiled/CCS GPU allocation; GMM metadata does not allocate/import IOSurface into an Apple GPU context |
| [LibVA](https://github.com/intel/libva/tree/710eb465c6277ee2cac3e6948767b01eebe7e77a) | `va/va.h`, `va/va_dec_vp9.h`, `va/va_dec_av1.h`: configurations, contexts, surfaces, picture/slice buffers, asynchronous `vaBeginPicture`/`vaRenderPicture`/`vaEndPicture` and `vaSyncSurface` | Reference only. VA display/backend dispatch is not a Darwin owner implementation |
| [VPL GPU Runtime](https://github.com/intel/vpl-gpu-rt/tree/6fccf7601d036ccf0e93048d9e0ff1c5e5d63027) | `_studio/mfx_lib/shared/src/libmfxsw_decode.cpp`, `libmfxsw_async.cpp`: `MFXVideoDECODE_DecodeFrameAsync`, sync points, `MFXVideoCORE_SyncOperation`, `MFX_ERR_MORE_SURFACE` | Reference for bounded asynchronous ownership; submitting a task is distinct from returning a synchronized output surface |
| [Intel Graphics Compiler](https://github.com/intel/intel-graphics-compiler/tree/68759eeda7094ede9682fe61d647cf53efc3b6fd) | LLVM-based OpenCL compiler, Gen12 support and versioned shader compiler dependencies | Reference only. Compiling shaders cannot supply allocation/submission ownership; not needed for the current portable probability/inspection code |
| [Media Delivery](https://github.com/intel/media-delivery/tree/1b016c58a6195b391e8da67627922dcdc9c08735) | README, pipeline/measurement scripts, Linux device mapping and driver/runtime composition | Archived/not maintained by Intel. Reference for benchmark design only; its GPU measurements and Flex/Arc results do not apply to the Acer |
| [FFmpeg](https://github.com/FFmpeg/FFmpeg/tree/894da5ca7d742e4429ffb2af534fcda0103ef593) | `libavcodec/vaapi_vp9.c`, `vaapi_av1.c`, `vp9_parser.c`, `cbs_av1_syntax_template.c`, `videotoolbox.c`; decode parameters, format/reference handling and reference output | Reference only; no FFmpeg code is linked/copied. Tests use locally generated solid-black streams encoded by the separately installed FFmpeg 7.1.6/libvpx/libaom, with no hardware claim |

## Existing WhateverXe references

[WhateverXe original](https://github.com/b00t0x/WhateverXe/tree/9092eb48c4865df1136d5f472339ae5c8c735e5c)
and [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/tree/85767abfcebaa200b4fee22a1a198d08c9bdb1b0)
are pinned as read-only references. The latter bundles modified Apple/Intel
graphics payloads; its packaging license does not grant redistribution rights
to those payloads. None are added to IntelMediaBridge. These repositories adapt
an existing Apple graphics stack; their existence does not provide a documented
general media submission service for a second driver.

The required architectural baseline is
[`835547e1ed352aefc2eb24a508c1a39a77d8d8ea`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/835547e1ed352aefc2eb24a508c1a39a77d8d8ea/docs/research/INTEL-MEDIA-BRIDGE.md).
Integration must be assessed against the actual current WhateverXe revision,
not assumed from upstream source or a previous CI number.

## Imported code and modifications

`Sources/IntelMediaCore/Vp9ProbabilityTables.inc` is an exact byte-for-byte copy
of iHD's `codec_def_vp9_probs.h`, with Intel/WebM notices retained.
`Vp9Probability.cpp` adapts only `ContextBufferInit` and `CtxBufDiffInit`:

- Uses allocation-free C++17 functions and a prevalidated 2048-byte destination.
- Removes MOS/interface dependencies and consolidates identical fixed loops.
- Preserves iHD's exact buffer offsets and all caller-owned segmentation bytes.
- Preserves partial-reset behavior for fields ignored by key-frame processing.
- Does not allocate GPU memory, manage entropy updates after decode, or emit work.

An independent executable built from the original two iHD methods produced the
golden byte hashes in `Tests/core_tests.cpp`. The port is compared with those
hashes; a test that writes a buffer is not evidence that a GPU consumed it.

The inspectors in `Bitstream.cpp` are original code against the published
[VP9 specification](https://www.webmproject.org/vp9/)
and [AV1 specification](https://aomediacodec.github.io/av1-spec/). Their precise
limits and fixture provenance are in [CORE-CONTRACTS.md](CORE-CONTRACTS.md).
