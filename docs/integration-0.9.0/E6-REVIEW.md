# E6 preservation review — CI829 to upstream 0.9.0

## Current candidate — source `77e94e9`

The candidate is [`77e94e9217e7854c480b68229769d369e4f6367b`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/77e94e9217e7854c480b68229769d369e4f6367b). Its own [CI854, pull request](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586) completed successfully on attempt 1, including CPU suites, DEBUG/RELEASE builds and the selected native display/media replays. The corresponding packages passed the [artifact audit](ARTIFACTS.md). Its paired [CI853, push](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650140) also completed successfully for the same source. The detailed counts below come from CI854's own artifacts; no earlier CI result is transferred to this source.

A comparison of the exact committed source against CI829 confirms **all eight selected function bodies and all sixteen selected files are identical**, including Compat tree `75d88516e1b03fd8ad63e4c322b67549c55b77f6`. The companion [JSON receipt](e6-review.json) records the hashes and source identity. The candidate retains the optional-panel transaction and TC release-intent corrections; its final training-frontend fixture correction changes no production, build tools or workflows relative to `660a5f2561040d6985144e6f47511271527a33f4`. This comparison establishes source preservation, not runtime or optical equivalence. Physical validation has not been performed.

The downloaded [CI854 Test-results artifact](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) is bound to `77e94e9`; its 208,703-byte ZIP has SHA-256 `ae3b263fdee95bea041c5952ce95d4c68b720d5f199a2c279fa35a56c1bf1221`, with matching GitHub digest/size and a passing CRC check. The official main result contains **294 passed modes, zero failures and zero required skips**. Its 90 other requirement/input skips remain explicit; `fully_executed=false` is preserved. The [test matrix](TEST-MATRIX.md) accounts separately for supplemental reports and native replay jobs.

| CI854 evidence at `77e94e9` | Confirmed result | Boundary |
| --- | --- | --- |
| `e6_color_pipeline` | Normal and `NDEBUG` passed with `/usr/bin/clang++`, ASan and UBSan; all seven semantic mutants detected in each build. | Actual admission/color functions with modeled OS/MMIO boundaries. |
| `e6_gamma_pipeline` | Same compiler/sanitizers and both builds passed; all seven mutants detected in each build, including `post_owner_redirected`. | Verified tables, near-black LUT, 3.16 endpoints, upload/owner rejection; no optical measurement. |
| E6, color and mode contracts | `e6_display_quality`, its `NDEBUG` mode, `display13_color`, `display13_wm` and `display13_boot_handoff` passed. | Preserved color/WM planning and retained-mode/boot contracts; physical modes remain pending. |
| Host diagnostics | `e6_display_probe` 13, `e6_qualification` 14, `e6_ui_probe` 25, `e6_visual_model` 3 and `compat_bundle_version` 4: **59 unit tests passed**. | Tests of collectors, parsers, models and versions; the Acer probes were not run. |
| Existing boot arguments and Tiger Lake scope | `boot_arguments` passed with 66 options/63 removed spellings; `tgl_no_edp` passed 27,649 entries and all six negative controls. | Existing names/aliases retained; no additional Acer boot-arg is required. |
| Later panel/TC corrections | Panel paths and transaction modes passed in normal/`NDEBUG`; `display13_tc_mode` and the corrected production-based `display13_training_frontend` passed, including its two semantic controls. | CPU contracts for rollback, pending release and reconnection; no physical hotplug or suspend certification. |
| [Native display replay](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853174900) | All **13 selected modes passed**, including `tgl_combo_aux_firmware_native` and `dp_channel_equalization_native`; no failures or required skips. | Compiled production/donor execution with modeled IOKit/MMIO; 371 other modes not selected. |
| [Native media replay](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16854686552) | `tgl_vdenc_native` **1/1 passed**; no failures or required skips. | Separate donor/production replay; 383 other modes not selected. No physical VideoToolbox session is implied. |

The E6 pipelines therefore have **14 distinct semantic mutants and 28 expected detections** in the CI854 logs. This closes their pending authoritative execution for `77e94e9`; the 13/26 counts below remain the correct historical CI844 record. No suite was rerun during this documentation consolidation. The [final report](FINAL-REPORT.md), [test matrix](TEST-MATRIX.md) and [artifact audit](ARTIFACTS.md) retain each evidence layer and source identity. The separate [WebGL gate](WEBGL-QUALIFICATION.md) remains unpassed, and physical validation remains **not executed**.

