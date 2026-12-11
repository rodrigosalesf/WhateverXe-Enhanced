# AV1 video preparation and Intel Gen12 execution dependencies

## Production contract

`Av1Frontend`, in the existing `Av1Decode.hpp/.cpp`, extends the reduced-still
implementation with bounded, transactional video preparation. It shares the
sequence, quantization, tile geometry/group, filter and film-grain parsing code.
`prepareAv1StillFrame` retains its existing API and six independent fixtures.
The HAL's additive `PREPARE_AV1` selector uses the existing frame transport,
per-session state, quotas and commit/cancel/flush lifecycle; it does not create
a separate AV1 transport or a synthetic decoder.

The frontend admits Main 4:2:0 8/10-bit, a single operating point with zero idc,
and one coded frame or show-existing header per complete low-overhead packet.
It retains the original Core dimension limit of 8192. Transport/session limits
can be narrower. Input is limited to 32 MiB per preparation, 64 OBUs, 64 tile
columns/rows and 512 total tiles. Borrowed tile spans require the caller to keep
the complete packet alive. External serialization is required, as for VP9.

| Area | Implemented behavior | Boundary |
| --- | --- | --- |
| Sequence | Retain all previously parsed timing/model/tool/color fields; compare semantic fields without padding-dependent `memcmp`; repeated equivalent sequence preserves state | A changed/new sequence requires a shown key frame in the same packet; sequence-only setup is not this API |
| Video header | Key, inter, intra-only and switch syntax; display/showable state, frame IDs, refresh masks, order hints and decoder-model times | Nonidentity global-motion parameter parsing remains explicitly unsupported |
| References | Eight syntax slots; seven explicit or short-signaled references; wrapping order-hint selection; frame-ID range/delta validity and invalidation; primary-reference selection | Slots contain metadata and parameter history, never pixels, DMA mappings or completion fences |
| Show-existing | Require a valid, showable slot and matching display ID; recover parameters; shown-key aliases become non-showable after the one permitted display | `OBU_FRAME` with show-existing rejects per the specification; presentation requires an actual backend-owned surface |
| Size | Explicit dimensions, reference-derived dimensions, superresolution, render size, legal reference scaling and sequence reconfiguration | No physical resize or GPU reallocation is performed |
| Persistent parameters | Primary-reference segmentation feature inheritance, loop-filter deltas, signaled map/update policy and film-grain reuse preserving the current apply flag and seed | Segment-ID maps, temporal motion fields and synthesized grain require decoded data |
| CDF | Explicit default/reference source, reference slot and serial, tile adaptation/frame-end policy and context-update tile | `entropyStateAvailable` is always false; no default table bytes or post-tile adaptive CDF feedback are supplied by this frontend |
| Tiles | Complete `OBU_FRAME`, or a standalone frame header plus ordered contiguous tile groups in the packet | No arithmetic tile decoding, inverse transforms or reconstructed image |
| Errors | Truncation, illegal IDs, absent/unshowable references, alignment, malformed groups, unexpected headers and unsupported syntax reject | Opaque tile entropy can still be corrupt while header preparation succeeds |

`prepare` builds a candidate without changing committed state. `commitSyntax`
accepts only the pending serial and advances metadata. An analysis client can
commit syntax; a real decoder must wait for successful backend completion and
output validation. `cancel` discards the matching candidate. `flush` and `seek`
discard sequence/reference/pending state, clear EOS and advance the epoch while
preserving monotonically increasing serials. They do not cancel GPU operations.
EOS requires no pending candidate and rejects more preparation until reset.

No successful API result establishes an executable iHD submission, decode
completion, correct pixels, new system codec capability or physical AV1 support.
The CDF source plan deliberately does not turn a syntax reference into a
purported initialized/adapted entropy context.

## Explicit remaining parser scope

Nonidentity global motion (translation, rotzoom and affine), redundant frame
headers, tile lists/large-scale-tile operation, multiple frames in one packet,
Annex B and multiple spatial/temporal layers reject. A caller must split
multi-frame packets before preparation. Only one complete frame transaction is
pending at a time. A separate sequence-only configuration call, asynchronous
output ordering, motion-field construction, adaptive CDF storage/feedback,
segment-ID maps and pixel references are not implemented by this layer.

The legacy `Av1StillPicture` name now describes shared picture parameters;
`Av1Picture` adds video-specific state. This preserves existing callers and
avoids duplicating the still parser. No binary ABI exposes these C++ structures.

## Independent verification and fixture provenance

