# VP9 compressed headers and known probability contexts

## Production behavior

`Sources/IntelMediaCore/Vp9CompressedHeader.cpp` implements the VP9 Boolean
reader, compressed-header syntax and probability update application. It reuses
the complete Phase II uncompressed-header parser, reference metadata, segment
derivation, tile spans and iHD probability initialization. No second VP9 picture
parser or decoder library is introduced.

`Vp9Frontend::prepareCompressed` is an additive entry with the same transaction
rules as `prepare`: a failure publishes neither a picture nor a pending syntax
candidate. The existing `prepare` entry retains its structural-only contract for
callers that deliberately inspect the uncompressed syntax. The production
DriverKit service's `PREPARE_VP9` handler uses `prepareCompressed` on the complete
transported frame. NativeVideoToolbox retains its previous decoder path.

The new parser handles the full compressed probability-header grammar within
the admitted VP9 P0/8-bit and P2/10-bit 4:2:0 subset:

- Transform mode, including lossless inference and `TX_MODE_SELECT` updates.
- Coefficient updates for the admitted transform sizes, plane types, reference
  types, coefficient bands and contexts.
- Skip, inter-mode, switchable interpolation and intra/inter probabilities.
- Single, compound and selectable reference modes, with sign-bias admission.
- Luma-mode, partition and motion-vector probability updates, including the
  separate high-precision branch.
- Terminated subexponential differential symbols, normative inverse remapping
  and absolute odd-valued motion-vector probability updates.

The bounded reader uses a fixed 64-bit reservoir and bytewise refills. It never
reads outside the declared compressed partition; it preserves libvpx's coder
lookahead/error semantics, checks the marker and rejects exhausted partitions.
The decoder's final padding need not be fully consumed. `bytesFetched` describes
reader prefetch, not an exact bit offset, consumed packet length or tile offset.

`Vp9Picture::entropy` contains parsed modes, update count, reader statistics and
an update record indexed by the existing 2048-byte iHD context layout. Zero means
unchanged. Differential entries contain the coded symbol plus one; motion-vector
entries contain the absolute probability. This representation can be parsed
without inventing an unknown prior frame context.

| iHD context bytes | Compressed-header meaning |
| --- | --- |
| 0–11 | Transform probabilities |
| 64–1647 | Four sets of coefficient probabilities, 396 bytes each |
| 1664–1666 | Skip probabilities |
| 1667–1803 | Inter modes, interpolation, references, luma modes and partitions |
| 1804–1872 | Motion-vector probabilities; absolute updates |
| 1920–2009 | Existing UV defaults; unchanged by this compressed header |
| 2010–2019 | Caller-owned segmentation tree/prediction probabilities |
| Other bytes | Existing reserved/padding layout; preserved |

`applyVp9ProbabilityUpdates` applies the record transactionally to an explicitly
supplied known context. It validates sizes, changed-byte locations, update count
and probability values before publishing the destination, including in-place
use. A differential update against a zero/unknown base returns
`Result::missing_reference`. It does not silently substitute defaults.

The service uses this operation for a prepared key frame: populate segmentation
probabilities, invoke the existing iHD key-context initializer and apply the
parsed compressed updates. `VP9_HEADER_CONTEXT` exports that bounded CPU record
for the pending transaction, labeled as **before tile decoding**. The resource
is cleared when the transaction ends. Inter/show-existing requests cannot obtain
a stale key context and return the applicable missing-reference/state error.

## Entropy and pixel ownership boundaries

The updated context is the input to tile decoding. A frame that refreshes its
context with `frame_parallel_decoding_mode=0` still needs actual decoder entropy
counts/adaptation before its completed context can be reused.
`requiresEntropyFeedback` identifies that condition; it is not a decoder or GPU
completion flag.

For frame-parallel streams, persistent context banks can in principle advance
using the signaled header updates. This phase does not implement that bank or
the full iHD partial-context save/restore execution. The existing iHD update
plan remains available as metadata. Inter context export is therefore not
implemented, including for streams where a future header-only bank would be
sufficient. Syntax commit never promotes an unadapted context into a supposedly
completed entropy state.

