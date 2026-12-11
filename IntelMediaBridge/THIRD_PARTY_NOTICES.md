# Third-party notices

IntelMediaBridge's default product license is BSD-3-Clause. The original
IntelMediaCore inspectors and Core test code carry MIT notices; their full MIT
license is in [IntelMediaCore-MIT.txt](Dependencies/licenses/IntelMediaCore-MIT.txt).
The adapted Intel probability algorithms, update planner and imported Intel/WebM tables retain
their MIT/BSD-3-Clause and patent notices described below. Individual file
notices control. The surrounding WhateverXe repository retains its existing
licenses. See [`Dependencies/lock.json`](Dependencies/lock.json) for
exact commits, paths, hashes, import status and modifications.

## Code included in IntelMediaBridge binaries

**Intel media-driver 26.3.5**, commit
`1b5e6626308a50878b2cd593f7fddc63902597bd`:

| Component | Upstream path/symbol | Local path | Terms |
| --- | --- | --- | --- |
| VP9 probability tables | `media_common/agnostic/common/codec/shared/codec_def_vp9_probs.h` | `Sources/IntelMediaCore/Vp9ProbabilityTables.inc` | Intel MIT and WebM BSD-3-Clause; WebM patent grant retained |
| Probability buffer initialization | `media_driver/agnostic/common/codec/hal/codechal_decode_vp9.cpp`, `CodechalDecodeVp9::ContextBufferInit`, `CtxBufDiffInit` | `Sources/IntelMediaCore/Vp9Probability.cpp` | Intel MIT; table-origin WebM notices also retained |
| Probability update decisions | Same upstream `.cpp`, `CodechalDecodeVp9::DetermineInternalBufferUpdate` | `Sources/IntelMediaCore/Vp9Decode.cpp`, `Vp9Frontend::planProbabilityUpdates` | Intel MIT; full Intel notice retained in the destination |

The probability table file is unchanged. The two initialization routines are adapted to bounded,
allocation-free C++17, with no MOS, device or class dependency. Buffer layout
and segmentation/partial-reset semantics are preserved. The update planner
replaces the original driver state with transactional CPU metadata and preserves
the full/partial reset, deferred reset, segment-copy and inter-probability
save/restore decisions. It does not execute those operations on GPU buffers.
The surrounding uncompressed-header parser and segment derivation are original
specification-based code.

**WebM libvpx**, commit `ae5ba64a703f7170b9f285615216de434ddaad48`:

| Component | Upstream path/symbols | Local path | Terms |
| --- | --- | --- | --- |
| VP9 8/10-bit dequantization tables | `vp9/common/vp9_quant_common.c`: `dc_qlookup`, `ac_qlookup`, `dc_qlookup_10`, `ac_qlookup_10` | `Sources/IntelMediaCore/Vp9QuantTables.inc` | WebM BSD-3-Clause and additional patent grant |

Phase II imports these four arrays; Phase III also adapts the selected Boolean reader and compressed probability-header algorithms described below. Their values and original WebM notice are
retained; the array-bound spelling `QINDEX_RANGE` becomes its constant value
`256`. The full libvpx decoder and its binaries are not linked. Intel and WebM
do not endorse this project.

The distribution must include these complete notices:

- [Intel iHD license](Dependencies/licenses/iHD-LICENSE.md)
- [WebM BSD license](Dependencies/licenses/media_libvpx.LICENSE)
- [WebM additional patent grant](Dependencies/licenses/media_libvpx.PATENTS)
- [WebM authors](Dependencies/licenses/media_libvpx.AUTHORS)

## Phase III selected-source adaptations

`Sources/DarwinMediaKPI/MediaResources.cpp` adapts only the eleven non-scalable
4:2:0 cases of `MhwVdboxHcpInterfaceG12::GetVp9BufferSize` and the AV1
`segmentIdBuf`/`mvTemporalBuf` cases of `MhwVdboxAvpInterfaceG12::GetAv1BufferSize`
at the pinned Intel media-driver revision. Intel's full MIT notice and both
copyright ranges are retained. Bounds/checked arithmetic replace unchecked
resource-size assumptions. No GPU command emitter or allocation is imported.

`Sources/IntelMediaCore/Vp9CompressedHeader.cpp` adapts selected algorithms from
pinned libvpx `vpx_dsp/bitreader.{h,c}`, `vp9/decoder/vp9_dsubexp.c` and
`vp9/decoder/vp9_decodeframe.c`: Boolean-coded reads, terminated-subexponential
updates, inverse probability mapping and compressed-header update traversal.
The implementation uses bounded C++17 state and the existing iHD context layout.
No tile decoder, software fallback or full libvpx library is linked.
WebM copyright/BSD notice is retained in the source.

For these libvpx adaptations and the existing quantization-table import,
distribution includes the exact upstream
[libvpx patent grant](Dependencies/licenses/libvpx.PATENTS) and
[libvpx authors](Dependencies/licenses/libvpx.AUTHORS) in addition to the unchanged
[BSD license](Dependencies/licenses/media_libvpx.LICENSE).
The earlier `media_libvpx.PATENTS/AUTHORS` originate from iHD's bundled notices
and remain attached to the iHD imports; that older patent document names VP8
and is not substituted for upstream libvpx's grant.

