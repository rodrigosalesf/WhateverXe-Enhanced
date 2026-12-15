# Baseline CI829 — evidence recorded before integration

## Verified identity and limits

- Repository: rodrigosalesf/WhateverXe-Enhanced.
- Branch: `fix/critical-visual-quality-regression`.
- Commit: `964ef8aa7017d3be99557d0f02ef5356c80413d6`.
- [CI829](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913): successful, push event, run attempt 1.
- Actual runner: **macOS 15.8.3, build 24H241, Intel**. The branch was not in the Tahoe runner expression, so its Tahoe environment step was skipped. This baseline does not establish a Tahoe or Acer hardware run.
- Host fixtures, selected x86 donor instruction replays and DEBUG/RELEASE compilation passed. These do not establish optical gradients, actual GPU execution, link electrical behavior, audio playback, Sleep/Wake, kernel scheduler timing or physical hardware stability.

## Test totals with omissions visible

| Scope | Passed | Failed | Omitted |
|---|---:|---:|---:|
| Main test runner | 283 modes | 0 | 84 modes skipped |
| Nine additional reports | 11 executions | 0 | Reports deliberately select narrow native modes |
| Union of all ten reports | 292 distinct modes | 0 | 75 of 367 registered modes never executed |
| All successful executions | 294 | 0 | Repeated heap replay across OS donors counted separately |
| Main mandatory modes | 62/62 | 0 | 0 required skips |
| All requirement invocations | 73/73, 71 distinct required modes | 0 | 0 required skips |

`baseline-ci829.json` records every passed and omitted mode and every report summary. The 75 unexecuted modes include the Linux TSAN mode, most framebuffer native replays and additional optional accelerator/kernel donor modes. A green default suite is not full optional replay coverage.

Additional native/replay reports cover Tahoe heap depth, blit copy, push wait, CCS0 ForceWake, media IRQ, IOSurface compression, CCS pixel shader, media routing, SurfacePitch, and heap depth on Monterey/Ventura. Each replay remains scoped to the original instructions and modeled leaves documented in tests/README.md.

## CI813 comparison

[CI813](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48566669162) used commit `8b885de16221d8a860b58c8d5818ac0415815793` and passed 282 main modes, 291 distinct modes, 293 total executions. All those passed modes remain passed in CI829; CI829 adds `tgl_iosurface_abi_install`. The CI813 responsive media IRQ retry code and its tests are unchanged between those commits. Its fixture covers a new VCS/VECS obligation while a peer is at 100 ms backoff, late peer completion/stale timers, timeout during retry, and IRQ during ForceWake acquisition. Timer intervals are modeled schedule requests, not measured kernel latency.

## Quality baseline

- CI's Python, workflow and scoped C++ gates passed.
- **No Engineering Quality or Qodana run exists on the exact CI829 SHA.** The exact-SHA API returned only CI829; both separate workflows exclude this branch from their push filters. Combined commit status has zero entries, so its `pending` state is not a running check.
- Clang analyzer completed, reporting 0 findings in `kern_host.cpp`, 0 in `kern_start.cpp`, and 3 in `kern_xe.cpp`: one uninitialized argument near line 5593; two potential IOService retains near lines 9493 and 9497. The plists preserve complete paths for review. These are baseline findings, not proof of defects or permission to ignore new warnings.
- HDMI ABI job successfully executed the audit; it did **not** verify HDMI audio compatibility. The pinned framebuffer symbol reference matches, while AppleHDA and AppleHDAController are `unavailable_or_unsupported`; `kernel_activation_authorized=false` and `target_hardware_verified=false`.
- Package checksum/extraction audit passed; no claim about runtime kernel safety follows from its format scanner.

## Visual quality protections already present

`e6_display_quality` and its `NDEBUG` variant verify exact CMN15F5/N156HGA-EA3 EDID with valid checksum and accepted descriptor padding, physical 6 bpc, nonmatching identity refusal, the independent CI258 PIPE_MISC word, ST1 reference precision/truncation, and ST2 dither-type-only changes. `display13_boot_handoff` tests full/partial mode decisions and readback. `display13_color` covers gamma handling. Actual panel gradients, near-black tones, motion transparency and suspend restoration still require physical evidence.

## Reproducible commands and artifacts

Exact baseline workflow sources: [ci.yml](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/964ef8aa7017d3be99557d0f02ef5356c80413d6/.github/workflows/ci.yml), [engineering-quality.yml](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/964ef8aa7017d3be99557d0f02ef5356c80413d6/.github/workflows/engineering-quality.yml), [qodana.yml](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/964ef8aa7017d3be99557d0f02ef5356c80413d6/.github/workflows/qodana.yml), [tahoe-intel-qualification.yml](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/964ef8aa7017d3be99557d0f02ef5356c80413d6/.github/workflows/tahoe-intel-qualification.yml). They contain the command lines, pinned dependencies, donor URLs, checksums and artifact paths. The build log and `Test-results` artifact are available from [CI829](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913); they are not sibling files or a `tests/` evidence directory in this documentation tree.

The verified rollback packages are inside the original `Artifacts` archive linked below; no generated `packages/` directory is committed here. Both manifests identify the exact CI829 commit, and each packaged binary UUID matches its dSYM. DEBUG binary hash matches its build manifest; RELEASE packaging applies the existing `strip -x` step after checking the build receipt, so its packaged binary hash differs as expected. Both ZIP checksums match the CI checksum manifest. The ZIPs contain WhateverXe.kext and dSYM only; AppleIntelTGLCompat 0.8.1 was built and audited but is not included in these ZIPs.

| Artifact | SHA-256 |
|---|---|
| WhateverXe-0.8.7-DEBUG.zip | `0f7cd7a7e284f58e14362741776efa7690c7fc14bc39bec3fa73887dedb5f7d0` |
| WhateverXe-0.8.7-RELEASE.zip | `e9dc3f8a86eab3055d2b4974c22cfcf449814ccd6a9884980ff2f31e01de99a1` |

[Original compiled artifact archive](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913/artifacts/16827116192).

## Integration implications

Preserve every CI829 mode, independent reference values, checked executor admission/timeouts, bounded replay semantics, ABI floor 0.5.0 for Compat, source revision receipts, atomic build manifests and package auditing. Add the integration branch to all required workflow triggers, select a Tahoe Intel runner explicitly, require new upstream modes, and run new product-dependent donor tests after building the RELEASE binary. Maintain the existing 30-minute main job gate; split independent additional work into separate bounded jobs if needed.
