# E6 preservation review — CI829 to upstream 0.9.0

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
