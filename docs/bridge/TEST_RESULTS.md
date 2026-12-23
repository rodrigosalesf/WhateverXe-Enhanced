# Test results

Results below were produced on the development machine on 2026-12-22 (macOS 26.7.3 /
25G342, Apple clang, Python 3, `x86_64`) on branch `research/whateverxe-bridge-0.9.0`,
based on `v0.9.0-enhanced-acer.1` (`b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`). Nothing was
installed, loaded, unloaded, signed into the AuxKC, written to NVRAM or booted. Physical
validation of `-wexbridge` has **not** been performed.

## 1. Host CPU contract tests

Runner: `build/quality-venv/bin/python tools/test.py` (project diagnostic dependency
installed from `requirements-diagnostics.txt`: `defusedxml==0.7.1`; C++17, `-O1 -g
-fsanitize=address,undefined`; Python tests with `wexbridge_assets` registered as
`source-lint`). Bridge-specific selections passed:

| Test | Command | Result |
| --- | --- | --- |
| Core ABI/lifecycle/resources/fences/arbitration/recovery/zero-copy/media planner | `verify` / `--only wexbridge_core` | passed (ASan/UBSan) |
| Colour math differential vs vendored `xefb_colour.h.orig` | `--only wexbridge_colour` | passed |
| Real-fixture bitstream parsers + admission planner | `--only wexbridge_parsers` | passed |
| XeGfx audit/license/coexistence table | `--only wexbridge_adapter` | passed |
| Provenance/SPDX/kernel-hook/docs lint | `python3 tests/wexbridge_assets.py` | passed |

Full suite on the integrated 0.9.0 base: **300 passed, 0 failed**; 91 skipped for absent
optional donor/accelerator/linux-tsan prerequisites, 0 required skips, 0 not selected. The
0.9.0 baseline tests (including `kext_build_symbols`, `kext_package`, `install_preflight`,
HDMI/audio/display/E6 suites) all passed alongside the five bridge checks.

Integration adaptation: `tests/accelerator_resources.py` and `tests/tgl_iosurface_install.py`
extract `XE::wrapTGLAcceleratorStart` into host fixtures that provide no kernel bridge symbols.
They now remove the exact boot-arg-gated two-line `-wexbridge` publication snippet from the
extracted fixture copy only, preserving the production hook and all other admission assertions.

## 2. Host tools

Built with `sh WhateverXeBridge/Tools/build_tools.sh build/tools-090` on the workspace host
(both executables ad-hoc signed and verified with `codesign --verify --strict`).

| Tool / command | Result | Artifact |
| --- | --- | --- |
| `wexbridge selftest` | 68 checks, 0 failures, `status: passed`, `hardware_dispatch: false` | `docs/bridge/evidence/2026-12-22-host-selftest-090.json` |
| `wexbridge simulate` | deterministic trace `wexbridge-simulate-v1`; round-robin dispatches, fences, two timeouts → `recovering` → recovery epoch 1 | `docs/bridge/evidence/2026-12-22-host-simulate-090.json` |
| `wexbridge capabilities` | ADL-P `8086:46A3`: six engines, h264/hevc/vp9/av1 decode, h264/hevc encode, `hardware_submission: false`, `kernel_coexistence_with_xegfx: false` | `docs/bridge/evidence/2026-12-22-capabilities-adlp-090.json` |
| `wexbridge-probe` | valid JSON, read-only IOKit enumeration | `docs/bridge/evidence/2026-12-22-probe-readonly-090.json` |
| `diagnose.sh` | read-only host diagnostics; no writes | local output only |

## 3. Kext builds (0.9.0)

| Build | Command | Result |
| --- | --- | --- |
| DEBUG | `python3 tools/build.py --output build/DEBUG-090-integrate` | exit 0; WhateverXe `0.9.0`, `source_revision` `084291de0c606fbc9be172972f30a225117fa474`, sha256 `3fe810b6029818b50bd5ada0d89b80d6e585dc5947bdef36a140e2fe8607f0fe`; AppleIntelTGLCompat `0.8.1` sha256 `44149c92a05f2a674cf1d514e9a5770346954d71629b94c4d198203a122a86f8` |
| RELEASE | `python3 tools/build.py --release --output build/RELEASE-090-integrate` | exit 0; WhateverXe `0.9.0`, `source_revision` `084291de0c606fbc9be172972f30a225117fa474`, sha256 `e993395a8abc2c75c2c96a90a69635abffaa7f59a8d1e6c1eb7505a6849bc7e4`; AppleIntelTGLCompat `0.8.1` sha256 `0170bdad9cca7458a9c765c17716ba302dc3ba8c3c0572803e20b9c2edec9f75` |

`tools/build.py` ran its metadata/unresolved-symbol/boot-stack assertions and recorded the
clean source revision. The prior 0.8.5 mismatch is resolved: the source base is
`v0.9.0-enhanced-acer.1`, version is `0.9.0`, and the 0.9.0 HDMI-audio/VP9/Enhanced work is
preserved.

## 4. Candidate package

```sh
sh WhateverXeBridge/Scripts/package_candidate.sh \
    --debug build/DEBUG-090-integrate --release build/RELEASE-090-integrate \
    --output build/bridge-candidate-090
```

