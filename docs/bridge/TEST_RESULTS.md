# Test results

All results below were produced on the development machine on 2026-12-22 (macOS 26.7.3 /
25G342, Apple clang, Python 3, `x86_64`). Nothing was installed, loaded, unloaded, signed into
the AuxKC, written to NVRAM or booted. Physical validation of `-wexbridge` has **not** been
performed.

## 1. Host CPU contract tests

Runner: `python3 tools/test.py` (C++17, `-O1 -g -fsanitize=address,undefined`, discovered from
`tests/*.cpp`; Python tests from `tests/*.py` with `wexbridge_assets` registered as
`source-lint`). Individual bridge runs:

| Test | Command | Result |
| --- | --- | --- |
| Core ABI/lifecycle/resources/fences/arbitration/recovery/zero-copy/media planner | `python3 tools/test.py --only wexbridge_core` | passed (ASan/UBSan) |
| Colour math differential vs vendored `xefb_colour.h.orig` | `python3 tools/test.py --only wexbridge_colour` | passed |
| Real-fixture bitstream parsers + admission planner | `python3 tools/test.py --only wexbridge_parsers` | passed |
| XeGfx audit/license/coexistence table | `python3 tools/test.py --only wexbridge_adapter` | passed |
| Provenance/SPDX/kernel-hook/docs lint | `python3 tests/wexbridge_assets.py` | passed |

Grouped run `python3 tools/test.py --only 'wexbridge*'`: 5 passed, 0 failed (after adding
`docs/bridge/TEST_RESULTS.md`; the initial run failed only on missing tracking documents).

Full suite run (recorded after the bridge additions): see section 7.

## 2. Host tools

Built with `sh WhateverXeBridge/Tools/build_tools.sh build/tools` on the workspace host.

| Tool / command | Result | Artifact |
| --- | --- | --- |
| `wexbridge selftest` | 68 checks, 0 failures, `status: passed`, `hardware_dispatch: false` | `docs/bridge/evidence/2026-12-22-host-selftest.json` |
| `wexbridge simulate` | deterministic trace `wexbridge-simulate-v1`; 3 round-robin dispatches (A,B,A), fences A=2/C=1, two timeouts → `recovering` → recovery epoch 1, summary submitted 5 / completed 3 / timedOut 2 / recoveries 1 | `docs/bridge/evidence/2026-12-22-host-simulate.json` |
| `wexbridge capabilities` | ADL-P `8086:46A3`: six engines, decode h264/hevc/vp9/av1, encode h264/hevc, `hardware_submission: false`, `kernel_coexistence_with_xegfx: false` | reproduced by package script as `capabilities-adlp.json` |
| `wexbridge-probe` | valid JSON, read-only IOKit enumeration | `docs/bridge/evidence/2026-12-22-probe-readonly.json` |
| `diagnose.sh` | runs probe, filtered loaded-kext list, host selftest; no writes | local output only |

## 3. Kext builds

| Build | Command | Result |
| --- | --- | --- |
| DEBUG | `python3 tools/build.py --output build/DEBUG` | exit 0; WhateverXe `0.8.5` sha256 `0718a6fa…`; AppleIntelTGLCompat `0.8.1` sha256 `b3980555…` |
| RELEASE | `python3 tools/build.py --release --output build/RELEASE` | exit 0; WhateverXe `0.8.5` sha256 `8f3ab936…`; AppleIntelTGLCompat `0.8.1` sha256 `8178fe62…` |

`tools/build.py` runs its kext metadata assertions (`_kmod_info`, `__realmain`/`__start`), scans
undefined symbols for forbidden userspace/DriverKit imports (`chkstk_darwin`, `___memcpy_chk`,
`___memmove_chk`, `DispatchE5IORPC`) and unresolved local implementations (`__ZN2XE`,
`__ZN6XeHost`, `__ZN11DVMTCalcFix`), and writes `boot-stack.json`. Both builds succeeded with the
gated `kern_xe_bridge.hpp` included from `kern_xe.cpp`. Kept build warnings were pre-existing in
`Lilu.kext` headers; no bridge-specific warning appeared after the `WexBridgeStatusCode` cast fix.

Note: the locally loaded system kexts observed read-only during evidence collection were
WhateverXe `0.9.0` + AppleIntelTGLCompat `0.8.1` (a release bundle), whereas `tools/build.py`
stamps local builds `0.8.5` / `0.8.1`; the newly built kexts were not loaded.

