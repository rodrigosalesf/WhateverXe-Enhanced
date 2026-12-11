# Core implementation contracts and test boundaries

Phase III extends the preserved Phase II contracts at
`e979495e7f0eefa0e46faab20f51b49d68e349b0`. Historical fixture/oracle records below
remain valid for their stated scope. Current preparation includes compressed
VP9 headers and AV1 temporal video syntax; neither supplies decoded pixels.

## What the Core actually implements

### VP9 probabilities and picture preparation

`Vp9Probability.cpp` ports Intel iHD 26.3.5's real VP9 probability-buffer
initialization. It writes the 2048-byte layout consumed by that Intel path.
It preserves the ten caller-owned segmentation probability bytes at offsets
2010–2019. A full initialization zeroes other reserved/ignored fields. A
partial reset reproduces upstream's update behavior and does not erase
inter-only fields when resetting to key-frame defaults. No GPU work is emitted.

`inspectVp9` parses the uncompressed-header **prefix** through coded/render
dimensions. It supports Profile 0 / 8-bit and Profile 2 / 10-bit 4:2:0,
key/intra-only/inter headers, `show_existing_frame` and reference-derived
dimensions. It rejects missing, mismatched or invalid reference metadata.
That existing API retains its prefix-only contract: success means
`prefix_inspection_ok`, never `frame_decodable`. Phase II builds on it with
`Vp9Frontend` in `Vp9Decode.cpp`; callers needing picture preparation must use
that stateful API instead of treating the prefix inspector as a full parser.

`Vp9Frontend::prepare` parses the complete uncompressed header within the
admitted P0/8-bit and P2/10-bit 4:2:0 subset. It retains context/reset flags,
interpolation and motion-vector controls, loop-filter deltas, quantization,
segmentation features and probabilities, tile layout, compressed-header bounds
and per-tile spans. It derives the eight segment quantizers/filter levels and
the picture/reference metadata needed by an iHD-style consumer. Four normative
WebM 8/10-bit dequantization arrays supply the quantization scales.

The port of iHD's `DetermineInternalBufferUpdate` produces a
`Vp9ProbabilityPlan`: context selection, segment-map reset, pending full/partial
probability reset, segmentation-probability copy and inter-probability
save/restore decisions. These are CPU decisions only. No probability buffer is
written, saved or restored on the GPU, and no decoded entropy feedback is
invented. The existing probability initializer remains a separate operation.

Syntax state includes eight reference slots, persistent filter/segmentation
data, resolution transitions, `show_existing_frame`, coded-frame and display
indices. Its transaction contract is:

| Operation | State effect |
| --- | --- |
| `prepare` / `prepareCompressed` | Produces one pending candidate and a monotonically increasing serial; committed references remain unchanged. The second entry also parses compressed-header updates. Rejects a second pending frame or work after EOS. |
| `commitSyntax` | Accepts only the pending serial and advances syntax metadata. An analysis client may commit after preparation; a decoder client must wait for its real backend's successful completion and output validation. |
| `cancel` | Discards the matching pending candidate without changing committed references. |
| `flush` / `seek` | Discard references, pending preparation and EOS; advance the epoch. The backend must drain/cancel its own work separately. |
| `endOfStream` | Requires no pending candidate and rejects subsequent preparation until flush/seek. |

`commitVp9References`, retained from Phase I and used internally for candidate
state, only copies reference metadata. Neither that helper nor `commitSyntax`
owns decoded surfaces or constitutes a GPU completion fence. Serial numbers,
epochs and display indices describe the syntax stream, not engine operations.

The Phase II `prepare` entry preserves its structural contract: partition
lengths, nonempty tiles, byte alignment and the arithmetic-coder marker. Phase III
adds `prepareCompressed`, used by the production dext `PREPARE_VP9` handler. It
also parses transform/reference modes and coefficient, skip, inter/intra, mode,
partition and motion-vector probability updates with a bounded Boolean reader.
The selected libvpx algorithm adaptations retain their notices and pinned
provenance in [VP9-COMPRESSED-HEADERS.md](VP9-COMPRESSED-HEADERS.md).

