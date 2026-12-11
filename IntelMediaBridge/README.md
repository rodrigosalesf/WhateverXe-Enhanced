# IntelMediaBridge

Intel media components for an independent DriverKit integration on **macOS Tahoe
Intel, x86_64**, initially scoped to **Xe-LP Alder Lake-P, PCI 8086:46A3**.

**Current status: implemented software components; hardware decode backend
blocked. This version does not enable VP9 or AV1 hardware acceleration.**
The DriverKit project performs real, bounded media inspection, iHD probability
context generation and isolated session management. It has no cooperative
connection to the GPU owner. A hardware-required request fails explicitly;
there is no software decoder or silent CPU fallback in this product.

## Implemented components

| Component | Implemented behavior | Important boundary |
| --- | --- | --- |
| IntelMediaCore | Intel iHD VP9 probability-buffer initialization and partial reset; VP9 superframe/prefix inspection; AV1 OBU/sequence inspection | Not a full codec parser or decoder; no command submission |
| IntelMediaHAL | ABI 1, exact record validation, per-client sessions/quotas, stale-handle protection, flush epochs, explicit errors; macOS IOKit RAII transport | Hardware sessions are refused because no GPU-owner adapter exists |
| IntelMediaBridge.dext | Non-PCI DriverKit service, bounded inline requests, per-connection isolation, safe stop/free; x86_64 Xcode project | Does not open the PCI device or claim an executing media engine |
| IntelMediaSurface | Checked NV12/P010 linear layouts; CoreVideo/IOSurface pool, memory quota, allocation threshold, RAII CPU read locks and active-row CRC32C | Native IOSurface allocation is not Intel tiling, GPU mapping, or zero-copy proof |
| IntelMediaBench | IVF structural inspection, exact raw-frame comparison, explicit hardware-required failure path | Not a player, software decoder, or physical performance measurement |
| Host/client apps | SystemExtensions activation/deactivation and restricted user-client CLI | Require valid Apple-issued profiles/signing; unsigned CI bundles cannot activate |

IntelMediaExtension is **not registered**: no VP9/AV1 decoder exists to expose,
and MediaExtension sandbox access to this service has not been established.

## Build and test

Portable contracts require CMake 3.24+, a C++17 compiler and Python 3.9+:

```sh
cmake -S IntelMediaBridge -B build/imb -DCMAKE_BUILD_TYPE=Debug
cmake --build build/imb --parallel
ctest --test-dir build/imb --output-on-failure
python3 IntelMediaBridge/Tools/check_licenses.py
```

On macOS Intel, CMake additionally compiles the native surface pool and IOKit
transport. Native tests exercise surface allocation and lifetime; a successful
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
builds and 4/4 native test suites per configuration at the pinned CI revision,
including the exact SDKs, analysis results and untested runtime boundaries.

## Validation tools

```sh
build/imb/intelmedia-bench capabilities
build/imb/intelmedia-bench inspect sample.ivf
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
`probe`, `hardware-open`, `inspect`, and `vp9-probabilities`. See
[installation and removal](Documentation/INSTALLATION.md).

## Hardware and integration scope

The initial reference machine is Acer Aspire 5 A515-57, Core i5-12450H,
20 GB RAM, macOS 26 Intel (reported build 25G342), internal 1080p and HDMI 1080p60.
These are target specifications supplied for development, not newly observed
hardware evidence. Physical display resolution does not constrain coded-frame
inspection or future 4K decode validation.

Existing WhateverXe graphics, H.264/HEVC, display and audio sources are untouched.
This branch starts at research commit
`835547e1ed352aefc2eb24a508c1a39a77d8d8ea`; later AMA revisions were audited,
not merged wholesale. IntelMediaBridge is not a stable-kext dependency.

## Documentation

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
