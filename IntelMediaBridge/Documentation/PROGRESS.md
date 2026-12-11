# Implementation and evidence status

Source baseline: `835547e1ed352aefc2eb24a508c1a39a77d8d8ea`.
Development branch: `codex/intel-media-bridge-production`.
This is an incomplete accelerator; **no physical VP9/AV1 decode is qualified**.

Recorded software qualification:
[`9131df091f7b7fa1529b9d3840683e988faf1e43`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/9131df091f7b7fa1529b9d3840683e988faf1e43),
[CI run 48710157995](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48710157995),
all three jobs successful. Native Debug and Release each passed 4/4 CTest suites.
See [quality report](QUALITY.md) for job IDs, toolchain, failed-build history,
scope and omissions. This qualification belongs to that exact revision; later
commits require their own workflow results.

| Work | Implemented | Compiled | CI validation | Physical validation | Classification |
| --- | --- | --- | --- | --- | --- |
| iHD VP9 probability init/partial reset | Yes | Linux and macOS x86_64 | Portable sanitizer job and native Debug/Release tests passed at the recorded revision | No | Implemented and software-validated component |
| VP9 prefix/superframe, AV1 OBU/sequence inspectors | Yes, bounded scope | Linux and macOS x86_64 | Core contracts passed; not full codec decoding | No | Partially implemented codec front-end |
| HAL ABI/session/flush/errors | Yes | Linux and macOS x86_64 | Production in-process dispatch contracts passed; end-to-end dext transport untested | No | Implemented CPU service; hardware admission unavailable |
| Linear NV12/P010 layouts and comparator | Yes | Linux and macOS x86_64 | Geometry, checksum and CLI negative controls passed | No | Implemented and software-validated |
| CoreVideo/IOSurface pool | Yes | macOS x86_64 Debug/Release | Actual native allocation/lifetime tests passed at 1080p/4K, NV12/P010, on the runner | No Acer test | Implemented and native-runtime tested; no GPU mapping/decode |
| DriverKit extension, host and authorized client | Yes | Unsigned x86_64 Debug/Release with Xcode 26.3 / DriverKit 25.2 | SDK builds passed; Debug Xcode analyzer passed; activation and client-to-dext runtime not executed | Not installed | Compiled partial media service; hardware backend absent |
| Cooperative owner backend | No | Not applicable | Cannot be supplied by unit tests | No | Blocked: missing owner interface |
| VP9/AV1 hardware decode | No | No hardware decoder build | Not validated | No | Blocked and not implemented |
| MediaExtension decoder | No | Not applicable | Not applicable | No | Not implemented; no dummy registration |
| Async GPU queue, fences, recovery | No | Not applicable | Not applicable | No | Depends on owner backend |
| VEBox/SFC/HDR/zero-copy | No | Not applicable | Not applicable | No | Deferred |

Build and validation observations are in the exact workflow run and downloaded
`BUILD-MANIFEST.json`, `sdk-only/build-manifest.json`, test XML, analyzer results
and SHA256SUMS. A successful SDK build is not an installed or functional GPU
backend. Do not replace `No` physical validation with a green CI status.

The successful native runs used Xcode build `17C529`, macOS SDK 26.2 and
DriverKit SDK 25.2 on `macos-26-intel`. The generated driver, host and client
were unsigned. SDK compilation does not grant entitlements or verify the
user-reported Acer OS build `25G342`.

## Software verification performed during development

The local CMake Debug build and its Core, HAL, Surface and CLI contract suites
passed on Linux. They execute production code. Native Apple APIs were not
executed in that local run. Original iHD routines were separately compiled as
an oracle for probability-buffer byte equivalence. Real encoded black-image
fixtures came from independent libvpx/libaom encoders; they validate inspection
logic, not acceleration. See [Core contracts](CORE-CONTRACTS.md).

Independent review found and corrected AV1 OBU padding and reference geometry
handling before final qualification. Sanitizer coverage is reported separately
from native SDK execution; local LeakSanitizer cannot run under this executor's
ptrace environment. CI sanitizer execution has its own recorded result.

Initial CI run `48709898369` failed native compilation on a nonexistent
IOSurface plane-offset getter. Revision `9131df0...` replaced it with checked,
read-locked public IOSurface base/plane addresses. The corrected native path
then compiled and passed its runtime tests in both configurations. No test was
weakened or omitted to convert that failure into a success.

The portable CI analyzer and license checks passed. Debug also passed production
C++ and Xcode analysis. Native logs still contain nonfatal duplicate-Core-archive
and legacy-header-map diagnostics, plus unused-analyzer-flag warnings from the
ordinary compilation phases of the Xcode analysis build. The actual analyzer
invocations were verified separately; no warning-free claim is made.

## Unobserved metrics

FPS, frame loss, latency p50/p95/p99, CPU reduction, engine activity, watts,
temperature, sustained memory behavior, copies per decoded frame and ten-minute
4K60 stability remain **unmeasured**, not zero. H.264/HEVC and graphics have no
new physical regression result; their source paths were not changed.
