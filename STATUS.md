# Enhanced status — 2026-11-29
Single Enhanced evidence index (upstream compatibility tables describe upstream, not this fork).
Published experimental [E5 0.8.6](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5), rollback [E4 0.8.5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e4).
RC2 source 9767ce5fea6e6e9b74a388d8c57a8f892e7b83d5: [CI #155](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46226059916) passed CPU/build/static analysis/package. RC6 source 4c3f13d357f44e5931db9163ac3dc87f54d418df: [CI #170](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46232952980) passed. Consolidated RC7–RC9 work is in [draft PR #31](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/31); check CI on the exact current head separately. RC9 CI #179 passed; the RELEASE UUID 4AE64DEA-7599-38C6-BEDC-A497C6036275 matched the loaded Acer kext in the initial test. Later owner-supplied 180-second stress transcript contains 45 complete cycles (45,000 compute and 45,000 render iterations), but does not repeat the UUID. Treat it as RC9-associated short evidence, not a fresh candidate qualification.

## Scope
Acer Aspire A515-57, Core i5-12450H, physical PCI 8086:46a3 (48 EU Alder Lake-H); Tahoe 26.7.3 (25G342). Sequoia 15.8.3 observations are historical, not controlled comparisons. Record Graphics payload version, DVMT and memory channel configuration per run; missing values remain unknown.

| Feature | Implemented | CI | Physical evidence |
|---|---|---|---|
| Metal 2 compute/render/texture/mipmaps | Yes | Host tests/compile | Passed bounded tests on reference machine |
| Internal display, brightness, native/alternate resolution and extended HDMI picture | Yes | Host checks | Q2 accepted after manual alternate-resolution and extended-display confirmation |
| Boot identity and restarts | Yes | Host checks | Q1 passed five observations |
| Bounded resource/coherence test | Yes | Host checks | Q4 passed; system pressure and kernel leaks not proven |
| Frequency/RC6/ForceWake telemetry | Partial | Host checks | Q5 functional pass, counters incomplete; no power-saving claim |
| Prolonged mixed workload | In progress | CI cannot test GPU | Q6 failed; three CSB12 panics across E5 and prior E5.1 |
| RC2 pre-admission | Yes | #155 passed | Not yet physically qualified |
| RC3 recent CSB recorder | Opt-in kernel code | #161 passed | Not yet tested |
| RC4–RC6 recovery deadline and intake guards | Yes | #170 passed | Not yet tested |
| RC7–RC9 grouped reset/admission guards and telemetry | Code and regression tests | #179 passed | Short stress transcript: 873,614 cumulative CSB events, zero active-engine errors and no new resets/recovery/fallback observed |
| Deferred recovery and native cross-CPU ownership | Not qualified or enabled | Host checks cannot prove ownership | Pending |
| Same-identity CSB recovery | No verified solution | Regression rejects unexplained events | Failed; root cause unknown |
| HDMI audio and sleep/wake | Removed from active scope | Historical offline preparation only | Not qualified; HDMI picture does not imply audio/wake |
| Metal 3 | E7 research | Not enabled | Not proven |

NoCCS (-wex-noccs) was an opt-in experiment; property readback succeeded, prolonged workload still panicked. Leave off for baseline. E5.1 now denotes scheduler stability; older E5.1–E5.3 HDMI labels are historical, former audio/recovery work in PR #27 is historical and outside the active roadmap. E6 starts only after the current stability gate is met. No stable release or universal compatibility claim.

## Final consolidation
See [E5.1 finalization](docs/E5.1-FINALIZATION.md) and [E6 roadmap](docs/E6-ROADMAP.md). The final candidate is not yet qualified; retain draft PR and approved RC9 as rollback reference. No claim of long-duration stability, resolved prior panics, or safe asynchronous recovery.

## E6 isolated development
First opt-in 6-bpc spatial dither plan and visual evidence tools are in the E6 branch only; CI and hardware qualification pending. See [E6 development](docs/E6-DEVELOPMENT.md). E5.1 RC Final is unchanged and remains pending physical qualification.

E6 Display13 candidate: physical 6-bpc spatial dither plan/live matched, but owner reported no visible gain. Consolidated follow-up: model admission, optional rounding experiment, profile/EDID and gamma receipt tools, quantitative simulation and expanded CI. Not visually qualified; E5.1 and PR #31 unchanged.

E6 consolidated follow-up: offscreen gradient and alpha benchmark, scanout decoding, matched comparison collector, gamma ABI hardening and triage of 20 analyzer findings. Physical measurements remain pending; no new color quality claim or release.


## E6 physical gate — blocked
CI #211 matched UUID B2733B05-C6C7-3BEB-923C-31ED370660A4 and retained 30-bit framebuffer, Metal 2 and spatial/truncation policy. Physical stress failed during cycle 5 with RCS CSB12 Rejected (raw 0x0004000000040000). CI #213 (1de53a5) passed 247 executed host tests, builds and zero analyzer findings; donor-dependent cases skipped, 338 warnings in kern_xe compilation. Latest integration addresses distinct intake/reentry and test-evidence defects, not the reproduced semantic failure. [Draft PR #32](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/32) must remain unmerged. Do not use CI artifacts as a stable release or repeat long stress until actual incident addressed. See [E6.10 roadmap](docs/E6-ROADMAP.md) and [evidence](docs/E6-DEVELOPMENT.md). E7 now holds Metal 3/media research; former audio/wake roadmap retired; EFI/audio frozen.

## CI241 physical reference — 30 Nov 2026
CI241 cf3b0d4 RELEASE DAE3D296-6ED5-316A-BF26-241E71CA517C, Tahoe 25G342, Acer 46A3: 10/10 subjective categories improved versus CI239; 59 s capture interval, Metal 2, 30-bit framebuffer, 81,192 -> 92,375 consumed CSB entries, zero active errors/retries/fallback, unchanged reset counts, zero recovery. Native memory counters anomalous; no sustained stability claim. Keep CI239 rollback, PR32 draft. See [integrated review](docs/E6-INTEGRATED-REVIEW.md).

## E6 integrated candidate (2026-12-01)
Prior CI317/318 and engineering51/52 passed; GitLab32 15/15 on 3f7b5b5. [Integrated experimental candidate](docs/E6-INTEGRATED-CANDIDATE.md) has new changes and pending CI; no stable release.

## Active scope decision — 2026-12-01
Maintainer rejected CI #328 RELEASE (c70da9293739dd3f84504459f8d6d0a0fef54546), ST2 with rounding (trial 4, -wex-e6-st2-round), after reporting severe visual degradation on the reference Acer. Remove this candidate and trial from the active E6 roadmap, schedule, qualification matrix of future candidates and release recommendations. Do not schedule further trial-4 testing or promote CI328. Earlier trial plans below are historical only. Preserve historical source/tests and artifacts for reproducibility; the opt-in implementation is not removed by this documentation decision.
- Restore CI #322 RELEASE (7eb568c767879434701fc30b54d967adec1b8cd1), UUID 9DF2B2C6-27C2-367B-9DD3-2EB1F48ADBA5, ST2+truncation (spatial/trunc/st1/st2), as the immediate rollback reference; preserve the existing RPS/CSB flags. Rollback installation has been requested but its result is not yet confirmed.
- CI322 pre-upgrade capture confirmed plan/live 0x01800158, experiment 3, DDI0/pipe0 and owner-reported normal Safari after full shutdown. CI328 visual rejection is owner-reported with photograph; no post-install UUID or trial-4 readback was supplied, and camera moire and boot state remain confounders. Do not infer rounding is the proven cause.
- Next active work: compare warm restart and cold boot on the same CI322 binary, arguments, ICC, brightness and wallpaper; capture qualified retained/native modeset, PIPE_MISC and gamma receipts. Retain CI258 ST1+truncation as historical visual comparator. Preserve Metal 2 and scheduler safeguards. No new rounding variant, forced gamma or speculative MMIO; keep unresolved CSB ownership/recovery and physical release gates. No merge or release.
