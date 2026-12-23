# Master plan and phase status

Experiment branch `research/whateverxe-xegfx-native-backend`, derived from validated
`research/whateverxe-bridge-0.9.0` at `34805abbce126573cf49e0f8968bb739a315c97e`, based on tag
`v0.9.0-enhanced-acer.1` (`b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`) from `release/acer1-vp9`,
the latest functional WhateverXe-Enhanced 0.9.0 Acer base. Reference pin: XeGfx v0.1.5
`ff43e26ab6442dd3bc33af823a4445c8b834def0`. Target reference: Acer Aspire 5 A515-57,
i5-12450H ADL-P, Intel UHD `8086:46A3`, macOS 26.7.3 (25G342), display `1025:1616` rev `0x0c`.
Current checkpoint, architectural discoveries and resume point: `CHECKPOINT.md`.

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
| 4. Media backend | Bitstream metadata + media session planning + XeGfx video source preservation + cooperative owner backend | **Partial**: parsers vendored/tested, admission planner compiled/tested, XeGfx v0.1.5 video/Vulkan source subset preserved and hash-pinned (exploratory compile only); **cooperative owner context/resource/submission/fence backend blocked** (B1/B2/B8). Native VideoToolbox VP9 P0/P2 works on host and is explicitly not XeGfx execution | `Media/XeGfxParsers/*`, `Media/WexBridgeMediaParsers.hpp`, `Core/WexBridgeMedia.hpp`, `tests/wexbridge_parsers.cpp`, `XeGfxAdapter/Backend/*`, `Compatibility/Vulkan/*`, `CHECKPOINT.md`; blockers in `KNOWN_BLOCKERS.md` |
| 5. H.264/HEVC encoding | Encode admission and hardware encoding | **Partial**: encode plans for H.264/HEVC on VECS, AV1/VP9 encode denied, XeGfx `xeenc.c` preserved (not wired); **hardware encoding blocked on cooperative owner service** | `Core/WexBridgeMedia.hpp`, `XeGfxAdapter/Backend/XeGfxVideo/src/xeenc.*`, `tests/wexbridge_core.cpp`, `wexbridge_parsers.cpp`; no adapter |
| 6. Display / colour | Port reusable colour math; display integration | **Partial**: bit-exact colour math port + differential tests; not wired to display pipeline, no hardware validation | `Display/WexBridgeColour.hpp`, `License/xefb_colour.h.orig`, `tests/wexbridge_colour.cpp` |
| 7. Metal/Vulkan interop | Evaluate/implement interop | **Blocked/unsupported**: PolyForm/LGPL barriers, XeGfx ownership dependency, AMFI signing note | Audit and blocker records only; no interop code |
| 8. Zero-copy | Surface layout compatibility and actual sharing | **Partial**: pure `planZeroCopy` verdicts + tests; **no IOSurface handle sharing/mapping/GPU copy** | `Core/WexBridgeZeroCopy.hpp`, `tests/wexbridge_core.cpp` |
| 9. Performance | Measure bridge overhead and engine arbitration | **Simulation only**: deterministic arbitration/fence/recovery trace; **no hardware performance data** | `Tools/wexbridge.cpp simulate`, evidence JSON |
| 10. Physical validation package | Build hook, tools, candidate package, docs, evidence, CI | **Partial**: read-only kernel hook compiled into DEBUG/RELEASE 0.9.0, candidate packaged via `tools/package.py` with manifest/hashes, read-only probe evidence collected without `-wexbridge`; **physical `-wexbridge` boot pending maintainer authorization** | `WhateverXe/kern_xe_bridge.hpp`, `Scripts/*`, `Tools/*`, `docs/bridge/evidence/*`, `TEST_RESULTS.md`, CI workflow |

## Milestones delivered

- Integrated on the latest functional 0.9.0 base (`v0.9.0-enhanced-acer.1`), preserving the
  0.9.0 HDMI-audio/VP9/Enhanced code and all existing bridge development.
- Both DEBUG and RELEASE kext builds succeed at version 0.9.0 with `source_revision` recorded
  as the actual clean compiled commit; unresolved symbol and boot-stack checks pass.
- Host tools ad-hoc signed/verified as in the project's user-space packaging; `wexbridge
  selftest` (68 checks), deterministic `simulate`, ADL-P capability printer, read-only IOKit
  probe.
- Candidate uses `tools/package.py` (`WhateverXe.kext` + `WhateverXe.kext.dSYM` only); the
  preinstalled `/Library/Extensions/AppleIntelTGLCompat.kext` 0.8.1 is documented as an
  external dependency, not bundled and not an EFI `Kernel > Add` entry.
- Candidate manifest records `base_tag`, `base_commit`, actual compiled `git_commit`, clean
  source flag, source revisions, package/executable/dSYM UUIDs and hashes, and verification.

## Decisions

- Off-by-default feature flag `-wexbridge`. The only control interface is the owner-contract
  `IOUserClient` (`WexBridgeService`), published only behind that flag, accepting fixed-size
  in-band records and refusing out-of-line descriptors; it reaches the owner state machine
  and nothing else.
- Capabilities are an audited static profile, not probed from MMIO; unknown identities are
  refused rather than guessed.
- XeGfx reused only as source of pure BSD-2 parsers, colour math, and the preserved
  BSD-2/MIT video subset (source only, hash-pinned, exploratory compile); nothing is executed
  from XeGfx on this branch. No PolyForm or LGPL component is copied.
- Cooperative backend priority for the next phase: implement the owner-side context/resource/
  submission/fence contract inside WhateverXe first, then connect XeGfx codec logic. Native
  VideoToolbox VP9 is a labelled fallback/control, not completion of the cooperative backend.
- Queue/engine/fence semantics are deliberately simple: non-preemptive single running job per
  engine, bounded queues, monotonic fences, fail-closed recovery. No speculative hardware
  submission.
- Kexts follow the repository's established unsigned `build.py`/`package.py` flow; no
  invented certificates or ad-hoc kext signatures. Host tools use ad-hoc signatures.
- Physical testing is not automated here; package contains manual instructions/rollback only.
- Existing old branch `research/whateverxe-xegfx-bridge` at old `main` base is preserved
  for history; this branch carries the integrated 0.9.0 work.
