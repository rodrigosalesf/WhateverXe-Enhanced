# AMD VCN reference study

Inspected 2026-12-11. This is source and evidence analysis, not a reproduction of
AMD GPU results. No source, binary, installer, private ABI declaration or kernel
patch from these projects is imported into IntelMediaBridge.

## Fixed source identities and organization

| Reference | Inspected revision | License boundary |
| --- | --- | --- |
| [VCN Video Decoders](https://github.com/wh0ami7/vcn-video-decoders/tree/79432116c978fef783aa1676dfb81d0acff68d82) | `79432116c978fef783aa1676dfb81d0acff68d82` | Root `LICENSE`: MIT, DrogaBox and Izzy. `vcnvp9/ac_vcn_vp9_default.h` retains its separate AMD/Mesa MIT notice. |
| [RyzenStatus Utils](https://github.com/DrogaBox/ryzenstatus-utils/tree/b6cf1b3a355971c3f5191cdd20a99e009b409be3) | `b6cf1b3a355971c3f5191cdd20a99e009b409be3` | Root app: GPL-3.0-or-later. `GPU/LICENSE`: MIT; `GPU/NOTICE.md` identifies VCN contributions, Mesa tables and separately downloaded Lilu/MacKernelSDK dependencies. The root license must not be applied indiscriminately to every component. |

The VCN tree still contains every requested directory. It also contains
`installer/`, `userscript/`, `vcnvtkext/`, `vcnprofilekext/`, `vcnencodefix/`,
`vcnjpeg/`, `vcnjpegkext/`, `vcnlegacy/`, `vcnmpeg2/`, `vcnmpeg4/`, `vcnvc1/`,
their `vt*` wrappers and `vcnresolve/`. This expanded tree is not evidence that
every component is distributed or qualified. RyzenStatus reorganizes the related
decoder work under `GPU/decode/`, with distinct `GPU/sensors/`, `GPU/encode/`,
`GPU/jpeg/`, `GPU/docs/`, `GPU/tests/` and installer components. Its app-level
`Sources/` and `Tools/` are separate from this GPU subtree.

## Separation of responsibilities

| Source paths in VCN | Observed responsibility | Principle usable by IntelMediaBridge |
| --- | --- | --- |
| `vcnav1/av1parse.c`, `vcnvp9/vp9parse.c` | Parse codec syntax and maintain candidate/reference metadata independently of the OS-facing session | Keep IntelMediaCore parsing testable without a GPU; never make syntax commit imply pixel completion |
| `vcnav1/vcnav1.c`, `vcnvp9/vcnvp9.c` | Translate accepted parameters to their AMD backend, maintain decoded-picture references, retain output and handle failures | A codec executor must validate that every referenced picture actually exists, belongs to this session and has compatible format |
| `vcncommon/vcndriver.c`, `vcndriver.h` | Resolve the AMD accelerator/library identity and OS-facing dependencies | Select and verify the actual owner; a detected PCI device alone is insufficient |
| `vcncommon/vcnsession.c` | Share session allocation/unwind, bounded command polling and lifecycle handling | Separate resource lifetime, submitted-operation status and reset/suspend state from codec syntax |
| `vcncommon/vcnkeep.h`, `vcncolor.h`, `vtcolor.h`, `vtattach.h` | Preserve images and color metadata across codec/framework boundaries | Retain completed surfaces and propagate range/color information together with pixels |
| `vtav1/AV1VCNDecoder.c`, `vtvp9/VP9VCNDecoder.c` | Implement framework-facing sessions and queues around codec cores | Keep application registration and queue policy outside reusable parsing/resource code |
| `tests/`, `tools/diag/`, `webtest/` | Distinguish parser/session tests, pixel comparisons and application probes | Keep independent pixel oracles and explicit hardware tests separate from CPU test success |

These observations come from the files at the pinned [VCN revision](https://github.com/wh0ami7/vcn-video-decoders/tree/79432116c978fef783aa1676dfb81d0acff68d82),
particularly its [shared session contract](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/vcncommon/vcndriver.h)
and [test inventory](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/tests/README.md).

## What makes the AMD execution route different

The inspected AMD implementation has a concrete native video-driver interface
behind its codec cores. It reuses an existing AMD accelerator's allocation,
context, submission and completion mechanisms. This is materially different from
merely discovering an accelerator or allocating an IOSurface. Its AV1 and VP9
paths are also different from each other: the VP9 implementation adapts private
AMD driver objects and AMD-specific firmware messages. Neither operation has an
established equivalent in Apple's Intel owner. See
[`vcnav1.c`](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/vcnav1/vcnav1.c)
and [`vcnvp9.c`](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/vcnvp9/vcnvp9.c).

The private decoder registration, library/object interfaces and system-volume
installation are not public MediaExtension APIs. The project's README requires
changes to platform protections; auxiliary loader and encoder components also
change security or native process behavior. None is an admissible route for this
phase. The safe architectural lesson is owner delegation with bounded resources,
not transplantation of AMD offsets, firmware messages or registration machinery.
The [README](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/README.md)
and [RyzenStatus architecture](https://github.com/DrogaBox/ryzenstatus-utils/blob/b6cf1b3a355971c3f5191cdd20a99e009b409be3/GPU/docs/how-it-works.md)
identify those dependencies explicitly.

## Surfaces, errors and recovery

The AMD codec layer keeps decoded-picture slots apart from parser reference
metadata. Hidden/reference-only output can remain retained, and a failed decode
invalidates references that would otherwise point to an older picture. This
supports the Intel decision to keep a syntax reference separate from a completed
surface lease. An image's dimensions, plane geometry and color metadata must
remain associated with its owner and generation.

VCN's shared session code distinguishes a pending operation, a successful wait,
a timeout and a failed status query. It prevents later submissions after a broken
session. However, its own documentation says calls inside Apple's private driver
and teardown can still block, and some recovery paths retain allocations until
process exit. A polling deadline is therefore not proof of cancellation or safe
resource release. DarwinMediaKPI must not free an in-flight resource merely
because a deadline expired. Recovery requires an owner-confirmed terminal state
or reset generation. Source:
[`vcnsession.c`](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/vcncommon/vcnsession.c).

The source's sleep handling rebuilds at a codec restart point and treats old
driver objects as a separate lifecycle. Its timing heuristics and AMD teardown
behavior are not imported. Intel needs an explicit owner suspend/resume/reset
contract before promising the same behavior. NativeVideoToolbox retains its
existing independent lifecycle limitations.

The current VCN README discusses a Firefox output problem: playback had audio
but no image because the client transported surfaces differently. Its solution
uses a global-surface path when requested. IntelMediaBridge does not adopt that
path; its authorized object/lease transport must be validated for each consumer.
A WebKit capability page, successful `canPlayType` result or a returned surface
identifier does not establish browser rendering or physical decoding.

## RyzenStatus telemetry and power lessons

[`GPU/sensors/README.md`](https://github.com/DrogaBox/ryzenstatus-utils/blob/b6cf1b3a355971c3f5191cdd20a99e009b409be3/GPU/sensors/README.md)
distinguishes readings copied from the existing driver's power-management log
from operations that change clocks, fan or power limits. It publishes sample
age, validity and sleep/wake observations. The useful principle is timestamped,
owner-produced telemetry with an explicit validity state. A stale value or zero
sample must not be interpreted as proof that an engine was idle or executing.

The same subtree contains later control operations. They have different
authorization and recovery implications from observation. IntelMediaBridge does
not import them, change target power policy or assume AMD telemetry fields exist
on Xe-LP. `Tools/` includes signing/package helpers and concurrency checks; their
existence does not supply Apple entitlements to this project. Source/license
scope is recorded in
[`GPU/NOTICE.md`](https://github.com/DrogaBox/ryzenstatus-utils/blob/b6cf1b3a355971c3f5191cdd20a99e009b409be3/GPU/NOTICE.md).

## Evidence grading

| Evidence inspected | What it supports | What it does not establish here |
| --- | --- | --- |
| VCN tests and independent reference/digest tools | A reproducible distinction between software checks and GPU-enabled checks exists in the source | We did not execute those checks or reproduce an AMD frame |
| RyzenStatus `GPU/docs/status.md` | Authors report exact-frame comparisons and Safari/Chrome playback on specified RX 6800 XT / RX 6900 XT configurations; later rows include a separately identified user report | Every current version, driver build, GPU or browser is not thereby qualified; the file contains historical limits as well as newer reports |
| Reddit developer/user discussion | Reports of working playback, initial wrong-accelerator selection, portrait-output defects, session churn and compatibility problems | These are community reports, not this project's controlled measurements |
| IntelMediaBridge CI and parser/surface tests | Software behavior at an exact IntelMediaBridge revision | AMD results cannot qualify Intel VDBox execution or the Acer |

Primary external result record:
[`GPU/docs/status.md`](https://github.com/DrogaBox/ryzenstatus-utils/blob/b6cf1b3a355971c3f5191cdd20a99e009b409be3/GPU/docs/status.md).
Complementary community record:
[the supplied discussion](https://www.reddit.com/r/hackintosh/comments/1xqsdej/enable_hardware_av1vp9_decoding_on_rx_6000_gpus/).
The supplied short link `https://www.reddit.com/r/hackintosh/s/PpyJ9xf7zc` was not
retrievable by the research tool; its destination is not asserted. The explicit
discussion URL was read. The discussion's relative dates and evolving replies
are not substituted for pinned source identities.

The decision and Intel-specific consequences are in
[AMD-INTEL-COMPARISON.md](AMD-INTEL-COMPARISON.md). Implementation status remains
in [PROGRESS.md](PROGRESS.md).
