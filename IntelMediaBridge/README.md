# IntelMediaBridge

Intel media components for an independent DriverKit integration on **macOS Tahoe
Intel, x86_64**, initially scoped to **Xe-LP Alder Lake-P, PCI 8086:46A3**.

**Phase III: DarwinMediaKPI is integrated into production; VP9 compressed headers
and AV1 temporal video preparation are implemented. No physical VP9/AV1 decode
is qualified.** The authorized client transfers complete frames to the dext,
prepares transactional codec state and queries selected iHD resource requirements.
KPI owns actual CPU allocation/quotas and shared linear-layout validation.
Custom iHD/MOS GPU execution remains blocked on an authorized owner interface.

The Phase II NativeVideoToolbox backend remains a separate conditional executor
for existing native VP9 P0 support. It cannot add VP9 when the installed decoder
refuses it, and its output cannot qualify iHD execution. No software fallback is
provided. See the [KPI contract](Documentation/DARWIN-MEDIA-KPI.md) and
[cooperative backend analysis](Documentation/COOPERATIVE-BACKEND.md).

## Implemented components

| Component | Implemented behavior | Important boundary |
| --- | --- | --- |
| DarwinMediaKPI | CPU allocation/lifetime and atomic quotas; checked layout arithmetic; selected Gen12 VP9/AV1 resource sizing; explicit missing-owner status | No GPU allocation/import, VM, submission, fence or reset implementation |
| IntelMediaCore | VP9 P0/P2 picture state and compressed probability updates; AV1 still/video headers, temporal metadata, IDs/order hints, CDF dependencies and grain reuse | No tile decode, persistent inter entropy feedback, decoded reference pixels or grain synthesis; nonidentity AV1 global motion rejects |
| IntelMediaHAL | Existing ABI 1 transport plus KPI status/resource plans, AV1 preparation and key-frame VP9 context queries; preserved NativeVideoToolbox P0 executor on macOS | Dext hardware-open still refuses custom iHD submission; public native path requires actual support |
| IntelMediaBridge.dext | Non-PCI service, 32 MiB frames via 2 KiB chunks, 64 MiB/client and 128 MiB/process quota, isolated lifecycle | Does not open the PCI device or claim an executing media engine |
| IntelMediaSurface | Checked NV12/P010 linear layouts; CoreVideo/IOSurface pool, memory quota, allocation threshold, validated retention of completed native buffers, RAII read locks and active-row CRC32C | Native IOSurface allocation is not Intel tiling, GPU mapping, or zero-copy proof |
| IntelMediaBench | VP9/AV1 IVF inspection and stateful preparation, exact raw-frame comparison, independent software reference helper | Not a player, software decoder, or physical performance measurement |
| Host/client apps | SystemExtensions activation/deactivation and restricted user-client CLI | Require valid Apple-issued profiles/signing; unsigned CI bundles cannot activate |

IntelMediaExtension is **not registered**. The native backend consumes an
existing OS decoder; it does not register a new one or claim browser integration.
The [native integration study](Documentation/NATIVE-INTEGRATION.md) records the
public MediaExtension route, sandbox prerequisites and application opt-in limits.

## Build and test

Portable contracts require CMake 3.24+, a C++17 compiler and Python 3.9+:

```sh
cmake -S IntelMediaBridge -B build/imb -DCMAKE_BUILD_TYPE=Debug
cmake --build build/imb --parallel
ctest --test-dir build/imb --output-on-failure
python3 IntelMediaBridge/Tools/check_licenses.py
```

On macOS Intel, CMake additionally compiles the native surface pool and IOKit
transport and conditional NativeVideoToolbox backend. Native tests exercise
surface allocation/lifetime and read-only target probing; a successful
connection to an activated dext remains untested. DriverKit uses its separate
SDK and Xcode project:

```sh
bash IntelMediaBridge/Tools/build_darwin.sh Debug build/darwin-Debug
bash IntelMediaBridge/Tools/build_darwin.sh Release build/darwin-Release
```

The checked-in CI selects Xcode 26.3 on `macos-26-intel`, builds x86_64, runs
native surface tests, analyzes code, checks imported licenses and publishes
DEBUG/RELEASE `SDK_ONLY` packages with source SHAs, manifests and checksums.
SDK compilation and tests do not establish installation or physical decoding.
The [quality report](Documentation/QUALITY.md) records successful Debug/Release
builds at their exact revisions, with SDKs, analysis results and untested
runtime boundaries. Phase III's **eleven portable suites pass locally with
ASan/UBSan**, using `detect_leaks=0` for the executor limitation. Leak checking
and Phase III macOS Debug/Release builds, native suites and analysis remain
unqualified/pending at this update; the earlier Phase II CI is not reused as a
result for the new sources.