`applyVp9ProbabilityUpdates` applies the parsed record to an explicitly known
2048-byte iHD-format context. Differential updates with an unknown/zero base
reject; no prior entropy state is guessed. For a prepared key frame the service
uses the existing iHD initializer, preserves signaled segmentation probabilities
and applies the compressed updates. `VP9_HEADER_CONTEXT` exposes the result
only for that pending transaction, labeled before tile decoding. Commit/cancel
clears it; inter/show-existing cannot retrieve a stale key context.

Persistent inter-context banks and post-tile entropy adaptation remain absent.
`requiresEntropyFeedback` records when refresh requires actual tile feedback;
syntax commit does not manufacture it. Tile entropy, reconstruction and pixels
are still backend work. Even both parsed headers do not prove that a frame is
decodable. An iHD owner backend must bind resources, execute probability state
operations, submit decode and collect real completion/entropy state.

`splitVp9Superframe` validates both index markers, each nonempty frame size,
the sum against the actual packet, maximum eight frames and the one-to-four-byte
length encoding. It returns spans into the caller-owned input without copying.
It does not validate payload syntax. A payload ending with a superframe marker
must carry the valid index; otherwise it is malformed, consistent with libvpx's
`vp9_parse_superframe_index` contract.

### AV1 sequence, preserved still API and temporal video state

`inspectAv1Obus` validates the low-overhead OBU envelope: forbidden/reserved
header bits, extension reserved bits, length-limited LEB128, payload bounds and
zero-length temporal delimiters. It accepts at most 64 OBUs per packet and
rejects unsupported spatial/temporal layers, unknown reserved types and OBUs
without explicit sizes. Annex B is not implemented. Returned spans do not own
the caller's memory.

`inspectAv1Sequence` handles `sequence_header_obu` syntax for Main 8/10-bit
4:2:0, including timing/model fields, dimensions, screen-content/order-hint
flags, color configuration, film-grain-present flag and required trailing bits.
The initial subset admits one operating point with idc zero and dimensions up
to 8192. Monochrome, other profiles and multiple operating points are explicitly
unsupported. `parseAv1DecodeSequence` preserves this admission contract and
retains timing/model values, frame-ID lengths, tool flags and color parameters
used by the still and video frame-header consumers, rather than just skipping
those bits.

The preserved Phase II `prepareAv1StillFrame` parses a self-contained low-overhead packet with
`reduced_still_picture_header=1`, a sequence header, and either `OBU_FRAME` or a
standalone `FRAME_HEADER` followed by contiguous `TILE_GROUP` OBUs. The complete
uncompressed header is parsed for this explicitly admitted key-frame subset:
dimensions/superresolution/render size, screen-content/intrabc controls,
uniform or nonuniform tile geometry, quantization/matrices, segmentation,
delta-Q/LF, loop filter, CDEF, restoration, transform mode and fresh film-grain
parameters. Inferred fields are fixed by the subset: intra/key, shown frame,
refresh all reference slots, no reference-dependent syntax and no frame-end
CDF adaptation.

`parseAv1TileGroup` validates the supplied geometry, contiguous tile order,
range limits, zero byte-alignment bits, little-endian tile-size fields and
payload bounds. `OBU_FRAME` must contain the complete tile range. Missing,
duplicate or reordered groups are rejected. Film-grain parsing validates point
counts, strictly increasing point values, 4:2:0 chroma-point consistency, and
retains AR coefficients and scaling parameters; it does not synthesize grain.

Phase III `Av1Frontend` shares those parsers and adds transactional Main 8/10-bit
video preparation. It handles key/inter/intra-only/switch headers, eight syntax
reference slots, explicit and short reference signaling, wrapping order hints,
frame IDs and delta validation, show-existing admission, primary-reference
parameter inheritance, film-grain reuse, sequence changes and dynamic dimensions.
A new/changed sequence requires a shown key frame in the same packet. Flush/seek
discard sequence and references, clear EOS and advance the epoch; serials remain
monotonic. One complete frame or show-existing header is admitted per packet.

CDF state is a dependency record: default or reference source, slot/serial,
adaptation policy and context-update tile. `entropyStateAvailable` remains false.
Neither default CDF bytes, decoded adaptive contexts, segment-ID maps, temporal
motion fields nor pixel references are supplied. A valid syntax slot does not
establish the existence of those decoded resources.

