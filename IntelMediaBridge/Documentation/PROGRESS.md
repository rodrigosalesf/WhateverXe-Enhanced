# Implementation and evidence status

Source baseline: `835547e1ed352aefc2eb24a508c1a39a77d8d8ea`.
Development branch: `codex/intel-media-bridge-production`.
This is an incomplete accelerator; **no physical VP9/AV1 decode is qualified**.

| Work | Implemented | Compiled | CI validation | Physical validation | Classification |
| --- | --- | --- | --- | --- | --- |
| iHD VP9 probability init/partial reset | Yes | Local Linux C++17 | Dedicated workflow records exact revision | No | Implemented software component |
| VP9 prefix/superframe, AV1 OBU/sequence inspectors | Yes, bounded scope | Local Linux C++17 | Dedicated workflow | No | Partial codec front-end |
| HAL ABI/session/flush/errors | Yes | Local Linux C++17 | Dedicated workflow | No | Implemented CPU service; hardware admission unavailable |
| Linear NV12/P010 layouts and comparator | Yes | Local Linux C++17 | Dedicated workflow | No | Implemented |
| CoreVideo/IOSurface pool | Yes | Requires macOS CI result | Native tests in dedicated workflow | No Acer test | Implemented Darwin component |
| DriverKit project/host/authorized client | Yes | Requires DriverKit CI result | DEBUG/RELEASE workflow | Not installed | Partial media service |
| Cooperative owner backend | No | Not applicable | Cannot be supplied by unit tests | No | Blocked: missing owner interface |
| VP9/AV1 hardware decode | No | No hardware decoder build | Not validated | No | Blocked and not implemented |
| MediaExtension decoder | No | Not applicable | Not applicable | No | Not implemented; no dummy registration |
| Async GPU queue, fences, recovery | No | Not applicable | Not applicable | No | Depends on owner backend |
| VEBox/SFC/HDR/zero-copy | No | Not applicable | Not applicable | No | Deferred |

Build and validation observations are in the exact workflow run and downloaded
`BUILD-MANIFEST.json`, `sdk-only/build-manifest.json`, test XML, analyzer results
and SHA256SUMS. A successful SDK build is not an installed or functional GPU
backend. Do not replace `No` physical validation with a green CI status.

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

## Unobserved metrics

FPS, frame loss, latency p50/p95/p99, CPU reduction, engine activity, watts,
temperature, sustained memory behavior, copies per decoded frame and ten-minute
4K60 stability remain **unmeasured**, not zero. H.264/HEVC and graphics have no
new physical regression result; their source paths were not changed.
