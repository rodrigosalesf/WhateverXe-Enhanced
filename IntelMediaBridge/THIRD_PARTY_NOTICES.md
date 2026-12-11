# Third-party notices

IntelMediaBridge's default product license is BSD-3-Clause. The original
IntelMediaCore inspectors and Core test code carry MIT notices; their full MIT
license is in [IntelMediaCore-MIT.txt](Dependencies/licenses/IntelMediaCore-MIT.txt).
The adapted Intel probability algorithms and imported Intel/WebM tables retain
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

The table file is unchanged. The two routines are adapted to bounded,
allocation-free C++17, with no MOS, device or class dependency. Buffer layout
and segmentation/partial-reset semantics are preserved. Intel and WebM do not
endorse this project.

The distribution must include these complete notices:

- [Intel iHD license](Dependencies/licenses/iHD-LICENSE.md)
- [WebM BSD license](Dependencies/licenses/media_libvpx.LICENSE)
- [WebM additional patent grant](Dependencies/licenses/media_libvpx.PATENTS)
- [WebM authors](Dependencies/licenses/media_libvpx.AUTHORS)

## Reference-only projects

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
