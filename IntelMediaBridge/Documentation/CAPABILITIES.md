# Codec capabilities and compatibility

The codec/execution capabilities remain those of **0.3.0**; version **0.3.1** adds identity and signing corrections without enabling an iHD backend. Historical SDK/software qualification is at
`b75946e88f9a4656c7ec600090b886a40cc44e03` in
[CI 48724390097](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097).
All 11 portable suites and 12 native/software suites per macOS configuration
passed; DEBUG/RELEASE x86_64 products and analysis passed their retained gates.
[QUALITY.md](QUALITY.md) records the exact evidence and its boundaries.
**No activated dext, native decoded output or physical codec result on the Acer
is qualified.** Preparation, native decoder availability and custom iHD
execution remain distinct.

| Codec/profile | Implemented preparation | Execution and remaining limit |
| --- | --- | --- |
| VP9 P0, 8-bit | Full uncompressed and compressed probability headers; persistent syntax references/segments/filter/quantization; tiles; iHD probability decisions; known key context updated before tiles; eleven scratch requirements | Conditional NativeVideoToolbox P0/NV12 route preserved; custom iHD owner unavailable; no physical first frame qualified |
| VP9 P2, 10-bit | Same portable compressed/uncompressed preparation, 10-bit dequantization and resource sizing; P010 surface metadata | Native executor still rejects P2; persistent inter entropy context and custom execution unavailable |
| AV1 Main, 8/10-bit | Preserved reduced-still plus bounded key/inter/intra-only/switch video syntax; temporal metadata, IDs/order hints, reference selection, segmentation/filter/grain reuse, tiles and resolution/sequence transitions; CDF dependency plan and selected temporal sizing | Nonidentity global motion and documented packet/layer modes reject; CDF bytes/adaptation, grain synthesis, pixels and physical backend absent |
| VP8 | No admission or decoder advertised | Not supported by this product |
| H.264/HEVC | Existing Apple/WhateverXe route unchanged | Previously reported working by the user; no new physical regression run |

Core accepts only the documented P0/P2 or Main 4:2:0 subsets. Target HAL/client
and resource planners are bounded to 3840×2160, with 32 MiB per transported frame;
those limits are not throughput measurements. The retained standalone Core
syntax bounds can be larger. 4K30/4K60, dropped frames, power and sustained memory
use remain unmeasured.

## Production interfaces

| Consumer or interface | Current implementation | Qualification boundary |
| --- | --- | --- |
| `intelmediabridgectl kpi-status` | Queries KPI version/domain, configured target and missing owner capabilities over DriverKit | Signed client and activated service required; configured target is not detected physical identity |
| `intelmediabridgectl prepare-vp9` | Transfers complete frames through the existing dext service; compressed/uncompressed preparation and syntax transactions | Produces parameters, not decoded frames |
| `intelmediabridgectl prepare-av1` | Transfers one low-overhead AV1 frame packet at a time; prepares video state and queries its selected scratch requirement before committing syntax | CDF source is metadata; output explicitly reports unavailable entropy/pixels/GPU allocation |
| `RESOURCE_PLAN` ABI selector | Transaction-bound VP9 or selected AV1 scratch sizes; zero new scratch for show-existing | CPU sizing, not allocation/import or a command buffer |
| `VP9_HEADER_CONTEXT` ABI selector | Known key defaults plus parsed updates in a bounded 2048-byte record, labeled before tiles | Inter/show-existing context export unavailable; no completed entropy or surface reference |
| `intelmediabridgectl decode-vp9` | Actual dext preparation then separately identified conditional native visible-key P0 decode/export | Authorized activation and native support required; not exercised on the Acer |
| `intelmedia-bench` | Portable VP9 compressed and AV1 video preparation, raw frame comparison and explicit no-custom-backend controls | Software inspection/reference tool; no fallback decoder |
| FFmpeg | Independent offline fixture/reference generator; not linked into the product | No new automatic decoder integration |
| VideoToolbox | Preserved native decoder consumer | No custom iHD decoder registration or added OS capability |
| MediaExtension, existing AMA player and browsers | Architecture and public integration requirements studied | No implementation or product compatibility claim |

The service still reports `hardware_codec_mask=0` and `decoded_frames=0` for its
custom owner path. Its `FRONTEND_CAPS` revision is 2, advertising VP9/AV1
**preparation** while preserving ABI-1 record sizes and existing selectors.
KPI status exposes eight missing owner obligations rather than presenting
probability/resource availability as hardware support.

DarwinMediaKPI's CPU memory/lifetime and linear metadata APIs are consumed by
HAL and Surface. A CPU pointer is not a physical, DMA or GPU address, and a
native surface retains its existing public CoreVideo/IOSurface ownership.
GmmLib tiling/CCS and owner VM/submission remain unavailable. Details are in
[DARWIN-MEDIA-KPI.md](DARWIN-MEDIA-KPI.md) and
[MOS-GMMLIB-INTEGRATION.md](MOS-GMMLIB-INTEGRATION.md).

## Evidence required for new hardware capability

Accepted syntax, prepared resources, selected hardware properties and callbacks
are different observations. Physical qualification must correlate the actual
submitted operation, its real completion, the target accelerator identity,
independent engine observations and correct output compared with an independent
decoder. NativeVideoToolbox results remain attributed to NativeVideoToolbox.
See the [physical protocol](../Benchmarks/README.md),
[VP9 contract](VP9-COMPRESSED-HEADERS.md), [AV1 contract](AV1-VIDEO.md) and
[application analysis](NATIVE-INTEGRATION.md).