Result: `verify_candidate: ok`; candidate written to `build/bridge-candidate-090` (and
re-verified from a fresh copy). It contains project-packaged
`packages/WhateverXe-0.9.0-{DEBUG,RELEASE}.zip` (only `WhateverXe.kext` +
`WhateverXe.kext.dSYM`), both build manifests, ad-hoc signed host tools, manifest,
`SHA256SUMS`, docs, evidence and manual install/rollback notes. Verification checked every
SHA-256, manifest/plist/version/source-revision consistency, ZIP contents and CRC,
x86_64 architecture, executable/dSYM UUID match, host-tool ad-hoc signatures, bundled
selftest and absence of absolute home paths. Local candidate build only; not copied to any
EFI partition.

| Package | SHA-256 | UUID executable = dSYM |
| --- | --- | --- |
| `WhateverXe-0.9.0-DEBUG.zip` | `609ed33208a63a58264c8a1b1b1a1dd40b5cd5100b0fba007fc058a8808960fa` | `105EEAAB-A37F-3603-A01D-4E454BABFE82` |
| `WhateverXe-0.9.0-RELEASE.zip` | `c9df29ef429be3e63a6db45c2b8ba0f0a711d5b539e177755c83ee311426d5cf` | `35814C0F-9BF6-38C6-86B0-C88E3963EE13` |

Manifest provenance: `base_tag=v0.9.0-enhanced-acer.1`, `base_commit=b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`,
`git_commit=084291de0c606fbc9be172972f30a225117fa474`, `source_tree_clean=true`.
`AppleIntelTGLCompat` 0.8.1 is an external preinstalled dependency under
`/Library/Extensions` supplied by WhateverXe Graphics 0.4.6; it is not packaged and is not an
EFI `Kernel > Add` entry. The preinstalled system bundle was observed read-only as signed by
OCLP Hackintosh Mod Software Signing (CDHash `cabb83e49aa475eacfd64f52dac7b4e1a06832d549b94dc5204c283b7f84e128`,
binary SHA-256 `796e041f7a923706bf5ea47933297d8a72ea22aeb6535809cba099727dc6232c`).

Signing policy: the repository's established `tools/build.py`/`tools/package.py` flow leaves
WhateverXe.kext unsigned (like the published 0.9.0 release asset); no ad-hoc or invented kext
certificate was added, and SIP/AMFI/AMFIAnchor/OpenCore policy is unchanged. Host tools
`wexbridge` and `wexbridge-probe` are ad-hoc signed and individually verified (`codesign
--verify --strict`), matching the project's user-space packaging flow (`XePlayer`).

## 5. Read-only host evidence (not physical bridge validation)

- `docs/bridge/evidence/2026-12-22-probe-readonly-090.json`: platform macOS 26.7.3 (25G342),
  `hw.model` `MacBookPro16,2` (spoofed SMBIOS), display PCI `IGPU@2` vendor `0x8086`, device
  `0x46a3`, revision `0x0c`, subsystem `0x1025:0x1616`, class `0x030000`; accelerator
  `IntelAccelerator` with `MetalPluginName=AppleIntelTGLGraphicsMTLDriver`; boot-arg flags did
  **not** include `-wexbridge`; `wexbridge_root_properties` was empty.
- Loaded kexts observed read-only: Lilu 1.7.3, WhateverXe 0.9.0, AppleIntelTGLCompat 0.8.1;
  no XeGfx kext loaded.
- Interpretation: confirms platform identity and that the default (flag-absent) boot does not
  publish bridge properties. It does **not** exercise the bridge kernel hook, media, encode,
  display colour, zero-copy or GPU submission.

## 6. Classification of evidence

| Class | What exists |
| --- | --- |
| implemented | ABI/core/zero-copy/media planner, colour port, parser wrapper, adapter table, tools, scripts, docs, kernel hook |
| compiled | host tests, host tools, DEBUG and RELEASE 0.9.0 kexts |
| unit | `wexbridge_{core,colour,parsers,adapter}.cpp`; 68 selftest checks |
| integration (CPU) | real ffmpeg-encoded H.264/HEVC/VP9/AV1 fixtures through vendored parsers into planner |
| simulation | `wexbridge simulate` deterministic arbitration/fence/timeout/recovery trace |
| hardware | read-only platform/kext identity observation only; no bridge hardware execution |
| partial | media admission without backend; colour math without display wiring; kernel hook compiled but never booted with `-wexbridge` |
| blocked | XeGfx coexistence/execution, hardware decode/encode, Metal/Vulkan interop, GPU zero-copy, physical validation |

## 7. Full test suite and CI

- Full local `python3 tools/test.py` (with project diagnostic dependency) on the integrated
  tree: **300 passed, 0 failed**, 91 skipped for optional prerequisites, 0 required skips.
  CI `Test and build` passed the same required CPU/bridge selections on `153d085`.
- CI workflow `.github/workflows/ci.yml` keeps the 0.9.0 quality/build/package/security
  steps, requires all five bridge checks in the CPU job, builds/verifies ad-hoc signed bridge
  host tools, runs selftest/simulate/capabilities, packages the candidate with the new
  `package.py`-based flow, uploads `bridge-candidate`, and retains source/build manifests for
  `research/whateverxe-bridge-0.9.0`. YAML parse validated locally.