## Historical source reconciliation at `ce93817`

The branch advanced to [`ce93817a1cebeaf2edb623c8df6b4c81efffa454`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/ce93817a1cebeaf2edb623c8df6b4c81efffa454), preserving the [review corrections](REVIEW-CORRECTIONS.md). A fresh source comparison found the same **eight function bodies and sixteen selected files identical to CI829**, with the same Compat tree `75d88516e1b03fd8ad63e4c322b67549c55b77f6`. This is source evidence only; neither that revision nor a subsequent panel-transaction correction inherits CI843/CI844 approval.

The strengthened gamma fixture in `ce93817a1` has **seven** semantic mutants per build, rather than the six in the historical CI844 evidence below. The newly added owner/register, RGB8 and watermark checks retain their own exact-source results. The [final report](FINAL-REPORT.md), [test matrix](TEST-MATRIX.md) and [artifact audit](ARTIFACTS.md) identify the candidate actually compiled and delivered. Physical validation remains pending.

## Official qualification record — CI843 / CI844

The reviewed source `dc5825b6af74cbba98bd9956e4feedb929987208` completed both [CI843, push](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044) and [CI844, pull request](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153) successfully. Their results are retained under that exact source identity. Any production correction after this revision needs its own applicable CI and artifacts; the [final report](FINAL-REPORT.md), [test matrix](TEST-MATRIX.md) and [artifact audit](ARTIFACTS.md) identify the delivered candidate separately.

The downloaded [CI844 Test-results artifact](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16848961102) contains the official CPU results and logs. The whole downloaded ZIP has SHA-256 `c472effbcc9c3a625e34342b9d579b4479b206b348a097588c25e52c72eb55cf`; its CRC check passed. Reviewing these existing results does not rerun the suites.

| Evidence at `dc5825b6` | Confirmed result | Boundary |
| --- | --- | --- |
| Eight selected production function bodies | Exact SHA-256 match to CI829, independently recomputed during consolidation; all eight match the earlier JSON receipts. | Source preservation, not optical measurement. |
| Sixteen selected production files | Exact Git blob identity to CI829; Compat tree remains `75d88516e1b03fd8ad63e4c322b67549c55b77f6`. | Preserves E6/color/WM/RPS, activation, shared contracts, data policy, SurfacePitch and Compat sources. |
| `e6_color_pipeline` | Passed with `/usr/bin/clang++`, ASan and UBSan in normal and `NDEBUG`; seven semantic mutants detected in each build. | Production EDID/admission, ST1/ST2, pipe/DDI, transport-depth isolation and register-loss recovery with modeled OS/MMIO boundaries. |
| `e6_gamma_pipeline` | Passed with `/usr/bin/clang++`, ASan and UBSan in normal and `NDEBUG`; six semantic mutants detected in each build. | Production gamma wrappers/consumer, nonlinear near-black LUT, 3.16 endpoints, receipts and owner isolation. |
| Existing color/mode suites | `e6_display_quality`, `e6_display_quality_ndebug`, `display13_color`, `display13_wm` and `display13_boot_handoff` passed. | The mode planner and preserved color contracts; physical modes and HiDPI still need observation. |
| Host diagnostics | `e6_display_probe`, `e6_qualification`, `e6_ui_probe`, `e6_visual_model` and `compat_bundle_version` passed all 59 unit tests. | Collector/parser/model/version behavior, not execution of those probes on the Acer. |
| Boot arguments and Tiger Lake scope | `boot_arguments` passed (66 options, 63 removed spellings); `tgl_no_edp` passed 27,649 entries and all six negative mutants. | Existing Enhanced names/aliases retained; the additional `-wex-no-edp` is not an Acer requirement. |
| Native display replay | CI843 and CI844 both passed the 13 selected replays; [fixture correction and negative controls](DISPLAY-REPLAY-FIX.md) preserved. | Pinned donor execution with modeled hardware leaves; unavailable original-input gates remain separate. |

Thus the two E6 pipeline suites have **13 distinct semantic mutants and 26 expected detections in the CI844 logs**, with their specified diagnostics. This official Clang/macOS result closes the earlier pending status for `dc5825b6`; supplemental GCC results below remain historical evidence rather than a substitute.

### What still needs the Acer