## Validation tools

```sh
build/imb/intelmedia-bench capabilities
build/imb/intelmedia-bench inspect sample.ivf
build/imb/intelmedia-bench prepare sample.ivf
build/imb/intelmedia-bench require-hardware vp9 10 3840 2160
build/imb/intelmedia-bench compare p010 3840 2160 reference.raw candidate.raw
```

`capabilities` reports the **compiled software contract**, not detected hardware.
`require-hardware` attempts the authorized service connection on macOS and
returns nonzero when it cannot provide acceleration. `inspect` does framing and
header inspection only. `compare` compares every byte of ordered, tightly packed
NV12/P010 frames; its result does not identify which engine produced them.

The separately signed `IntelMediaBridgeClient.app` carries the restricted
DriverKit client entitlement. Its executable `intelmediabridgectl` provides
`probe`, `kpi-status`, `hardware-open`, `inspect`, `vp9-probabilities`, stateful
`prepare-vp9` / `prepare-av1`, and explicit `decode-vp9` for the first visible P0
key frame. The preparation commands accept one complete raw frame packet per
file, commit syntax and report zero decoded frames. AV1 queries its selected
scratch requirements; no GPU resource is allocated. Only `decode-vp9`
requests the public native backend after a successful real dext preparation. See
[installation and removal](Documentation/INSTALLATION.md).

## Hardware and integration scope

The initial reference machine is Acer Aspire 5 A515-57, Core i5-12450H,
20 GB RAM, macOS 26 Intel (reported build 25G342), internal 1080p and HDMI 1080p60.
These are target specifications supplied for development, not newly observed
hardware evidence. Physical display resolution does not constrain coded-frame
inspection or future 4K decode validation.

Existing WhateverXe graphics, H.264/HEVC, display and audio sources are untouched.
The cooperative Phase II branch started at verified production commit
`ae26bc1aee3c27436d23c180840dbe2ce68c1e46`. Phase III continues its verified tip
`e979495e7f0eefa0e46faab20f51b49d68e349b0` (historical
[CI48720067578](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48720067578))
on `codex/intel-media-bridge-darwin-kpi`. Earlier research originated at
`835547e1ed352aefc2eb24a508c1a39a77d8d8ea`; later AMA revisions were audited,
not merged wholesale. IntelMediaBridge is not a stable-kext dependency.

## Documentation

- [DarwinMediaKPI production contracts](Documentation/DARWIN-MEDIA-KPI.md)
- [Selective MOS/Gmm integration](Documentation/MOS-GMMLIB-INTEGRATION.md)
- [VP9 compressed headers](Documentation/VP9-COMPRESSED-HEADERS.md) and [AV1 video](Documentation/AV1-VIDEO.md)
- [AMD VCN study](Documentation/VCN-REFERENCE-STUDY.md), [AMD/Intel comparison](Documentation/AMD-INTEL-COMPARISON.md), [Linux/FreeBSD/Darwin matrix](Documentation/LINUX-DARWIN-COMPATIBILITY.md)
- [Native decoder integration](Documentation/NATIVE-INTEGRATION.md) and [signing/distribution](Documentation/SIGNING-DISTRIBUTION.md)
- [Cooperative alternatives and native backend](Documentation/COOPERATIVE-BACKEND.md)
- [Architecture and missing owner contract](Documentation/ARCHITECTURE.md)
- [Codec capabilities and evidence](Documentation/CAPABILITIES.md)
- [Technical limitations](Documentation/LIMITATIONS.md)
- [Implementation and validation status](Documentation/PROGRESS.md)
- [Software quality and exact CI evidence](Documentation/QUALITY.md)
- [Existing WhateverXe/AMA source map](Documentation/EXISTING-MEDIA.md)
- [Pinned Intel sources and licenses](Documentation/INTEL-SOURCE-MAP.md)
- [Core contracts](Documentation/CORE-CONTRACTS.md) and [surface contracts](Documentation/SURFACES.md)
- [Physical validation requirements](Benchmarks/README.md)
- [Roadmap](ROADMAP.md), [third-party notices](THIRD_PARTY_NOTICES.md), [license](LICENSE)

Original project code uses BSD-3-Clause except files explicitly marked MIT;
imported Intel/WebM code retains its notices. Reference-only dependencies are
listed separately from code compiled into the product.