The AV1 syntax reference remains the pinned
[AOM specification `5e04f3f75e73a5898d7616c47c52f032144b8f80`](https://github.com/AOMediaCodec/av1-spec/tree/5e04f3f75e73a5898d7616c47c52f032144b8f80).
The frame-header, reference-marking, short-reference selection, segmentation,
film-grain and reference-loading rules were checked in
[syntax](https://github.com/AOMediaCodec/av1-spec/blob/5e04f3f75e73a5898d7616c47c52f032144b8f80/06.bitstream.syntax.md),
[semantics](https://github.com/AOMediaCodec/av1-spec/blob/5e04f3f75e73a5898d7616c47c52f032144b8f80/07.bitstream.semantics.md)
and [decoding processes](https://github.com/AOMediaCodec/av1-spec/blob/5e04f3f75e73a5898d7616c47c52f032144b8f80/08.decoding.process.md).
Film-grain reuse was also checked against
[dav1d 1.5.1 `src/obu.c`](https://github.com/videolan/dav1d/blob/1.5.1/src/obu.c):
the current apply flag is separate from the copied parameter data, and a selected
reference with no grain is legal. The regression uses an independently decoded
no-grain key followed by an inter frame with apply=1, update=0 and seed 48612.
It failed before correcting whole-structure assignment to preserve apply=1.
The implementation is original specification-based C++17. No specification
text, libaom/libdav1d implementation, Intel kernel binary or Apple payload was
imported. Existing dependency pins remain unchanged.

`Tests/av1_video_fixtures.inc` contains complete generated-image encoder packets
with per-packet SHA-256 comments. Generation used Debian FFmpeg 7.1.6,
libaom 3.12.1, one thread and no lookahead. The native libdav1d 1.5.1 decoder
independently decoded the original and metadata-transformed streams; FFmpeg
`trace_headers` independently supplied the field values and bit offsets.
These independent decodes validate the fixtures, not this product's decoding.

```sh
ffmpeg -v error -f lavfi -i 'color=c=black:s=64x64:r=30' \
  -frames:v 4 -c:v libaom-av1 -cpu-used 8 -threads 1 \
  -lag-in-frames 0 -g 30 -f ivf video8.ivf
ffmpeg -v error -f lavfi -i 'color=c=black:s=128x128:r=30' \
  -vf format=yuv420p10le -frames:v 4 -c:v libaom-av1 -cpu-used 8 \
  -threads 1 -lag-in-frames 0 -g 30 -tiles 2x2 -f ivf video10.ivf
ffmpeg -v error -f lavfi -i 'color=c=black:s=64x64:r=30' \
  -frames:v 4 -c:v libaom-av1 -cpu-used 8 -threads 1 \
  -lag-in-frames 0 -g 30 -aom-params film-grain-test=1 -f ivf grainvideo.ivf
ffmpeg -v error -f lavfi -i 'testsrc2=s=128x128:r=30' \
  -frames:v 4 -c:v libaom-av1 -cpu-used 4 -threads 1 -lag-in-frames 0 \
  -g 30 -aq-mode 1 -aom-params enable-qm=1 -f ivf patternvideo.ivf
ffmpeg -i video8.ivf -c:v copy -bsf:v trace_headers -f null -
ffmpeg -v error -c:v libdav1d -i video8.ivf -f framemd5 video8.framemd5
```

| Embedded set | Independently verified input and expectation |
| --- | --- |
| `video8` | Four 64x64 8-bit packets, sizes 30/22/22/22; key header 72 bits, inter 121 bits; Q indices 32/81/80/80; refresh masks ff/02/04/08 |
| `video10` | Four 128x128 10-bit packets, sizes 50/36/32/32; four tiles; headers 78/127/127/127 bits; Q indices 39/84/82/82 |
| `grainvideo` | Four 64x64 packets with fresh signaled grain; first header 962 bits, inter 1012; seeds 45231/48612/51993/55374 |
| `patternvideo` | First two complete nontrivial packets from the four-frame generated pattern; 2026/707 bytes; headers 96/144 bits, Q matrices 5/6, inter LF levels 4/4/3/4 |
| `grainreuse` | First grain key plus legal inter-header transformation: update_grain=0, ref slot 0, retain seed 48612 and original entropy; 142-bit inter header |
| No-grain reuse regression | `noGrainKey` in the video test removes grain parameters from the original grain key and preserves its tile entropy; paired with `grainreuse[1]`, libdav1d accepts reuse of zeroed parameters while current apply remains true |
| `frameids` | Black key/inter with sequence frame-ID flag enabled, delta length 2 and total ID length 4; IDs 1/2, each delta=1; tile entropy unchanged |
| `shortrefs` | Black key/inter with equivalent short signaling (last=0, golden=0); output slot selection 0/7/6/0/5/4/3 and 106-bit inter header |
| `showexisting` | Black key/inter followed by `12 00 1a 01 98`, selecting showable inter slot 1 without a tile payload |
| `orderwrap` | Black key/inter with order hints 127 then 0; explicit references and entropy unchanged |

The 64x64 8-bit nongrain black streams decoded independently to 6,144 bytes of
YUV420P with framemd5 `af6674890e1feccac7a2d7cfbf956f7a`. This checksum is a fixture
comparison value, not an authentication primitive or an IntelMediaBridge output.
Film-grain output is separately recorded by the independent decoder and is not
used to claim grain synthesis here.

The video suite exercises the actual frontend's key/inter chain, metadata CDF
selection, short references, IDs, show-existing, order-hint wrap, grain reuse,
transaction rollback, stale serials, flush/seek/EOS, cancelled sequence changes,
8-to-10-bit reconfiguration, split header/groups and packet truncation. It also
uses explicitly grammar-only segmentation inheritance cases, rejection of
delta-Q with coded-lossless segments, invalid ID and alignment mutations,
duplicate frames and unsupported global motion. Corrupting
opaque entropy while retaining a valid envelope deliberately remains admissible,
which protects the documented preparation-versus-decode boundary.

Both the original still suite and new video suite passed strict GCC 14 C++17
builds (`-Wall -Wextra -Werror`) and ASan/UBSan locally. Leak detection was disabled
for the executor's ptrace limitation; no leak-check success is claimed. The
repository CI supplies the separate macOS compilation/analysis and aggregate
qualification evidence. No macOS runtime or Acer physical result follows from
these Linux software checks.

## Pinned Gen12 iHD: Full Feature versus Free Kernel

This investigation kept Intel Media Driver at
[`1b5e6626308a50878b2cd593f7fddc63902597bd`](https://github.com/intel/media-driver/tree/1b5e6626308a50878b2cd593f7fddc63902597bd),
the existing `intel-media-26.3.5` pin. Its
[README](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/README.md)
groups ADL-P in TGLx and lists AV1 8/10-bit decoding in the Full Feature column,
with the Free Kernel decode cells empty. Full Feature enables both
`ENABLE_KERNELS` and `ENABLE_NONFREE_KERNELS`; Free Kernel disables the latter.
This is an upstream Linux feature matrix, not Darwin qualification.

The inspected source explains a concrete dependency rather than attributing
all missing AV1 capability to firmware:

1. [`DecodeAv1FeatureManagerG12::CreateFeatures`](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/media_softlet/agnostic/gen12/codec/hal/dec/av1/features/decode_av1_feature_manager_g12.cpp)
   registers the software film-grain feature. The common
   [`MediaFeatureManager::Update`](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_softlet/agnostic/common/shared/features/media_feature_manager.cpp)
   updates every registered feature and propagates errors.
2. [`Av1DecodeFilmGrainG12::Update`](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/media_softlet/agnostic/gen12/codec/hal/dec/av1/features/decode_av1_filmgrain_feature_g12.cpp)
   initializes kernel state and fixed surfaces on its first update **before**
   evaluating the current picture's apply-grain condition.
   `InitializeKernelState` calls `InitInterfaceStateHeapSetting`, which requires
   a non-null kernel base returned by `GetFilmGrainKernelInfo`.
3. [`CodechalHwInterfaceG12::GetFilmGrainKernelInfo`](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/agnostic/gen12/codec/hal/codechal_hw_g12_X.cpp)
   obtains `IDR_CODEC_VID_ApplyNoise_Combined` from `IGCODECKRN_G12` only with
   `ENABLE_KERNELS` and without `_FULL_OPEN_SOURCE`. The other branch returns a
   null base and zero size; the consuming non-null check rejects it.
4. [`media_feature_flags_linux.cmake`](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/cmake/linux/media_feature_flags_linux.cmake)
   defines `_FULL_OPEN_SOURCE` when nonfree kernels are disabled. Thus merely
   clearing apply-grain in a picture does not remove this first-update dependency
   in the inspected unmodified Gen12 feature path.

An alternative no-grain or openly implemented grain backend requires an explicit
implementation and qualification; this project does not treat removing checks
or returning a dummy kernel as a solution. The generic README HuC note concerns
low-power **encoding bitrate control** and does not establish that HuC is the
missing requirement for this AV1 decoder. No firmware was loaded or changed.

The CPU/default-CDF opportunity is separate.
[`Av1BasicFeatureG12::InitDefaultFrameContextBuffer` / `SyntaxElementCdfTableInit` / `UpdateDefaultCdfTable`](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/media_softlet/agnostic/gen12/codec/hal/dec/av1/features/decode_av1_basic_feature_g12.cpp)
lay out 15,104 bytes (236 cache lines) per default context, selecting four
coefficient contexts at Q boundaries 20/60/120. The constants reside in
[`codec_def_common_av1.h`](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_common/agnostic/common/codec/shared/codec_def_common_av1.h).
Those reviewed files carry Intel MIT notices. Their tables/initializer have
**not** been imported in this phase; this frontend supplies CDF dependencies,
not CDF buffer contents. GPU context load/save, post-tile feedback and lifetime
still depend on owner-provided resources and completion.

The first physical AV1 frame therefore remains blocked on an authorized GPU
owner backend and its validated resources/submission/completion path, plus the
Gen12 algorithm/kernel dependencies of the particular execution implementation.
Syntax preparation, temporal parameter references and grain reuse do not remove
those independent blockers.