The still-frame API continues to reject non-reduced sequences; callers use
`Av1Frontend::prepare` for video. Nonidentity global motion, redundant headers,
tile lists, multiple frames per packet, sequence-only setup, Annex B and multiple
layers remain unsupported. Metadata/padding and tile entropy stay opaque.
Full admission, lifecycle and independent fixture evidence are recorded in
[AV1-VIDEO.md](AV1-VIDEO.md). Preparation and grain-parameter reuse perform no
tile decoding, grain synthesis or pixel output.

### Bounds, ownership and native backend boundary

Core parsing uses fixed-capacity output structures and no dynamic allocation.
Parsing failures leave output objects and committed syntax state unchanged.
All returned spans borrow the input; callers retain it for the entire period
those spans are used.

| API | Bounds |
| --- | --- |
| Existing inspectors and superframe splitter | 64 MiB input; dimensions up to 8192; VP9 superframe index up to eight frames; AV1 up to 64 OBUs. |
| `Vp9Frontend` | One complete frame per preparation, at most 32 MiB; dimensions up to 8192; at most 256 tiles; uncompressed-header byte count at most 255 for the iHD-compatible picture field. Split superframes first. |
| AV1 still preparation | 64 MiB packet; 64 OBUs; dimensions up to 8192; at most 64 tile columns, 64 tile rows and 512 tiles total. |
| `Av1Frontend` video preparation | 32 MiB packet; one complete frame/show-existing header; 64 OBUs; dimensions up to 8192; 64 tile columns/rows and 512 tiles total. |
| Production dext sessions / KPI resource planning | VP9/AV1 maximum 3840×2160; 32 MiB/frame, 64 MiB/client and 128 MiB/process for transported frame bytes. |

DarwinMediaKPI owns those real CPU frame allocations and their client/process
reservations. After preparation, the service invokes selected iHD Gen12 scratch
sizing: eleven VP9 resources or AV1 segment-ID/temporal-MV sizes. Plans are bound
to session, epoch and transaction; show-existing needs no new scratch.
`RESOURCE_PLAN` is advisory metadata, not allocated storage. See
[DARWIN-MEDIA-KPI.md](DARWIN-MEDIA-KPI.md) for ABI selectors 14–17, lifetime and
the explicit unavailable owner services.

The separate macOS HAL class `NativeVp9Decoder` uses public VideoToolbox. It
does not consume the iHD probability buffers/plan and does not implement MOS,
HCP command submission or custom GPU resource import. The product client first
requires authorized dext preparation, then the native class independently
prepares the immutable compressed bytes it will submit. Native decode requires
hardware selection and matching target accelerator identity; success requires
the actual matching callback and a validated, retained NV12 output buffer.
Its syntax state commits only after those checks.

That native path currently admits visible P0/8-bit frames, requires a key frame
first and rejects hidden frames or configuration changes. The CLI first-frame
command is narrower: one visible key frame. Core P2 syntax admission does not
enable native P2 decoding. OS selection and a callback are separate from
independent content comparison or physical engine observation. The custom
iHD/MOS owner backend remains blocked; see
[COOPERATIVE-BACKEND.md](COOPERATIVE-BACKEND.md).

## Independent probability oracle

The original `CodechalDecodeVp9::ContextBufferInit` and `CtxBufDiffInit` at iHD
commit `1b5e6626308a50878b2cd593f7fddc63902597bd` were compiled separately with
only MOS memory/status/assert wrappers and the enclosing class declarations
replaced by trivial host build equivalents. Their loops, constants and writes
were unchanged. With a 2048-byte input filled with `0xA5`, the FNV-1a 64-bit
digests of the resulting whole buffers were:

| Context | FNV-1a 64-bit result |
| --- | --- |
| Inter defaults | `6c38531c65760ab7` |
| Key-frame defaults | `6e1e9dd29226b9aa` |

These are independent golden data from the upstream implementation, not values
generated from the port under test. FNV is used only as a regression checksum,
not as an authenticity/security mechanism. Imported-source SHA-256 hashes are
recorded separately in the dependency lock.

The test also checks preservation of segmentation bytes, no write on short
destination, tail canaries, key partition values and partial reset behavior.