- CI dispatch: `env -u GITHUB_TOKEN -u GH_TOKEN gh workflow run ci.yml --ref research/whateverxe-bridge-0.9.0`.
- Final CI run [`51010864072`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/51010864072)
  on commit `153d085bee758274ad8b40e8d7641b5f4b44efcb` (branch
  `research/whateverxe-bridge-0.9.0`): **completed successfully** — `Test and build`
  passed all steps (quality gates, CPU tests including required `wexbridge_*`, DEBUG and
  RELEASE builds, Clang analyzer, `tools/package.py`, bridge host tools with ad-hoc
  signature verification, selftest/simulate/capabilities, bridge candidate packaging and
  upload); `HDMI reference ABI audit (read only)` and `Packaged artifact security audit
  (read only)` also passed. Unselected donor/accelerator replay jobs skipped by their
  existing branch conditions.
- Downloaded the CI `bridge-candidate` artifact into a fresh directory and ran
  `verify_candidate.sh`: `verify_candidate: ok`. Manifest records
  `base_tag=v0.9.0-enhanced-acer.1`, `base_commit=b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`,
  `git_commit=153d085bee758274ad8b40e8d7641b5f4b44efcb`, `source_tree_clean=true`, 68
  selftest checks / 0 failures. CI artifact hashes: DEBUG ZIP `537bbfeadf90dd3f91d6140e0f85321d11f31d8daea54751532275c781d2c84f`
  (UUID `07316FE8-9E38-37E5-9D0D-FE6FB5FC4510`, executable `a39a6c7a0ee6e1ef9d59c20b624e3f914c6fd12cf15c35a125b5cdaf0fcdae99`),
  RELEASE ZIP `7869dac26876b37567bb9bd723940048da003b80b4e05aef03f3acbf4e346863`
  (UUID `480E119B-E8B6-390A-A823-1439FA6ED21C`, executable `6304f1b5774f62825f682f525479e73978e29f9525c9356103356422b3f1b08a`),
  `manifest.json` `19328421e2dccc23e118b0d9dc5db5447778ee2158f5500c2c59abd125846c76`,
  `SHA256SUMS` `9854d434aeabe2cd17a0d602794f58f8ab9b859fa9da89e102bb05cea9d46955`.
- Note: the earlier local validation candidate at commit `084291d` (hashes in section 3/4)
  was rebuilt on the CI Tahoe Intel runner after commit `153d085`; the published CI artifact
  above is the authoritative 0.9.0 bridge candidate. Kext hashes differ by commit because
  `tools/build.py` embeds the clean source revision in `kern_start.cpp`. Kexts remain unsigned
  by the repository's established flow; host tools are ad-hoc signed and verified.

## 8. Experimental checkpoint — `research/whateverxe-xegfx-native-backend`

Checked on 2026-12-22 from base `research/whateverxe-bridge-0.9.0` at
`34805abbce126573cf49e0f8968bb739a315c97e`. No kext, EFI, NVRAM, SIP/AMFI, system kext
or system library was installed, loaded, unloaded, signed or modified.

### Local checks at checkpoint

| Check | Command | Result |
| --- | --- | --- |
| Provenance/license/SPDX/docs/home-path lint, including 17 preserved video + 15 Vulkan file hashes | `python3 tests/wexbridge_assets.py` | `wexbridge_assets: ok` |
| Audit table updated for corrected XeGfxIntelFB BSD classification and preserved video source | `clang++ -std=c++17 -O1 -g -fsanitize=address,undefined ... tests/wexbridge_adapter.cpp` | `wexbridge_adapter: ok (13 components)` |
| Bridge core regression (unchanged) | same ASan/UBSan build of `tests/wexbridge_core.cpp` | `wexbridge_core: ok` |
| Real-fixture parser/planner regression (unchanged) | same ASan/UBSan build of `tests/wexbridge_parsers.cpp` | `wexbridge_parsers: ok` |

The colour test, full 300-test suite, kext DEBUG/RELEASE builds and candidate packaging were
not re-run locally for this checkpoint; the experimental branch changes only vendored
source/provenance, audit metadata, documentation and the CI branch condition, and the base
validated results remain in sections 1–7. A CI run on this branch is requested via
`workflow_dispatch` after push; its outcome is tracked in the final checkpoint report.

### Preserved source and exploratory compile (not a completed build)

- 33 upstream files were copied byte-identically:
  - `WhateverXeBridge/XeGfxAdapter/Backend/XeGfxVideo/src/` — 12 decoder/encoder files
    (`xevp9dec`, `xeh264dec`, `xehevcdec`, `xeav1dec`, `xevk`, `xeenc`, `.c/.h`).
  - `.../vt/` — `xevt.c`, `xevtenc.c`; `.../third_party/` — `LICENSE.nvenc`,
    `SOURCE.nvenc`, `webkit-spi/CMBaseObjectSPI.h`.
  - `WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/` — 15 Khronos Vulkan-Headers
    `v1.4.328` headers plus `Licenses/Khronos-LICENSE.md`.
- An exploratory temporary compile of all video translation units against those headers
  succeeded locally and linked. This proves source/header compatibility only; it produced no
  repository build script, candidate library or integration.
- The later in-repo shell build attempt failed at zsh argument word-splitting and left only
  an empty ignored `build/xegfx-video`; it is not a completed build.
