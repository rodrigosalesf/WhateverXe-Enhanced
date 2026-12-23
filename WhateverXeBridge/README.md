# WhateverXeBridge (experimental)

Cooperative research layer for interoperating with selected component ideas from
[XeGfx v0.1.5](https://github.com/rodgod-rr/XeGfx-intel-drivers) while **WhateverXe remains
the sole GPU owner**. Experiment branch: `research/whateverxe-xegfx-native-backend`, derived
from validated bridge base `research/whateverxe-bridge-0.9.0` (`34805ab`) on tag
`v0.9.0-enhanced-acer.1` (`b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`). See
`docs/bridge/CHECKPOINT.md` for the exact checkpoint and resume plan.

The bridge is disabled by default, gated by the boot argument `-wexbridge`, and currently
implements a bounded host-verified state machine, media metadata inspection/admission,
colour math, licensed XeGfx parser reuse, hash-pinned XeGfx video/Vulkan source preservation,
audit records, a kernel IORegistry publication hook, and — Stage 1 — an owner-side
cooperative contract with an `IOUserClient` transport and a host-proven end-to-end loopback
proof (submit -> fence -> readback). The transport still does not dispatch GPU work, does
not load XeGfx, does not bypass SIP/AMFI, and does not claim hardware
media/encode/display/zero-copy execution. Native VideoToolbox VP9 P0/P2 works on
the host through the existing Apple/XeVP9 stack and is explicitly not XeGfx execution.

## Layout

```
WhateverXeBridge/
  Core/WexBridgeAbi.hpp          versioned ABI 1.1 structs, status, engine/codec/feature bits
  Core/WexBridgeCore.hpp         capability profile, lifecycle, resources, fences, arbitration, recovery
  Core/WexBridgeMedia.hpp        media session admission/planning (NV12/P010, VCS/VCS2/VECS)
  Core/WexBridgeZeroCopy.hpp     pure surface layout verdict planner
  Core/WexBridgeOwnerService.hpp owner cooperative contract: fixed-size ops, quota, surface import, backend vtable
  Display/WexBridgeColour.hpp    ported integer colour-stage math (BSD-2 attribution)
  XeGfxAdapter/WexBridgeXeGfxAdapter.hpp  audited XeGfx component/license/coexistence table
  Media/XeGfxParsers/            vendored BSD-2 bitstream parsers (byte-identical, pinned)
  Media/WexBridgeMediaParsers.hpp  namespaced host parser glue + IVF helpers
  Media/Fixtures/                generated real ffmpeg bitstream fixtures + generator
  License/                       XeGfx BSD-2 text and verbatim xefb_colour.h oracle
  XeGfxAdapter/Backend/          XeGfx v0.1.5 video sources + notices (preserved, not wired)
  XeGfxAdapter/Compatibility/    Khronos Vulkan-Headers v1.4.328 subset for the video sources
  Tools/                         host CLI, read-only probe, build/diagnose scripts
  Scripts/                       candidate packaging/verification, manual install/rollback notes
```

The preserved XeGfx video/Vulkan source subset is not built into the candidates yet; its
origin, hashes and execution boundary are documented in
`XeGfxAdapter/Backend/XEGFX_VIDEO_ORIGIN.md`.

Kernel hook: `WhateverXe/kern_xe_bridge.hpp`, included only by `WhateverXe/kern_xe.cpp` and
called once from `XE::wrapTGLAcceleratorStart` when `checkKernelArgument("-wexbridge")` is
true. It publishes the read-only `WexBridge*` record and, once that contract is accepted,
registers `WhateverXe/kern_xe_bridge_service.hpp` (`WexBridgeService` + `WexBridgeUserClient`),
the single-selector `IOUserClient` transport for the owner contract. Records are fixed-size
and in-band only; out-of-line descriptor arguments are refused.

## Build and test (host)

Requirements: macOS with Apple clang / CLT, Python 3, `ffmpeg` only to regenerate fixtures.

```sh
# CPU contract suite (0.9.0 baseline plus wexbridge_* tests)
python3 tools/test.py
python3 tools/test.py --only 'wexbridge*'

# Kext builds (DEBUG and RELEASE)
python3 tools/build.py --output build/DEBUG
python3 tools/build.py --release --output build/RELEASE

# Host tools
sh WhateverXeBridge/Tools/build_tools.sh build/tools
./build/tools/wexbridge selftest
./build/tools/wexbridge simulate
./build/tools/wexbridge capabilities
./build/tools/wexbridge e2e
./build/tools/wexbridge version

# Cooperative execution on the physical GPU (Metal backend through the owner contract)
./build/tools/wexbridge-firstlight

# Optional read-only evidence collection on a live machine
sh WhateverXeBridge/Tools/diagnose.sh
```

`wexbridge-probe` uses public read-only IOKit APIs and prints JSON (display PCI functions,
IOAccelerator properties including `MetalPluginName`, `kern.bootargs` flag names only, and
`WexBridge*` root keys if present). It never writes NVRAM, loads kexts or maps MMIO.

`wexbridge e2e` runs the owner contract end to end on the host (open -> resource -> submit ->
fence -> readback -> close) against the loopback backend and prints deterministic JSON; CI
fails if the result is not `pass`. It proves the contract, not hardware execution.

`wexbridge-firstlight` binds a Metal backend to the same contract and runs a deterministic
transformation on the physical GPU: owner-allocated buffers are wrapped without a copy, a
compute kernel transforms them, a fence confirms completion, and the result is compared byte
for byte against an independent CPU reference, with a deliberate-mismatch control proving the
comparison can fail. Two further stages write into a real `IOSurface` whose layout
`WexBridge::validateSurface` must accept, and run the same contract work while a second queue
loads the GPU. Exit 0 is a verified hardware run, 3 means the machine has no Metal device. See
`docs/bridge/NEXUS_EXECUTION.md`.

## Candidate package (lab only)

```sh
sh WhateverXeBridge/Scripts/package_candidate.sh \
    --debug build/DEBUG --release build/RELEASE --output build/bridge-candidate
sh build/bridge-candidate/verify_candidate.sh build/bridge-candidate
```

The candidate contains DEBUG/RELEASE `WhateverXe-0.9.0-*.zip` packages produced by the
project's `tools/package.py` (only `WhateverXe.kext` + `WhateverXe.kext.dSYM`), host tools,
selftest/simulation/capability evidence, checksums, a manifest recording the actual compiled
commit, and manual `INSTALL_USB_EFI.md` / `ROLLBACK.md`. Kexts follow the repository's
established unsigned packaging flow (do not add ad-hoc kext signatures); host tools are
ad-hoc signed and verified. AppleIntelTGLCompat 0.8.1 is a preinstalled external dependency
under `/Library/Extensions` and is deliberately not bundled or added to EFI `Kernel > Add`.
Physical loading requires maintainer authorization on an experimental USB EFI.

## Current capabilities and limits (summary)

| Area | State |
| --- | --- |
| ABI/client/resource/fence/arbitration/recovery state machine | implemented, compiled, host unit + deterministic simulation |
| Capability profile for target `8086:46A3` ADL-P | compiled + unit + read-only hardware identity evidence |
| Kernel publication hook | compiled DEBUG/RELEASE; gated; **not run with `-wexbridge` on hardware yet** |
| Owner contract + `IOUserClient` transport (Stage 1) | implemented, compiled DEBUG/RELEASE, host E2E green (`tests/wexbridge_owner_service.cpp`, `wexbridge e2e`); **transport not booted with `-wexbridge` yet** |
| Cooperative execution on the physical GPU (NEXUS First Light) | **hardware-validated** on the reference Acer (`8086:46A3`): Metal backend through the owner contract, 1 187 840 bytes transformed, 0 mismatches against an independent CPU reference, control rejected, all owner storage released; `hardwareDispatch=0`, no engine command stream (`docs/bridge/NEXUS_EXECUTION.md`) |
| H.264/HEVC/VP9/AV1 metadata parsers | vendored BSD-2 parsers, real-fixture host tests |
| Media session admission (decode/encode plans) | implemented host planner; **no cooperative hardware backend** |
| XeGfx video/Vulkan source subset | preserved, byte-identical, hash-pinned; exploratory local compile only; **not wired or executable under WhateverXe ownership** |
| H.264/HEVC encoding | admission only + preserved XeGfx `xeenc` source — **blocked** on cooperative owner backend |
| Native VideoToolbox VP9 control | real P0/P2 decode via Apple/XeVP9 (30/30 MD5-matched frames each); **not XeGfx execution** |
| Colour math | ported, differential host tests; **not wired** to display pipeline |
| Zero-copy | pure planner only; **no IOSurface sharing/mapping**, hardware blocked |
| Metal/Vulkan interop | **unsupported/blocked** (licenses + XeGfx stack + AMFI note) |
| XeGfx coexistence | kernel conflict by design; only installed-but-dormant is safe |

Full details, evidence and tracking: `docs/bridge/{MASTER_PLAN,ARCHITECTURE,UPSTREAM_AUDIT,
LICENSE_MATRIX,COMPATIBILITY_MATRIX,IMPLEMENTATION_STATUS,TEST_RESULTS,KNOWN_BLOCKERS,
NEXT_STEPS,CHECKPOINT}.md`.

## Attribution and licensing

WEX-authored files are BSD-3-Clause (`SPDX-License-Identifier: BSD-3-Clause`). Vendored
XeGfx parser files, the colour-math reference and the preserved video subset are BSD-2-Clause
from XeGfx v0.1.5 (`ff43e26ab6442dd3bc33af823a4445c8b834def0`); the preserved video subset
also retains MIT (`mickys/nvenc`) and WebKit BSD-2 notices, and the Vulkan compatibility
headers retain the Khronos Apache-2.0/MIT notice. See `License/XeGfx-BSD-2-Clause.txt`,
`Media/XEGFX_ORIGIN.md`, `XeGfxAdapter/Backend/XEGFX_VIDEO_ORIGIN.md` and
`docs/bridge/LICENSE_MATRIX.md`. No PolyForm Noncommercial or LGPL code is included.