The Phase II probability-plan oracle separately compiled the original
`DetermineInternalBufferUpdate` from the same pinned iHD revision with inert
host wrappers. Its nine decision fields across ten sequential state transitions
are embedded in `vp9_decode_tests.cpp`. The cases exercise key/inter/intra-only,
error resilience, context reset and deferred segmentation-probability copies.
They validate the selected CPU algorithm, not the execution of its GPU updates.

## Phase I real encoded prefix fixtures (preserved)

Fixtures are actual encoder output from a generated black image. Generation
used Debian FFmpeg **7.1.6-0+deb13u1**, gcc 14 build, libvpx VP9 and libaom AV1.
This software encoding creates parser test inputs; it is not decode acceleration
or a product fallback. Complete IVF artifacts were generated locally; only the
small inspected prefixes/sequence payloads are embedded in `core_tests.cpp`.

```sh
ffmpeg -f lavfi -i 'color=c=black:s=1920x1080:r=60' -frames:v 3 \
  -c:v libvpx-vp9 -deadline realtime -cpu-used 8 -f ivf vp9-1080p.ivf
ffmpeg -f lavfi -i 'color=c=black:s=1920x1080:r=60' -frames:v 2 \
  -c:v libaom-av1 -cpu-used 8 -f ivf av1-1080p.ivf
ffmpeg -f lavfi -i 'color=c=black:s=3840x2160:r=60' -frames:v 1 \
  -vf format=yuv420p10le -c:v libvpx-vp9 -profile:v 2 \
  -deadline realtime -cpu-used 8 -f ivf vp9-4k10.ivf
ffmpeg -f lavfi -i 'color=c=black:s=3840x2160:r=60' -frames:v 1 \
  -vf format=yuv420p10le -c:v libaom-av1 -cpu-used 8 -f ivf av1-4k10.ivf
```

| Complete generated file | SHA-256 |
| --- | --- |
| vp9-1080p.ivf | `038ae2e38af1bcb21961dd84d7251d4cbf0f86bdbbab410623cab52e4ae5e560` |
| av1-1080p.ivf | `8fd338115c6554b801eec202612e02b08ca5eb997091983f975655fd5d97ea2e` |
| vp9-4k10.ivf | `2745827144a35a2a261898a888ee9ea69df2f26e4c0ba63bb3fa848b62e12230` |
| av1-4k10.ivf | `99e0bba5e727072c9c37865b6c3391a40a23da9284d84b1cda222785d6f7bce9` |

Codec library/version/threading changes can change compressed bytes. The fixed
embedded prefixes remain the test inputs and expected dimensions/profiles
come from the encoder request. Full IVF bytes are not required by these tests.

## Phase II complete-header fixtures and mutation check

`vp9_decode_tests.cpp` embeds complete FFmpeg 7.1.6/libvpx key, inter and 10-bit
frames, with field expectations checked against FFmpeg `trace_headers`.
Additional synthetic headers exercise segmentation persistence, resets,
resolution changes and tile boundaries. Their dummy entropy bytes are not
encoded pictures and are never presented as a successful decode.

`av1_decode_tests.cpp` embeds six complete low-overhead AV1 packets produced by
FFmpeg **7.1.6**, libaom **3.12.1**, with `-still-picture 1 -threads 1`.
The base command used a generated black image, `-frames:v 1 -c:v libaom-av1
-cpu-used 8 -f obu`; the table records the differing inputs/options. Expected
fields, header-bit counts and tile offsets were checked independently using
`ffmpeg -i FILE -c:v copy -bsf:v trace_headers -f null -`. Libdav1d **1.5.1**
decoded all six original packets separately. That check establishes fixture
validity; the production Core test still only parses parameters and spans.