## 4. Candidate package

```sh
sh WhateverXeBridge/Scripts/package_candidate.sh \
    --debug build/DEBUG --release build/RELEASE --output build/bridge-candidate
```

Result: `verify_candidate: ok`; candidate written to `build/bridge-candidate` containing
DEBUG/RELEASE kexts, host tools, `manifest.json`, `SHA256SUMS`, docs, evidence and manual
install/rollback notes. Verification checked every SHA-256, manifest/plist consistency, x86_64
architecture of each kext executable, tool permissions/hashes, bundled selftest and absence of
absolute home paths. Local candidate build only; not copied to any EFI partition.

## 5. Read-only host evidence (not physical bridge validation)

- `docs/bridge/evidence/2026-12-22-probe-readonly.json`: platform macOS 26.7.3 (25G342),
  `hw.model` `MacBookPro16,2` (spoofed SMBIOS), display PCI `IGPU@2` vendor `0x8086`, device
  `0x46a3`, revision `0x0c`, subsystem `0x1025:0x1616`, class `0x030000`; accelerator
  `IntelAccelerator` with `MetalPluginName=AppleIntelTGLGraphicsMTLDriver`; boot-arg flags did
  **not** include `-wexbridge`; `wexbridge_root_properties` was empty.
- `docs/bridge/evidence/2026-12-22-loaded-kexts.txt`: Lilu 1.7.3, WhateverXe 0.9.0,
  AppleIntelTGLCompat 0.8.1; no XeGfx kext loaded.
- Interpretation: confirms platform identity and that the default (flag-absent) boot does not
  publish bridge properties. It does **not** exercise the bridge kernel hook, media, encode,
  display colour, zero-copy or GPU submission.

## 6. Classification of evidence

| Class | What exists |
| --- | --- |
| implemented | ABI/core/zero-copy/media planner, colour port, parser wrapper, adapter table, tools, scripts, docs, kernel hook |
| compiled | host tests, host tools, DEBUG and RELEASE kexts |
| unit | `wexbridge_{core,colour,parsers,adapter}.cpp`; 68 selftest checks |
| integration (CPU) | real ffmpeg-encoded H.264/HEVC/VP9/AV1 fixtures through vendored parsers into planner |
| simulation | `wexbridge simulate` deterministic arbitration/fence/timeout/recovery trace |
| hardware | read-only platform/kext identity observation only; no bridge hardware execution |
| partial | media admission without backend; colour math without display wiring; kernel hook compiled but never booted with `-wexbridge` |
| blocked | XeGfx coexistence/execution, hardware decode/encode, Metal/Vulkan interop, GPU zero-copy, physical validation |

## 7. Full test suite and CI

- Full local `python3 tools/test.py`: **226 passed, 0 failed**, exit 0 (baseline 221 +
  `wexbridge_core`, `wexbridge_colour`, `wexbridge_parsers`, `wexbridge_adapter`,
  `wexbridge_assets`). Optional native replay tests remained skipped for missing donor
  inputs exactly as before; no required skip failed and the runner reported
  `"failed": []`.
- The new diagnostic boot argument `-wexbridge` was registered in
  `tests/fixtures/boot_argument_names.json` (no aliases); the existing `boot_arguments`
  namespace contract then passed again without changing its assertions.
- CI workflow `.github/workflows/ci.yml` adds host tool build, bridge selftest/simulate,
  candidate packaging and `bridge-candidate` artifact upload after the existing steps.
  Branch `research/whateverxe-xegfx-bridge` is dispatched manually with
  `gh workflow run ci.yml --ref research/whateverxe-xegfx-bridge`.
- CI run [`50981496439`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50981496439)
  on commit `b818bbca5929ca189688244f2b24ee1cc17924bf`: **completed successfully**
  (`Test and build` 5m48s, all steps green: CPU tests, DEBUG/RELEASE builds, package,
  bridge host tools, selftest/simulator, candidate packaging, both artifact uploads).
- Downloaded the CI `bridge-candidate` artifact into a fresh directory and ran
  `verify_candidate.sh`: `verify_candidate: ok`; manifest `git_commit`
  `b818bbca5929ca189688244f2b24ee1cc17924bf`, selftest 68 checks / 0 failures, DEBUG
  WhateverXe `0.8.5`. Artifact contents matched the locally verified layout.
- CI annotation only: GitHub reports Node.js 20 actions forced to Node.js 24; unrelated to
  the bridge code.