The Gmm/MOS linear descriptor adapter is original project code based on reviewed
pitch/plane semantics. GmmLib itself remains reference-only. AMD VCN,
RyzenStatus, FreeBSD DRM/LinuxKPI, itlwm, VoodooI2C, MacKernelSDK, Lilu and XNU
are reference-only with individual licenses recorded in the dependency lock;
no code from these projects is imported into IntelMediaBridge.

## Reference-only projects

WTLIntelGfx `137618a55b8ae067b44596a7fe759c25b5f1a99b` and IrisXe-macos-driver
`f17db822daaf4a055417e2e32a4c8c7b15f70fb6` are also reference-only. Their
individual notices were checked; **no source from either project is imported**.

| Reviewed component | Declared terms at the pinned revision |
| --- | --- |
| WTL `shim/`, own harness, `kexts/XeGfxIntelFB` | BSD-2-Clause; retained third-party notices still apply |
| WTL `xkpi/src/i915/xg_i915_exec.c`, `xg_i915_map.c`, `xg_drm_sync.c/.h` | MIT |
| WTL LinuxKPI `linux_schedule.c`, `linux_page.c` | BSD-2-Clause |
| WTL `xkpi/src/dmabuf/nmx_dma_buf.c`, `nmx_dma_fence_unwrap.c` and listed headers | PolyForm Noncommercial 1.0.0 |
| WTL `userland/patches/*-macos.patch` and inherited `vkprobe.c`/`drmlist.c`/`fill.comp` | PolyForm Noncommercial 1.0.0 according to `xkpi/NOTICE.md` |
| WTL `userland/patches/*-xegfx.patch` | MIT |
| WTL `plugin/`, `XeGfxAccel`, `XeGfxAGDC`, `NMIntelFB` | PolyForm Noncommercial 1.0.0 |
| WTL `translator/` | Its LGPL-3.0 license applies |
| IrisXe own code | PolyForm Noncommercial; third parties retain their terms |
| IrisXe decoder glue/reference SPI | `NOTICE` credits MIT-derived plugin glue and BSD-2-Clause WebKit/Apple SPI declarations; this is not a blanket license for the surrounding driver |
| Inspected i915 request/execbuffer/context files | MIT file headers; the Linux tree's GPL license must not be assigned indiscriminately to every DRM file |

Sources: WTL [`NOTICE`](https://github.com/watchthelight-labs/WTLIntelGfx/blob/137618a55b8ae067b44596a7fe759c25b5f1a99b/NOTICE)
and [`xkpi/NOTICE.md`](https://github.com/watchthelight-labs/WTLIntelGfx/blob/137618a55b8ae067b44596a7fe759c25b5f1a99b/xkpi/NOTICE.md),
and IrisXe [`NOTICE`](https://github.com/zep245/IrisXe-macos-driver/blob/f17db822daaf4a055417e2e32a4c8c7b15f70fb6/NOTICE).
Directory labels do not override per-file notices. These references guide
ownership/lifetime decisions and do not add a linked graphics stack.

GmmLib, LibVA, VPL GPU Runtime, Linux DRM/i915, Intel Graphics Compiler,
Intel Media Delivery, FFmpeg, WhateverXe original, WhateverXe Graphics and the
codec specifications are research references. They are not linked into these
binaries. No Linux kernel source, proprietary Apple driver payload, Intel
closed media shader, GuC/HuC firmware or FFmpeg source is included in this
component. iHD's full repository contains differently licensed portions; its
root license is not a blanket license for arbitrary future imports.

The BSD/MIT upstream source licenses do not constitute a general license to
third-party codec patents or Apple's APIs/SDKs. Any later imported source,
shader, firmware, SDK-derived artifact or external library needs its own
provenance and distribution review. This notice does not claim such imports
have already been approved.

## Test inputs

The small VP9/AV1 byte prefixes embedded in `Tests/core_tests.cpp` encode a
generated solid-black image. They were produced with an independently installed
FFmpeg 7.1.6 using libvpx/libaom. No third-party video content or codec-library
binary is redistributed. Regeneration commands and the complete generated IVF
hashes are documented in [CORE-CONTRACTS.md](Documentation/CORE-CONTRACTS.md).

`Tests/vp9_decode_tests.cpp` also embeds complete small VP9 frames from the same
independent encoder toolchain. `Tests/Fixtures/vp9-key-p0.vp9` is a generated
1080p `testsrc2` pattern encoded with libvpx-vp9; its generator command, hashes
and independently software-decoded reference checksum are recorded in the
adjacent JSON. These inputs and checksums carry no hardware-decode claim.

Phase III adds independently encoded generated-image video fixtures and before/after
VP9 probability bytes captured from the pinned libvpx reference implementation.
Their source/method/hash records are in [VP9 compressed headers](Documentation/VP9-COMPRESSED-HEADERS.md)
and [AV1 video](Documentation/AV1-VIDEO.md). These are software test data, not
GPU output or redistributed decoder binaries.
