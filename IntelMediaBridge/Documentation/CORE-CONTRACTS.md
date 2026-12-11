# Core implementation contracts and test boundaries

## What the Core actually implements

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
The remaining uncompressed header, compressed probability updates, segmentation
state, tile data and decoded output are not validated. A successful result
therefore means `prefix_inspection_ok`, never `frame_decodable`.

Parsing does not change references. `commitVp9References` is a separate
metadata bookkeeping operation to be called only after a real backend confirms
completion and output validity. In the current product there is no such
hardware backend; tests explicitly model that prerequisite. This helper owns
no surface handles and cannot prove physical completion.

`splitVp9Superframe` validates both index markers, each nonempty frame size,
the sum against the actual packet, maximum eight frames and the one-to-four-byte
length encoding. It returns spans into the caller-owned input without copying.
It does not validate payload syntax. A payload ending with a superframe marker
must carry the valid index; otherwise it is malformed, consistent with libvpx's
`vp9_parse_superframe_index` contract.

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
unsupported. There is no AV1 frame-header parser, reference manager, tile
decoder or film-grain implementation. Reading the film-grain flag is metadata
inspection only.

All functions use fixed-capacity output structures and no dynamic allocation.
Input packets are bounded at 64 MiB. Outputs remain unchanged on failure.
Callers must retain the input for as long as any returned spans are used.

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

## Real encoded prefix fixtures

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

## Test scope and omissions

Core tests cover both valid 8/10-bit formats, reference-prefix admission,
explicit state commit, all prefix/sequence truncations, malformed markers,
length overflows, unsupported profiles, unknown references and bounded OBU
capacity. They execute production code without backend mocks. The single
reference-state commit prerequisite is explicitly modeled, not reported as a
decode completion.

These tests do not execute compressed-frame decoding, hardware commands,
IOSurface coherency, GPU faults, DriverKit installation, WindowServer behavior,
10-minute playback or physical power/thermal measurements. No FPS, energy,
zero-copy or hardware-validation conclusion follows from their passing.