- No file under `build/` is committed or packaged.

### Execution evidence and negative boundary

- **Real hardware (existing Apple/XeVP9 path, not XeGfx):** VideoToolbox decoded the
  `Diagnostico/perfil0.ivf` (VP9 P0, 8-bit NV12 `420v`) and `perfil2.ivf` (VP9 P2, 10-bit
  P010 `x420`) 640x360 clips. In both cases 30/30 frames matched the libvpx MD5 list, with
  `hw=true`; the decoder used the existing 0.9.0 Acer path
  (`-wex-acer-vp9`/`IOGVAXDecode=2`, installed `V9`/`TGLVA`/`AppleIntelTGLGraphicsVADriver`).
  This is native Apple VideoToolbox execution, not XeGfx Vulkan execution.
- **XeGfx Vulkan probe (host CPU binary):** `xevp9dec_open(640,360)` compiled and ran on
  this boot and failed cleanly: Vulkan instance device enumeration returned `-3`; open
  returned `-1`. `/dev/dri` is absent; `XeGfx*.kext` are installed but dormant under
  WhateverXe 0.9.0 ownership. No XeGfx frame was decoded or encoded.
- **IntelMediaBridge probe:** `NativeVp9Decoder::probeTarget` found the target accelerator
  (`8086:46a3`, accelerator registry ID `4294968879`), but `open()` with
  `RequiredDecoderGPURegistryID` returned `-12906`. A default hardware-required VT session
  opened with `hw=true`. This confirms native fallback behavior and the absence of an
  owner-issued custom media submission API.
- **Simulation:** no new simulated backend behavior was added for this checkpoint; the
  existing `wexbridge simulate` state-machine trace is unchanged. Passing simulation is
  explicitly not hardware execution.

### Classification summary for this branch

- **Implementation status:** preserved XeGfx video/Vulkan source + provenance/asset pins +
  checkpoint documentation; no new cooperative backend implementation, adapter, transport,
  build script or package wiring.
- **Blocked:** owner-side media context, resource import/GPU address binding, validated
  engine submission, per-operation completion fence, coherency, bounded wait/cancel/
  retirement, reset/power integration (see `CHECKPOINT.md` and B8). The next session should
  spend most effort there, not on more simulated codec tests.

### GitHub Actions run on this checkpoint (attempt 2)