| Requested visual property | Evidence already confirmed | Physical comparison still required |
| --- | --- | --- |
| Gradients and banding | Preserved color/gamma source, near-black interpolation and existing controlled-pattern generator. | Same ramps, profile, brightness and viewing conditions in A1/B1/A2; no new contouring or loss of shadow detail. |
| ST1/ST2 and dithering | CI829 precision bit and mode words `0x01800154` / `0x01800158` retained; ST2 requires the existing ST1 path; no live pipe override. | Existing selected profile, conditional readback and visible image. A register encoding does not establish optical FRC or temporal behavior. |
| Gamma/LUT and E6 precision | Eight matching function bodies, verified full tables/endpoints, rejection of stale/incomplete/nested/foreign uploads, retained-state refusal after color loss. | Correct color before/after modeset and return, same ICC and no new clipping or channel shift. |
| N156HGA-EA3 | Exact PCI/internal-port/EDID/model/6-bpc admission retained. | Confirm the installed panel and loaded source; physical panel remains 6 bpc. |
| HiDPI | Selected WM/color planners are unchanged and their CPU suites pass. | Native → existing HiDPI → native, correct geometry and preserved gamma on the physical display. |
| Transparencies and acceleration | Activation and shared contracts preserved; existing renderer/replay evidence retained. | Same applications, completed GPU work and visible output; transparency quality and smoothness cannot be inferred from CI. |
| Existing boot-args | Namespace and semantic admission tests passed. | Keep the same working configuration across A/B/A and identify the loaded UUID. |

The [Acer A/B/A procedure](ACER-PHYSICAL-VALIDATION.md) keeps internal precision, framebuffer storage, link depth and panel capability distinct. No gradients, banding, transparency, physical HiDPI or hardware acceleration result is marked passed by this documentation review. The comparative WebGL failure in the paravirtualized runner remains a separate, unpassed gate in [WEBGL-QUALIFICATION.md](WEBGL-QUALIFICATION.md).

## Earlier implementation and independent review evidence

The sections below preserve the earlier findings, supplemental executions and unsuccessful local attempt descriptions with their original scope. They do not replace the source-specific official results above.

## Production findings

The merged `prepareDisplay13RGBMode`, `e6SpatialDither`, `tglPanelDepthPort`, `cachePanelDepth`, all three gamma wrappers and `wrapDisplay13GMBusWrite` match their CI829 bodies exactly at review time. The companion JSON records SHA-256 for each body. No runtime E6 policy was replaced with upstream behavior.

The merged tri-state boot flow preserves initial E6 plan preparation before native or firmware decisions. A native partial-mode decision is checked against the current color state. Firmware handoff is retained only after the production color validator accepts it. A lost E6 precision/truncation/dither bit requires the existing full mode path; E6 never directly overwrites the running PIPE_MISC register. DisplayPort Alt Mode ownership failure still returns the upstream error code rather than collapsing it to the bool full-mode decision.

Panel admission remains exact: physical 46A3, qualified internal DDI, explicit spatial argument, valid EDID with manufacturer 0x0DAE, product 0x15F5, model N156HGA-EA3 and physical 6-bpc DP input. ST1 and ST2 retain the CI829 precision bit and register words 0x01800154 and 0x01800158. Stream BPC and framebuffer geometry remain independent.

## Regression additions

- `tests/e6_color_pipeline.py` and its fixture execute actual production cache, admission, E6 policy, RGB mode preparation and real power-bridge transitions. They cover three pipes and both internal DDIs, twenty identity/path rejection classes, precision and truncation loss, safe retained-mode refusal, native output-depth preservation and seven semantic mutants.
- `tests/e6_gamma_pipeline.py` and its fixture execute actual pre/post gamma wrappers, receipt verification and the write consumer. Independent curves check near-black interpolation, extended-range knots and three unequal RGB endpoint conversions. They reject incomplete, duplicate, stale, nested and foreign uploads. Seven semantic mutants cover precision, receipt and write-owner defects.
- The `display13_boot_handoff.py` merge retains both Enhanced E6 cases and upstream 0.9.0 boot/Alt Mode cases; neither side was removed.

## Initial historical results and scope

The initial supplemental observations below did not record a candidate SHA;
`e6-review.json` labels them historical/unpinned, not qualification of the current
candidate. The later independent review and CI results carry explicit identities.

Both new suites passed using GCC 14.2.0 and UBSan in normal and NDEBUG builds. All 13 distinct semantic mutants were detected in each build, for 26 expected runtime aborts with their specified diagnostics. Compiler or sanitizer failure does not qualify as detection. The resolved display13_boot_handoff suite also passed a supplemental GCC/UBSan execution.

