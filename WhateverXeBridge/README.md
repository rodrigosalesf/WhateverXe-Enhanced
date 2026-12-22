# WhateverXeBridge (experimental)

Cooperative research layer for interoperating with selected component ideas from
[XeGfx v0.1.5](https://github.com/rodgod-rr/XeGfx-intel-drivers) while **WhateverXe remains
the sole GPU owner**. Branch: `research/whateverxe-bridge-0.9.0`, based on tag
`v0.9.0-enhanced-acer.1` (`b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`).

The bridge is disabled by default, gated by the boot argument `-wexbridge`, and currently
implements a bounded host-verified state machine, media metadata inspection/admission,
colour math and audit records, plus a **read-only** kernel IORegistry publication hook. It
does not dispatch GPU work, does not load XeGfx, does not bypass SIP/AMFI, and does not claim
hardware media/encode/display/zero-copy execution.

## Layout

```
WhateverXeBridge/
  Core/WexBridgeAbi.hpp          versioned ABI 1.0 structs, status, engine/codec/feature bits
  Core/WexBridgeCore.hpp         capability profile, lifecycle, resources, fences, arbitration, recovery
  Core/WexBridgeMedia.hpp        media session admission/planning (NV12/P010, VCS/VCS2/VECS)
  Core/WexBridgeZeroCopy.hpp     pure surface layout verdict planner
  Display/WexBridgeColour.hpp    ported integer colour-stage math (BSD-2 attribution)
  XeGfxAdapter/WexBridgeXeGfxAdapter.hpp  audited XeGfx component/license/coexistence table
  Media/XeGfxParsers/            vendored BSD-2 bitstream parsers (byte-identical, pinned)
  Media/WexBridgeMediaParsers.hpp  namespaced host parser glue + IVF helpers
  Media/Fixtures/                generated real ffmpeg bitstream fixtures + generator
  License/                       XeGfx BSD-2 text and verbatim xefb_colour.h oracle
  Tools/                         host CLI, read-only probe, build/diagnose scripts
  Scripts/                       candidate packaging/verification, manual install/rollback notes
```

Kernel hook: `WhateverXe/kern_xe_bridge.hpp`, included only by `WhateverXe/kern_xe.cpp` and
called once from `XE::wrapTGLAcceleratorStart` when `checkKernelArgument("-wexbridge")` is true.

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
./build/tools/wexbridge version

# Optional read-only evidence collection on a live machine
sh WhateverXeBridge/Tools/diagnose.sh
```

`wexbridge-probe` uses public read-only IOKit APIs and prints JSON (display PCI functions,
IOAccelerator properties including `MetalPluginName`, `kern.bootargs` flag names only, and
`WexBridge*` root keys if present). It never writes NVRAM, loads kexts or maps MMIO.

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
| H.264/HEVC/VP9/AV1 metadata parsers | vendored BSD-2 parsers, real-fixture host tests |
| Media session admission (decode/encode plans) | implemented host planner; **no hardware backend** |
| H.264/HEVC encoding | admission only — **blocked** on hardware backend |
| Colour math | ported, differential host tests; **not wired** to display pipeline |
| Zero-copy | pure planner only; **no IOSurface sharing/mapping**, hardware blocked |
| Metal/Vulkan interop | **unsupported/blocked** (licenses + XeGfx stack + AMFI note) |
| XeGfx coexistence | kernel conflict by design; only installed-but-dormant is safe |

Full details, evidence and tracking: `docs/bridge/{MASTER_PLAN,ARCHITECTURE,UPSTREAM_AUDIT,
LICENSE_MATRIX,COMPATIBILITY_MATRIX,IMPLEMENTATION_STATUS,TEST_RESULTS,KNOWN_BLOCKERS,
NEXT_STEPS}.md`.

## Attribution and licensing

WEX-authored files are BSD-3-Clause (`SPDX-License-Identifier: BSD-3-Clause`). Vendored
XeGfx parser files and the colour-math reference are BSD-2-Clause from XeGfx v0.1.5
(`ff43e26ab6442dd3bc33af823a4445c8b834def0`); see `License/XeGfx-BSD-2-Clause.txt`,
`Media/XEGFX_ORIGIN.md` and `docs/bridge/LICENSE_MATRIX.md`. No PolyForm Noncommercial or
LGPL code is included.
