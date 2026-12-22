# Master plan and phase status

Branch `research/whateverxe-xegfx-bridge` (base `d0065a4eeb30aa97c4c4746b271c9255458bb317`).
Reference pin: XeGfx v0.1.5 `ff43e26ab6442dd3bc33af823a4445c8b834def0`. Target reference:
Acer Aspire 5 A515-57, i5-12450H ADL-P, Intel UHD `8086:46A3`, macOS 26.7.3 (25G342).

## Invariants

1. WhateverXe remains sole owner of the GPU; no competing full driver or XeGfx kernel stack
   is loaded or called.
2. No arbitrary userspace MMIO, physical-memory or command access; bridge disabled unless
   boot argument `-wexbridge` is present.
3. No SIP/AMFI bypass; no automatic NVRAM/EFI/reboot/system modification.
4. License-compatible reuse only (BSD-2/MIT-compatible); no PolyForm Noncommercial or LGPL
   code copied into this BSD-3 repository.
5. Evidence is classified honestly: implemented / compiled / unit / integration / simulation /
   hardware / partial / blocked / unsupported. No hardware claim without physical evidence.

## Phase roadmap

| Phase | Goal | Status on this branch | Traceable artifacts |
| --- | --- | --- | --- |
| 1. Upstream audit | Inventory XeGfx v0.1.5 components, licenses, dependencies, coexistence constraints | **Completed (audit, CPU)** | `UPSTREAM_AUDIT.md`, `LICENSE_MATRIX.md`, `XeGfxAdapter/WexBridgeXeGfxAdapter.hpp`, `tests/wexbridge_adapter.cpp`, `XEGFX_ORIGIN.md` |
| 2. Interface mapping | Define bridge ABI, capability profile, feature/engine/codec negotiation | **Completed (compiled + unit)** | `Core/WexBridgeAbi.hpp`, `Core/WexBridgeCore.hpp`, `tests/wexbridge_core.cpp` |
| 3. Bridge core | Client/resource/fence/job ownership, arbitration, timeouts, recovery | **Completed as CPU state machine; hardware dispatch blocked** | `Core/WexBridgeCore.hpp`, `tests/wexbridge_core.cpp`, `wexbridge simulate` |
| 4. Media backend | Bitstream metadata + media session planning + hardware backend | **Partial**: parsers vendored/tested, admission planner compiled/tested; **hardware backend blocked** (B1/B2) | `Media/XeGfxParsers/*`, `Media/WexBridgeMediaParsers.hpp`, `Core/WexBridgeMedia.hpp`, `tests/wexbridge_parsers.cpp`; blocker in `KNOWN_BLOCKERS.md` |
| 5. H.264/HEVC encoding | Encode admission and hardware encoding | **Partial**: encode plans for H.264/HEVC on VECS, AV1/VP9 encode denied; **hardware encoding blocked** | `Core/WexBridgeMedia.hpp`, `tests/wexbridge_core.cpp`, `wexbridge_parsers.cpp`; no backend |
| 6. Display / colour | Port reusable colour math; display integration | **Partial**: bit-exact colour math port + differential tests; not wired to display pipeline, no hardware validation | `Display/WexBridgeColour.hpp`, `License/xefb_colour.h.orig`, `tests/wexbridge_colour.cpp` |
| 7. Metal/Vulkan interop | Evaluate/implement interop | **Blocked/unsupported**: PolyForm/LGPL barriers, XeGfx ownership dependency, AMFI signing note | Audit and blocker records only; no interop code |
| 8. Zero-copy | Surface layout compatibility and actual sharing | **Partial**: pure `planZeroCopy` verdicts + tests; **no IOSurface handle sharing/mapping/GPU copy** | `Core/WexBridgeZeroCopy.hpp`, `tests/wexbridge_core.cpp` |
| 9. Performance | Measure bridge overhead and engine arbitration | **Simulation only**: deterministic arbitration/fence/recovery trace; **no hardware performance data** | `Tools/wexbridge.cpp simulate`, evidence JSON |
| 10. Physical validation package | Build hook, tools, candidate package, docs, evidence, CI | **Partial**: read-only kernel hook compiled DEBUG/RELEASE, candidate packaging verified locally, read-only probe evidence collected on target without `-wexbridge`; **physical `-wexbridge` boot pending maintainer authorization** | `WhateverXe/kern_xe_bridge.hpp`, `Scripts/*`, `Tools/*`, `docs/bridge/evidence/*`, `TEST_RESULTS.md`, CI workflow |

## Milestones delivered

- Existing suite baseline preserved (221 passing before additions); all bridge CPU checks pass
  in the same runner with ASan/UBSan.
- Both debug and release kext builds succeed with the gated read-only hook; unresolved symbol
  checks and boot-stack checks from `tools/build.py` pass.
- Host tools compile and run: `wexbridge selftest` (68 checks), deterministic `simulate`,
  capability printer, read-only IOKit probe.
- Candidate packaging creates a self-verifying directory with checksums and manifest.

## Decisions

- Off-by-default feature flag `-wexbridge`; no user client or control interface.
- Capabilities are an audited static profile, not probed from MMIO; unknown identities are
  refused rather than guessed.
- XeGfx reused only as source of pure BSD-2 parsers and colour math, with attribution,
  pinned hashes and differential tests; nothing is executed from XeGfx.
- Queue/engine/fence semantics are deliberately simple: non-preemptive single running job per
  engine, bounded queues, monotonic fences, fail-closed recovery. No speculative hardware
  submission.
- Physical testing is not automated here; package contains manual instructions/rollback only.
- CI on branch `research/whateverxe-xegfx-bridge` (run 50981496439, commit `b818bbc`) passed
  CPU tests, both kext builds, bridge tool selftest/simulate, candidate packaging and artifact
  upload; the downloaded artifact re-verified locally.