The actual committed scripts continue to default to qualified Clang with ASan and UBSan. Those authoritative invocations are registered and required by CI. That initial host lacked Clang and ruff; local Python compilation and git diff whitespace checks passed. A supplemental ASan attempt on the boot suite was blocked by the local LeakSanitizer ptrace limitation; no CI sanitizer settings were weakened.

These tests compose production functions while modeling OS object storage, lock/thread primitives, boot argument delivery and MMIO responses at test boundaries. They are not physical display validation. Native donor replay, optical gradients, real panel transitions, macOS graphics and hardware qualification remain separate gates.

## Independent preservation check at `46a3dd9`

The comparison was repeated against CI829 at candidate `46a3dd929e02a2b98e6b84e18318400933377cf7`. All eight function hashes above still match. Sixteen selected production files also match CI829 byte for byte, including the E6 policy, gamma/LUT, HiDPI watermark planner, RPS policy, Graphics activation and Compat sources. The Compat tree remains `75d88516e1b03fd8ad63e4c322b67549c55b77f6`; release `0.8.1` and compatible ABI floor `0.5.0` remain distinct. The changed boot selector still prepares the color plan before native comparison and validates retained color before either successful handoff path.

Supplemental GCC 14.2.0/UBSan executions passed for both E6 pipeline suites in normal and `NDEBUG` builds, with all 13 existing semantic mutants detected in both builds. The unchanged `e6_display_quality` normal/`NDEBUG`, `display13_color`, `display13_wm` and host `display13_boot_handoff` suites also passed. These invocations do not substitute for the registered Clang/ASan/UBSan CI runs or original-donor execution.

Independent temporary controls exercised the same production functions with expectations fixed separately from the policy helpers:

- 1,344 combinations of boot-argument arms, native precision/truncation, four stream depths, three pipes and both internal DDIs retained valid admission. ST2 without ST1 did not activate ST1; conflicting experimental arms retained their documented fallback. Panel timing and framebuffer storage stayed separate from the color plan.
- 1,056 live color-state mismatches required the full native mode path without writing the running pipe. Twelve port-replacement sequences rejected stale EDID ownership, admitted a freshly qualified replacement, preserved a valid base receipt across an extension-block error and recovered after a failed base read.
- Eighteen nonlinear RGB tables, nine nonmonotonic pre-CSC curves and six endpoint/register-pair controls preserved channel identity, near-black rounding and full extended-range values. An in-range endpoint different from its own table remained unconverted; a matching retry recovered normally.

Each set passed in normal and `NDEBUG` builds. Three further semantic mutants—ST2 activating ST1 implicitly, stale-port EDID reuse and conversion without endpoint identity—failed at their intended assertions in both builds. Compiler or sanitizer failures were not counted as detections.

The five required host diagnostic modes (`e6_display_probe`, `e6_qualification`, `e6_ui_probe`, `e6_visual_model`, `compat_bundle_version`) passed all 59 unit tests with pinned `defusedxml==0.7.1`. An initial run without that dependency failed the first two imports; that failure is retained separately from the successful complete rerun. No visual production code or previous fixture expectations were changed by this review.

These results preserve source and modeled behavior, including the HiDPI planner. They do not measure panel banding, transparency, animation smoothness, ColorSync behavior, physical restoration or USB-C/video output. The reference N156HGA-EA3 remains a physical 6-bpc panel; precision in the internal pipeline and ST1/ST2 register policy do not establish physical 8/10-bpc output or FRC. macOS native replay, the final CI artifacts and matched CI829 hardware observations remain separate evidence.

## Final review boundary corrections

The [review corrections](REVIEW-CORRECTIONS.md) add independent owner/register
checks to gamma, compose the actual retained RGB8 wrapper/consumer, and use
real watermark binding with fixed expected values. The previous gamma-owner
and watermark-bias mutants survived the old fixtures and fail the strengthened
ones. Gamma now detects seven semantic mutants in each build. Boot and cursor
have two focused negative controls each, with normal and `NDEBUG` observations.
These supplemental controls do not replace the exact-SHA Clang/macOS CI.
The eight E6 production bodies and the HiDPI watermark planner remain identical
to CI829 after the TC and optional-panel corrections. Physical visual quality
still requires the matched Acer comparison.