- Run [`51123992431`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/51123992431)
  on commit `3820c4c2689f8f09668b4afd78df1ea42d57f237`, branch
  `research/whateverxe-xegfx-native-backend`. Attempt 1 could not acquire hosted runners and
  cancelled both macOS jobs before any step ran. Attempt 2:
  - **`Test and build` (macos-26-intel): success.** Quality gates, pinned-donor
    qualification, full CPU suite (`300 passed, 0 failed, 91 skipped`, required
    `wexbridge_core`, `wexbridge_colour`, `wexbridge_parsers`, `wexbridge_adapter` and
    `wexbridge_assets` passed), Metal diagnostic compile/verify, **Build DEBUG**,
    **Build RELEASE**, Clang analyzer, package.py packaging, bridge host tools build/ad-hoc
    signature verification, selftest/simulate/capabilities, bridge candidate packaging and
    artifact upload all succeeded.
  - **`Packaged artifact security audit (read only)` (ubuntu-24.04): success.**
  - **`HDMI reference ABI audit (read only)` (macos-15-intel): cancelled without runner**
    (GitHub annotation: "The job was not acquired by Runner of type hosted even after
    multiple attempts"); no steps ran and it is an unrelated runner availability failure, not
    a code failure. It should remain recorded as not run on this attempt.
  - Optional donor/accelerator replay, matrix and release jobs were skipped by their existing
    branch conditions as expected.
- Downloaded the CI `bridge-candidate` artifact (4,769,744 bytes) into a fresh directory and
  ran `verify_candidate.sh`: `verify_candidate: ok`. Manifest records
  `git_commit=3820c4c2689f8f09668b4afd78df1ea42d57f237`, `source_tree_clean=true`, selftest
  `69 checks / 0 failures`. CI artifact hashes:
  - DEBUG ZIP `02465b81ffb7882b1ef5c2cc260f56f4463d58632c4b1808d2ad8d09d15dca92`
    (UUID `342BD70E-FC12-35D9-9C6D-4BDD8E79716C`, executable
    `d7741a954914874c1b3f2e1460dc0043e08d7c22f20a628c7817646ee5a648b7`)
  - RELEASE ZIP `b6edf6a681e43d7863fd68ac142db4b48e834ad455d198976da01a6abc226b42`
    (UUID `806DE5DB-BA36-3152-81BD-0B58208CACF2`, executable
    `a7d6945345049ae35949dc48d79584b62fb328ac14d07530971e021b4cd91864`)
  - `manifest.json` `c92258404a49564f940540210fa227b540c12a4f0495f4f1f54f270329d8068b`,
    `SHA256SUMS` `4423aa9c685ad393f9db7f184c38f40d9f041c7718d30c177e038517a71436ec`
  - Host tools: `wexbridge` `c59cd2a697ab9d4fabb09e52f28d4476946d790e764d4f517f0a8a1e58c99186`,
    `wexbridge-probe` `3df0d7fbba894e793ed657b0cd8cd1bcf801035718db508f82c5261b9bc0c4cb`.
- CI artifact contains only the same 0.9.0 `WhateverXe.kext`/dSYM packages and host tools; the
  preserved XeGfx video/Vulkan sources are tracked in git and are not built into or packaged
  in the candidate. No EFI/system/NVRAM/SIP/AMFI change was made and nothing was installed or
  booted.

## 9. Stage 1 — owner contract, IOUserClient transport, loopback E2E (2026-12-23)

Same host, same constraints: nothing installed, loaded, unloaded, signed into the AuxKC,
written to NVRAM or booted. `WexBridgeHardwareDispatch` remains `false`.

### Local checks

| Check | Command | Result |
| --- | --- | --- |
| Owner contract host test (layout, ABI refusals, disabled service, E2E loopback, full-payload round trip, ownership/bounds, storage bounds) | `python3 tools/test.py --only wexbridge_owner_service` (ASan/UBSan) | `wexbridge_owner_service: ok` |
| Full CPU suite | `python3 tools/test.py --output build/test-stage1` | **301 passed, 0 failed, 91 skipped**, 0 required skips, 0 not selected (`results.json`) |
| Bridge asset/transport lint (allowlist, banned tokens, publication ownership, SPDX) | `python3 tests/wexbridge_assets.py` | `wexbridge_assets: ok` |
| Kext DEBUG | `python3 tools/build.py --output build/DEBUG` | `WhateverXe` `5ba3ce4cdc86991b0178eb9be14b47bbfa0b9405cc7ffaf4cd6f48176e70c327`, `AppleIntelTGLCompat` `2a46de8eaa92b8e99cd5d0d557b72f59e118c664b043b0724b9906371f73fc7b` |
| Kext RELEASE | `python3 tools/build.py --release --output build/RELEASE` | `WhateverXe` `45a3e8d23456ae74062ae678f93b6bc84de9c1c58fc79049992b8c5610201f85`, `AppleIntelTGLCompat` `a197e6ba2067cfae1739f72cf49bd0c2285150e3320ac43aee33542510cb9374` |
| Per-function stack budget (DEBUG `-O0`) | `build/DEBUG/boot-stack.json` | no symbol over its limit; `ownerHandle` 424, `publishReadOnly` 344, `callOwner` 168, `externalMethod` 88, `newUserClient` 88, `closeSession` 72, `discardOwnerService` 24, `clientDied` 24 (limit 2048) |
| Host tools | `sh WhateverXeBridge/Tools/build_tools.sh build/tools` | both ad-hoc signed; `wexbridge selftest` **69 checks / 0 failures** |
| Owner-contract end-to-end proof | `./build/tools/wexbridge e2e` | `result: pass`, 11 steps, 0 failures, `backend: loopback`, `hardwareDispatch: 0`, `features: 2047` (no hardware-submission bit) |

The 301st test versus the 300-test base is the new `wexbridge_owner_service`.

### What this does and does not prove

- **Proves:** the owner contract's envelope, ownership, quota and bounds rules; the
  loopback submit -> dispatch -> fence -> readback path including a full `OwnerMaxPayload`
  (3912-byte) payload round trip; that both kext configurations compile the transport
  within the frame budget; that no response can claim hardware dispatch.
- **Does not prove:** that `WexBridgeService` registers or accepts a connection on a real
  boot, any IOConnect call, any MMIO/register access, any engine execution, any codec
  output, or any change to display/accel behaviour. No physical validation of `-wexbridge`
  has been performed (B4).

### Follow-up fix: IOService lifecycle before registration

The independent review of the transport found that `publishReadOnly()` built the service
with a plain `new` and went straight to `registerService()`. Both steps that the IOKit
contract requires were missing: `init()` ("a registry entry must be initialized with this
method before it can be used") and `attach()` ("enters the client into the I/O Registry as a
child of the provider in the service plane"). A service built that way cannot be found by
`IOServiceMatching`, so no userspace client could ever have opened it; `registerService()`
would also have run against uninitialised IOService expansion data.

Corrected in the same commit as this section:

- `init()` then `attach(pci)` before `startOwner()`, both treated as refusals if they fail;
- every refusal path now detaches and drops the service instead of leaving an attached
  object behind (the previous code leaked the allocation when the identity was refused);
- `newUserClient()` attaches and starts each user client before handing it back, so the
  IOConnect side has the provider link it closes and detaches through;
- two structural guards in `tests/wexbridge_assets.py`: the hook must call `init()` and
  `attach()` before `->registerService(`, and the transport must keep the user client's
  `attach(this)`/`start(this)`. Both were verified against a deliberately broken copy:
  each fails the lint and the restored tree passes.

Re-verified from the fixed tree: full CPU suite **301 passed, 0 failed, 91 skipped**,
`wexbridge_assets: ok`, `wexbridge e2e` `result: pass`, no frame over budget in
`boot-stack.json`, DEBUG/RELEASE hashes as recorded in the table above.

What this does **not** fix or prove: whether `attach(pci)` succeeds on that provider at
boot, whether the service then appears where userspace looks for it, and whether a first
`IOConnectCallMethod` reaches `externalMethod`. Those remain the B4 hardware step; the code
now follows the documented lifecycle instead of contradicting it.

### GitHub Actions run

Stage 1 was pushed as five commits on `research/whateverxe-xegfx-native-backend`
(`e6bd2f1..f89a443`), followed by the lifecycle fix `306d65d`:

| Commit | Content |
| --- | --- |
| `b9b1970` | owner contract `WhateverXeBridge/Core/WexBridgeOwnerService.hpp` + host test |
| `3116aea` | `WhateverXe/kern_xe_bridge_service.hpp` transport registered from `publishReadOnly()` |
| `63583b0` | `wexbridge e2e` and the `WexBridgeTransport` probe key |
| `0cec6f4` | Stage 1 documentation |
| `f89a443` | CI gates (`--require wexbridge_owner_service`, `wexbridge e2e`) and transport lint |
| `306d65d` | `init()`/`attach()` before registration, connection attach/start, refusal-path teardown, lifecycle lint guards |

The branch is not in the workflow's `push` branch list, so CI is dispatched manually.

- Run [`51291612830`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/51291612830)
  (`workflow_dispatch`, head `f89a443`) covered the tree **before** the lifecycle fix and
  was **cancelled** by the workflow's own `concurrency` group (`ci-<workflow>-<ref>`,
  `cancel-in-progress`) when the run below started on the same ref. It produced no
  conclusion, so it carries no check evidence; the run below replaces it entirely.
- Run [`51294155196`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/51294155196)
  (`workflow_dispatch`, head `306d65d`) covered the lifecycle fix and its lint guards, and was
  itself **cancelled** by the same concurrency group when the NEXUS run below was dispatched on
  the same ref. Dispatch one run per ref and let it finish: two dispatches in a row cancel the
  earlier one rather than running both.
- Run [`51298470378`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/51298470378)
  (`workflow_dispatch`, head `0a6d7f7`) covers NEXUS First Light, the privilege gate, the CI
  step for the GPU tool and the documentation. **Queued at the time of writing**, on a runner
  queue that has been slow; its conclusion belongs in section 10 when it lands.

Until a run completes green, the evidence in the table above is local: it was produced from
this exact tree, and the recorded kext hashes were re-measured from `build/DEBUG` and
`build/RELEASE` after the fix commit.

## 10. NEXUS First Light — real execution on the reference GPU (2026-12-23)

Reference machine: Acer Aspire A515-57, i5-12450H, Xe-LP `8086:46A3`, macOS 26.7.3
(25G342), WhateverXe 0.9.0 + AppleIntelTGLCompat 0.8.1 + AppleIntelTGLGraphics/Framebuffer
loaded. Nothing was installed, loaded, signed, written to NVRAM or rebooted. The boot did
**not** carry `-wexbridge`, so the kernel half of Stage 1 was not exercised (B4 unchanged).

### What ran

`build/tools/wexbridge-firstlight` — the production owner contract with a Metal
`OwnerBackend`: open, create context/src/dst/fence, upload, submit (≤ 64 KiB per job),
pump, wait fence, download, compare, close. Full record: `NEXUS_EXECUTION.md`.

| Check | Result |
| --- | --- |
| Exit status, three consecutive runs | 0 / 0 / 0 |
| Device | `Intel(R) TGL Unknown`, registryID `4294968905`, unified memory |
| Accelerator identity | registryID equals the entry ID of `…/IGPU@2/IntelAccelerator` — same kernel object as the desktop |
| Dispatches per run | 20 (4 KiB, 64 KiB, 16 × 64 KiB = 1 MiB, 64 KiB repeat, 4 KiB control) |
| Bytes transformed on the GPU per run | 1 187 840 |
| Mismatches vs independent CPU reference | 0 in every data stage, all three runs |
| Negative control (wrong expectation) | 4096 / 4096 bytes rejected — the comparison can fail |
| Repeatability | `64KiB-repeat` identical to the first 64 KiB stage |
| Owner storage after close | 0 bytes live |
| Timeouts / device errors | 0 / 0 |
| GPU time (command buffer) | 1 MiB 0.29–0.33 ms; 64 KiB 0.07–0.10 ms; 4 KiB 0.05–0.09 ms |

### Builds, suite and tools

| Check | Command | Result |
| --- | --- | --- |
| Kext DEBUG, built at `0a6d7f7` | `python3 tools/build.py --output build/DEBUG` | `WhateverXe` `63b3201603aee976ab548fab48f66ce9e50e55c5cef55d300df6fbdf85f4ad37`, `AppleIntelTGLCompat` `9aaf189affcb65b074bb404725370a3819d37f16901d331be382c8b5f11797f7` |
| Kext RELEASE, built at `0a6d7f7` | `python3 tools/build.py --release --output build/RELEASE` | `WhateverXe` `e8d61f67958899a6e42f1d999d1f93e08dae933830e9ea3bdf9d21a80f28fd10`, `AppleIntelTGLCompat` `ee6f81bb10f595232194d334248d9121b6a3c3001a37f2483265f076f440c42e` |
| Candidate package | `package_candidate.sh --debug build/DEBUG --release build/RELEASE` then `verify_candidate.sh` | `verify_candidate: ok`; zips, `SHA256SUMS`, per-configuration build manifests with source hashes |
| Full CPU suite | `python3 tools/test.py --output build/test-nexus` | **301 passed, 0 failed, 91 skipped**, 0 required skips, 0 not selected |
| Asset/transport lint (now also tracks `NEXUS_EXECUTION.md`) | `python3 tests/wexbridge_assets.py` | `wexbridge_assets: ok` |
| Per-function stack budget | `build/DEBUG/boot-stack.json` | `newUserClient` 88, `publishReadOnly` 344, `callOwner` 168, `externalMethod` 88; nothing over limit |
| Host tools | `sh WhateverXeBridge/Tools/build_tools.sh build/tools` | three binaries built and ad-hoc signed |

The kext embeds its source revision (`WEXEnhancedRevision`), so an artifact hash identifies a
*built artifact at a commit*, not the source alone: rebuilding the same source at a later
revision - even a documentation-only commit - produces different bytes. Hashes above are the
builds made at `0a6d7f7`; a build of any later revision should be recorded with its own hash
rather than compared against these.

### What this proves and what it does not

- **Proves:** an operation originated by the owner contract executed on the physical Intel
  Xe-LP GPU through the owner's Metal driver, with completion confirmed by a fence, and the
  output matched an independent CPU reference byte for byte — with a control showing the
  comparison can fail, and with every owner allocation released.
- **Does not prove:** any use of VCS/BCS/VECS by this bridge (`hardwareDispatch` stays 0 and
  no engine command stream is submitted), any codec work, zero-copy or scanout, the kernel
  transport on a real boot, or anything about performance beyond the command-buffer times
  recorded above.

## 11. NEXUS surface sharing and concurrency (2026-12-23, same host)

Same machine, same constraints; nothing installed, loaded or rebooted. Only the host tool and
the documentation changed in this step — the kext was not rebuilt, so the suite result in
section 10 still describes the same kernel code.

`build/tools/wexbridge-firstlight` (three consecutive runs, all exit 0):

| Check | Result |
| --- | --- |
| Surface stage: GPU writes 256×256 BGRA8 into a real `IOSurface` | stride 1024, allocation 262 144 bytes, 1 plane |
| Bridge layout gate (`WexBridge::validateSurface` on the surface's own geometry) | `ok`; required bytes = allocation; IOSurface-backed flag set |
| Readback through `IOSurfaceLock` vs CPU reference | **0 mismatches** in 262 144 bytes; a shifted-seed control never matched |
| Surface command-buffer GPU time | 0.010–0.012 ms |
| Concurrency: background 1 MiB dispatches on a second queue during three 1 MiB contract stages | 138–171 dispatches, 138–179 MB |
| Concurrency correctness | 0 mismatches in all three stages, all admitted and fenced |
| Concurrency timing | 0.226–0.242 ms contended against a 0.228–0.232 ms baseline — no measurable contention at this size |
| Owner storage after close | 0 bytes live |
| Dispatches / bytes per run | 68 / 4 333 568 |

**Reading of those numbers:** correctness under a concurrent GPU client is established (the
compositor was also driving the panel throughout); contention is *not* measurable at this
workload size, so no latency or throughput claim is made from it. The surface stage proves GPU
output can land in storage the compositor could consume under the bridge's layout rules; the
surface is not yet an owner-allocated resource, and `NEXUS_EXECUTION.md` lists that as the next
experiment rather than as something already done.

## 12. The surface becomes an owner resource — ABI 1.1 (2026-12-23)

The `IOSurface` from section 11 existed beside the session. It now enters it: `OwnerCreateResource`
gained `OwnerCreateFlagIOSurface`, and a surface imported that way is addressed, quota-accounted,
submitted into and released exactly like owner-allocated storage.

### ABI

| Change | Detail |
| --- | --- |
| `AbiMinor` | 0 → 1; requests with minor 0 are still accepted (`minor > AbiMinor` is the refusal) |
| `OwnerCreateArgs` | `reserved` became `flags`, plus `surfaceID`; 24 → 32 bytes, still inside the argument union sized by `OwnerSubmitArgs` (56) |
| Record sizes | `OwnerRequest` **4008** and `OwnerResponse` **4096** unchanged — the in-band limit still holds |
| `ResourceRequest` | gained `surfaceID`; `ResourceFlagIOSurfaceImport` is the only accepted flag |
| `OwnerBackend` | gained an optional `importSurface` hook; a backend that leaves it null makes the import fail with `NotSupported` |

### Contract behaviour covered by `tests/wexbridge_owner_service.cpp` (ASan/UBSan)

Import succeeds and reports the producer's size; the imported surface uploads, downloads, is the
source of a submitted job and closes cleanly. Refusals: unknown surface id (`NotFound`), zero id
(`InvalidArgument`), unknown create flag, import flag on a non-surface kind, surface id without
the flag, import on a backend without the hook (`NotSupported`), imported surface over the
client quota (`QuotaExceeded`, import dropped, nothing leaked), and a second client's attempt to
use the surface (`OwnershipViolation`). Release drops the import exactly once; a stale handle
afterwards is refused; closing the session releases a held import.

### Hardware run (reference Acer, same host as sections 10–11)

| Check | Result |
| --- | --- |
| Tool | `build/tools/wexbridge-firstlight`, three consecutive runs, all exit 0 |
| Surface | 128×128 BGRA8, stride 512, allocation 65 536 B, imported via `OwnerCreateFlagIOSurface` |
| Owner-reported size | 65 536 B — reported by the owner from the producer, not by the caller |
| Job | one fenced dispatch whose destination is the owner's surface resource |
| Readback | 65 536 bytes through `IOSurfaceLock` vs the uploaded pattern: **0 mismatches** |
| Release | import dropped, backend import table empty, no producer memory freed |
| GPU time | 0.010–0.012 ms |

### Builds and suite

| Check | Result |
| --- | --- |
| Kext DEBUG (built at the commit before this one) | `WhateverXe` `3776f44b95c0803486590ee8d7c1cd9acb93b57614de3371af8304b08f7ced7b` |
| Kext RELEASE | `WhateverXe` `6724b5a6611cf42c06308908973d2dcc6b730187cc5f91f5283e9f08ba1f12da` |
| Full CPU suite | **301 passed, 0 failed, 91 skipped**, 0 required skips, 0 not selected |
| Asset/transport lint | `wexbridge_assets: ok` |
| Frame budget | `ownerHandle` 488 (was 424), everything else unchanged, nothing over 2048 |

### What this proves and what it does not

- **Proves:** a producer surface can be admitted, addressed, written by a fenced GPU job and
  released through the contract, with quota and layout rules applied and the producer's memory
  left intact. The host test covers the refusals and the release semantics under sanitizers.
- **Does not prove:** that the kernel transport can import — `WexBridgeService` binds a backend
  with no import hook, so the boot-time service answers `NotSupported` until in-kernel
  `IOSurface` lookup exists and is tested on hardware (B4).

## 13. Kernel surface import — investigation result (2026-12-23)

No artifact changed in this step: the conclusion is that the kernel-side import cannot be
implemented on this branch without an ABI decision, and the transport keeps answering
`NotSupported`. The checks below are what the conclusion rests on, so it can be re-examined
rather than re-argued.

| Check | Command | Result |
| --- | --- | --- |
| Kernel headers | `grep -rn "IOSurface" MacKernelSDK/Headers` | one unrelated match (`sys/kdebug.h`); no IOSurface declaration at all |
| Kernel SDK | `grep -rln "IOSurfaceLookup\|IOSurfaceGetBaseAddress" <Kernel.framework>/Headers` | no match |
| Kext library list | `plutil -p build/DEBUG/WhateverXe.kext/Contents/Info.plist` | Lilu, IOPCIFamily, `com.apple.kpi.*` only — no IOSurface linkage |
| Surface id scope, forked child | producer process creates a surface and reports its id; parent calls `IOSurfaceLookup(id)` | `lookupByID=0x0` |
| Surface id scope, independent process | same, via `posix_spawn` of a helper process | `lookupByID=0x0` |
| Mach port through a pipe | producer calls `IOSurfaceCreateMachPort` and writes the port name; parent calls `IOSurfaceLookupFromMachPort` | `lookupPort=0x0` — the right is not transferred by a pipe |

**Reading:** surface ids do not cross task boundaries, and the supported cross-task handoff is a
Mach port carried by a Mach message or an `IOUserClient` port argument. Accepting a port is a
deliberate change to the in-band-only transport contract (validation of the right, the surface
format and its size before anything is mapped), so it is a decision, not a backlog item.
`tests/wexbridge_owner_service.cpp` already covers the current fail-closed answer (`NotSupported`
when the backend has no import hook).

## 14. CI evidence — First Light ran on the runner's GPU (run 51298470378)

Run [`51298470378`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/51298470378)
(`workflow_dispatch`, head `0a6d7f7`) finished with `Test and build` **success**. The run's
overall conclusion is `failure`, and that is not this workflow's code: the read-only
`HDMI reference ABI audit` job is cancelled in the runner queue (no steps recorded, 15 minutes
after start, `timeout-minutes: 10`) and takes the run's conclusion with it. The same job was
cancelled in run `51123992431`, on `3820c4c`, a commit from *before* this work — so the red
conclusion predates these changes and is a runner-availability issue.

The runner turned out to have a GPU, so the First Light step executed instead of skipping:

| Evidence | Value |
| --- | --- |
| Metal device | `Apple Paravirtual device`, registry ID `4294968043` |
| Accelerator | the same object `AppleParavirtAccelerator` at `display@1D`, id matches the Metal device |
| Stages | 4 KiB, 64 KiB, 1 MiB (16 jobs), repeat, control — all `pass` |
| Dispatches / bytes | 20 / 1 187 840 |
| Mismatches | 0 in every data stage; the control rejected 4096/4096 |
| Owner storage after close | 0 bytes |
| Result | `pass`, reproducible, accelerator matched |

**Caveat on timings:** on the paravirtual device the command-buffer `GPUStartTime`/`GPUEndTime`
values do not produce a usable per-dispatch delta (later stages report ~70 ms while the 1 MiB
stage reports 70 ms total), so no timing claim is made from CI. The timings quoted in sections
10–12 are from the reference Acer, where the values behave per dispatch.

This makes the cooperative path validated on two independent devices: the physical Intel
Xe-LP in the reference machine and Apple's paravirtual GPU on CI. Neither validation involves
engine submission: `hardwareDispatch` stayed 0 in both.
