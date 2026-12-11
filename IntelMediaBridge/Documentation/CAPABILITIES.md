# Codec capabilities and compatibility

This matrix describes the Phase II source. Build evidence is recorded separately
in [QUALITY.md](QUALITY.md); **no physical codec result on the Acer is available**.
The Intel source basis is documented in [INTEL-SOURCE-MAP.md](INTEL-SOURCE-MAP.md).

| Codec/profile | Implemented behavior | Remaining limit |
| --- | --- | --- |
| VP9 P0, 8-bit | Full uncompressed picture header, stateful references/segments/loop filter/quantization, tile envelopes, iHD probability update plan; native hardware-required VideoToolbox executor and NV12 export | Native support conditional; compressed-header entropy/tile decoding delegated to native stack; no physical first frame qualified |
| VP9 P2, 10-bit | Same portable picture preparation and 10-bit dequantization; P010 surface layer | Native executor intentionally rejects P2; no physical execution |
| AV1 Main, 8/10-bit | Complete sequence flags; reduced-still key frame headers, tiles, segmentation, CDEF/restoration/super-resolution and film-grain parameters | No temporal/inter frame decoder, entropy/CDF execution, grain synthesis or hardware backend |
| VP8 | No admission or decoder advertised | Not supported by this product |
| H.264/HEVC | Existing Apple/WhateverXe route untouched | User previously reported working; no new physical regression run |

The conditional native path consumes an existing OS decoder. It does not add
VP9 capability to a driver which lacks it and does not execute the ported iHD
picture commands. 1080p/4K software bounds are not throughput results; 4K30,
4K60, dropped frames, power and sustained memory stability remain unmeasured.

| Consumer | Current integration |
| --- | --- |
| `intelmediabridgectl prepare-vp9` | Complete frames over actual DriverKit IPC; syntax transactions only |
| `intelmediabridgectl decode-vp9` | Real dext preparation then conditional native P0 visible-key decode/export; authorized activation required; unqualified on target |
| `intelmedia-bench` | Portable inspection/preparation, raw comparison, old custom-backend negative probe |
| FFmpeg | Independent offline reference generator; not linked as a product fallback |
| VideoToolbox | Native decoder consumer; no custom decoder registration |
| Existing AMA player, MediaExtension and browsers | No new integration or compatibility claim |

Hardware selection, a callback and correct pixels are distinct evidence. A
qualified claim additionally needs actual target identity and independent engine
observations correlated with the operation. See [the protocol](../Benchmarks/README.md).
