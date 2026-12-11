# Codec capabilities and compatibility

The Intel column describes pinned iHD source support, **not this Darwin backend**.
The product is specialized to PCI 8086:46A3 and never infers engine availability
from that identifier alone. Sources: [Intel map](INTEL-SOURCE-MAP.md),
[existing implementation map](EXISTING-MEDIA.md),
[iHD media features at the pinned revision](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/docs/media_features.md).

| Codec/profile | Intel source basis | Implemented in IntelMediaBridge | Physical result on target |
| --- | --- | --- | --- |
| VP9 Profile 0, 8-bit | TGLx includes ADL-P; hardware decode path exists upstream | Superframe/prefix inspection; probability context algorithms; NV12 surfaces | Not tested; decode backend unavailable |
| VP9 Profile 2, 10-bit | TGLx decode to P010 upstream | Prefix/profile inspection and probability contexts; P010 surfaces | Not tested; decode backend unavailable |
| AV1 Main, 8-bit | Gen12/TGLx Full-Feature path upstream | OBU framing and Main sequence inspection; NV12 surfaces | Not tested; decode backend unavailable |
| AV1 Main, 10-bit | Gen12/TGLx Full-Feature path upstream | OBU/sequence inspection; P010 surfaces | Not tested; decode backend unavailable |
| VP8 | Intel public matrix restricts TGLx VP8 to TGL; some ADL-P inherited flags conflict | No admission or decoder advertised | Not supported by this product; further proof needed |
| H.264/AVC | Existing Apple/WhateverXe route, reported working by user | No replacement or modification; no new bridge decoder | Existing user report; no new regression run |
| HEVC Main/Main10 | Existing Apple/WhateverXe route, reported working by user | No replacement or modification; no new bridge decoder | Existing user report; no new regression run |

1080p and 3840×2160 are accepted software geometry bounds. 4K30/4K60, sustained
throughput, frame loss, power efficiency and ten-minute stability are **unmeasured**.
The target's 1080p displays do not prevent offscreen 4K decoding once a backend
exists. No 12-bit, AV1 encode, Metal, Vulkan, VEBox/SFC processing, scaling,
colorspace conversion or HDR feature is advertised.

## Application compatibility

| Consumer | Current integration |
| --- | --- |
| `intelmediabridgectl` | Authorized IOKit/DriverKit ABI client; CPU inspection/probability operations only |
| `intelmedia-bench` | Portable inspection/comparison; macOS hardware-required service probe |
| Existing AMA player | Not changed: no functioning new decode backend exists for it to consume |
| FFmpeg | Reference source/tool, not linked or supplied as a substitute decoder |
| MediaExtension/VideoToolbox | Integration researched; no decoder registered |
| Safari/Chrome/Firefox | No IntelMediaBridge compatibility claim |

An operating-system framework property saying “hardware” would not, by itself,
qualify any row above. The [physical protocol](../Benchmarks/README.md) requires
independent evidence and correct output.