| Embedded fixture | Encoder input / additional options | Bytes | SHA-256 of complete OBU packet |
| --- | --- | --- | --- |
| `black8` | Black 64×64 | 25 | `746792d9b2cdf4bca5bd082555f7f7a6c78d334be39aca72bc9a27a3db62bab9` |
| `black10` | Black 128×128; `-vf format=yuv420p10le -tiles 2x2` | 45 | `212c34a822cdc55549dc8aee9c67ec944e3e123ac0df5b4f501b3ce86abef829` |
| `lossless` | Black 64×64; `-crf 0` | 24 | `0bbc2283d5eb81b213a59bf41c2a6238b8e661abbf87afe6cb0983378248908f` |
| `grain` | Black 64×64; `-aom-params film-grain-test=1` | 136 | `a64f1b17403c2942fd2a0180d7f2ea926447dc30b912484f03f71f591426f764` |
| `sixTiles` | Black 384×192; `-tiles 3x2` | 70 | `65b7cd23e21c153e53d99a9668640737f044884ef9761316c9e9b8b74192210a` |
| `pattern` | `testsrc2`, 128×128; `-cpu-used 4 -aq-mode 1 -aom-params enable-qm=1` | 1035 | `d50ed031d80a76549e8c8cf3fc8d7bc585adc4332d0d8e7427c7b730a580e83f` |

The six-tile encoder fixture uses uniform spacing with three actual columns;
nonuniform spacing is exercised separately by a synthetic syntax fixture.
Further AV1 tests cover all packet truncations, retained sequence fields,
split frame-header/tile-group envelopes, bad alignment, overflowing tile sizes,
missing/duplicate groups, invalid grain counts/order and unchanged outputs on
failure. Altering a tile's opaque entropy can still pass preparation, which
explicitly tests the boundary of the contract.

For the AV1 tile-order contract, a temporary production-source mutation removed
the `group.first != expectedFirst` check. It compiled but failed the assertion
that rejects a packet missing its initial tile group. The unmodified test
passed; the mutant was not incorporated. This demonstrates that the negative
test detects the specific continuity rule, not just fixture framing success.

## Phase III additional independent evidence

The compressed-header suite compares all context bytes with separately compiled
pinned libvpx observations for nine real frames: the existing key fixture and
four-frame P0/P2 sequences. The P2 oracle includes actual reference-decoder
adaptation between frames; those bytes are fixture inputs, not product entropy
feedback. Additional independently encoded header cases and the exhaustive
differential-remapping digest cover branches not exercised by those sequences.
The detailed provenance and mutation check are in
[VP9-COMPRESSED-HEADERS.md](VP9-COMPRESSED-HEADERS.md).

The AV1 video suite adds independently traced and libdav1d-decoded key/inter
packets, 8/10-bit tiles, IDs, short references, order-hint wrap, show-existing
and grain reuse. Grammar-only state cases are identified separately from valid
encoded fixtures. The HAL AV1 suite exercises full transport, preparation,
resource-plan query and syntax lifecycle through production dispatch. The KPI
suite checks real CPU allocation/accounting, concurrent quotas, source-oracle
sizing and existing Surface consumers. None substitutes a simulated completion
for an absent GPU backend.

## Test scope and omissions

The existing Core tests retain 8/10-bit prefix/sequence admission, reference
metadata, probability initialization, malformed markers, length bounds and
unsupported-format coverage. The additional VP9 and AV1 suites execute the
production preparation paths described above. Successful syntax commits in
these tests model an analysis stream, never a GPU completion.

Historically, the Phase II **seven portable CTest suites** passed locally with GCC 14.2 and ASan/UBSan
(`detect_leaks=0` because of the executor's ptrace limitation). This is local
software evidence. Phase II macOS compilation, native tests, Clang analysis and
Debug/Release CI48719104317 subsequently passed at c0dbc2c33b16, including
8 native/software suites per configuration. See QUALITY.md for exact gates and
remaining runtime limits; the historical Phase I CI remains separate.

Phase III has **eleven portable CTest suites passing locally with ASan/UBSan**
and `detect_leaks=0`; local leak-check success is not claimed. Its macOS
Debug/Release compilation, native suites and analysis are tracked by exact
source commit and CI run in [QUALITY.md](QUALITY.md). Activated-dext/client
runtime and Acer execution remain unqualified. The
previously verified Phase II head is `e979495e7f0eefa0e46faab20f51b49d68e349b0`
with [CI48720067578](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48720067578).
That CI does not qualify the new Phase III sources. See
[PROGRESS.md](PROGRESS.md) for revision-specific status.

These tests do not execute compressed-frame decoding, hardware commands,
IOSurface coherency, GPU faults, DriverKit installation, WindowServer behavior,
10-minute playback or physical power/thermal measurements. No FPS, energy,
zero-copy or hardware-validation conclusion follows from their passing.