Eight syntax reference slots still contain dimensions/format metadata only.
They contain no pixels, IOSurface leases, GPU addresses or fences. Show-existing
has no compressed partition and sets `entropy.parsed=false`. Tile entropy,
motion compensation, transforms, reconstruction and output pixels remain the
decoder backend's responsibility. Even valid uncompressed and compressed
headers do not establish that tile payloads are decodable.

The iHD Gen12 HCP path normally consumes compressed picture data through the
owner's hardware pipeline. This CPU preparation API provides reusable bounded
syntax and resource inputs; it neither implements that HCP submission path nor
proves that Apple exposes it. The authorized owner-context/resource/submit/fence
interface remains a separate blocker.

## Source provenance and licenses

The selected algorithm source remains WebM libvpx commit
[`ae5ba64a703f7170b9f285615216de434ddaad48`](https://github.com/webmproject/libvpx/tree/ae5ba64a703f7170b9f285615216de434ddaad48).
The checkout used for the independent oracle was explicitly fetched at that
revision; a newer default-branch tip was not substituted for the pin.

| Selected source | Original SHA-256 | Adaptation |
| --- | --- | --- |
| [`vpx_dsp/bitreader.h`](https://github.com/webmproject/libvpx/blob/ae5ba64a703f7170b9f285615216de434ddaad48/vpx_dsp/bitreader.h) | `3473a2156222b8b789cf8aff174533536586ec0ac7201b69b57694456541c91f` | Boolean range update and end-of-input semantics; fixed-width state, no debug/decrypt dependencies |
| [`vpx_dsp/bitreader.c`](https://github.com/webmproject/libvpx/blob/ae5ba64a703f7170b9f285615216de434ddaad48/vpx_dsp/bitreader.c) | `2e89f06a6ab348948e52953a5386724824ca6e5eabdb7837e13e30667565a868` | Bounded bytewise refill; no unaligned word or endian helper |
| [`vp9/decoder/vp9_dsubexp.c`](https://github.com/webmproject/libvpx/blob/ae5ba64a703f7170b9f285615216de434ddaad48/vp9/decoder/vp9_dsubexp.c) | `da858e014dbea6c19e046577d96ecdbe8f1ec54710b7778b3fe951f484f38ee1` | Differential symbols and inverse mapping; map enumerated rather than copied as a table |
| [`vp9/decoder/vp9_decodeframe.c`](https://github.com/webmproject/libvpx/blob/ae5ba64a703f7170b9f285615216de434ddaad48/vp9/decoder/vp9_decodeframe.c) | `796aac2d4515aa4647dbd5aa59f370d5c6d7a7295eda26803ae74a0475333fd2` | Selected compressed-header update grammar; records updates instead of modifying a libvpx decoder |

The upstream BSD license is byte-identical to the already retained
`media_libvpx.LICENSE`. The exact upstream `libvpx.PATENTS` and `libvpx.AUTHORS`
are now retained separately. They are distinct from iHD's bundled older
`media_libvpx.PATENTS`/`AUTHORS`, which remain with their original imports.
In particular, the bundled older patent text describes VP8, so it must not be
misidentified as the upstream VP9 grant. These notices do not certify third-party
patent rights. No full libvpx decoder source/library is linked into the product.

## Independent software evidence

`Tests/vp9_compressed_tests.cpp` executes the production parser and update
application, then compares every context byte with separately compiled pinned
libvpx results. The external reference decoder was built with:

```sh
./configure --target=generic-gnu --disable-vp8 --disable-vp9-encoder \
  --disable-examples --disable-tools --disable-docs --disable-unit-tests \
  --enable-vp9-highbitdepth
make -j4
```

An observation-only patch captured `FRAME_CONTEXT` immediately before and after
the original `read_compressed_header`. Its actual Boolean reader, probability
updates and tile decoder were unchanged. Named fields were serialized into the
iHD context layout, with unused/reserved bytes zeroed. Each oracle record is
4096 bytes: 2048 before-header bytes followed by 2048 after-header bytes. The
reference decoder then completed software decoding of the original picture.
For the next inter frame, the captured base therefore includes the reference
decoder's real prior processing, not state guessed by IntelMediaBridge.

The existing 1080p key fixture and two new four-frame sequences cover nine real
frames. P0 uses frame-parallel decoding; P2 uses nonparallel adaptation. Both
sequences include inter frames and actual motion-vector probability updates.
The new inputs were generated by Debian FFmpeg 7.1.6 and libvpx 1.15.0:

```sh
ffmpeg -f lavfi -i testsrc2=size=128x96:rate=30 -frames:v 4 \
  -c:v libvpx-vp9 -deadline good -cpu-used 4 -threads 1 -row-mt 0 \
  -frame-parallel 1 -lag-in-frames 0 -auto-alt-ref 0 -g 16 \
  -f ivf vp9-video-p0.ivf

ffmpeg -f lavfi -i testsrc2=size=128x96:rate=30 -frames:v 4 \
  -vf format=yuv420p10le -c:v libvpx-vp9 -profile:v 2 \
  -deadline good -cpu-used 4 -threads 1 -row-mt 0 -frame-parallel 0 \
  -lag-in-frames 0 -auto-alt-ref 0 -g 16 -f ivf vp9-video-p2.ivf
```

| Retained fixture | SHA-256 |
| --- | --- |
| `vp9-video-p0.ivf` | `57b2984e38388768df16c07c14782cfc290f12832274d8e39eadf0a42a06cce0` |
| `vp9-video-p2.ivf` | `c0f4f880153e0a6a95a73387618e0f4732d65247df4ef395ae8249b13dda35bb` |
| `vp9-key-probability-oracle.bin` | `90b722adc72abf0bd84cd81bdf91ff75c3357c0133f06533c87f6efa168ffd85` |
| `vp9-video-p0-probability-oracle.bin` | `c6954aa6f3fafb998a6b5ecd2114073091235002e3358652e24b47aa76aaeacd` |
| `vp9-video-p2-probability-oracle.bin` | `e5bc29b091f933f58f164b9605fcfce25ebc854415bcc2534bb20af60f417a16` |

Three additional compressed-header-only fixtures were encoded with the original
libvpx `vpx_writer` and `encode_term_subexp`, then parsed by its original
`read_compressed_header` with a known 128-valued probability base. They cover
`TX_MODE_SELECT`, all transform sizes, all reference modes, optional high-precision
motion vectors and differential-code boundaries. They are intentionally not
complete encoded pictures. The independent after-context FNV-1a digests for
single/compound/select modes are `5d12966840b7426b`, `0bd12c15527842f2` and
`07c6d96df7667ebf`; the shared before-context digest is `67f3b62adbb192a5`.

All 65,025 combinations of base probability 1–255 and differential symbol
0–254 are additionally compared with the original `inv_remap_prob` through its
independent FNV-1a digest `5b4d447fd2f0faa6`. FNV is a regression checksum only.
Partition truncations, a damaged partition accepted by structural-only
preparation, unchanged outputs on failure, in-place update, invalid reserved
updates, missing bases, show-existing, cancellation, flush and EOS are covered.

A temporary mutation moved the motion-vector probability start from byte 1804
to 1805. It compiled successfully but failed the real inter-frame oracle's
byte-for-byte context comparison. The mutation was not retained. This checks
that the test detects a plausible iHD layout error at the consumer, rather than
only asserting parser success or the same layout constant in two places.

The standalone suite passed GCC 14.2 with strict warnings and ASan/UBSan
(`detect_leaks=0`, matching the executor limitation). Full build/CI qualification
is recorded separately in [QUALITY.md](QUALITY.md). These checks establish
implemented and software-tested compressed-header preparation. They do not
establish runtime activation, decoding by Intel hardware, correct product
pixels, physical validation on the Acer or performance targets.
