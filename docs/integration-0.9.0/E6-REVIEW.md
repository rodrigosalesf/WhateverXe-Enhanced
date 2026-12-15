# E6 preservation review — CI829 to upstream 0.9.0

## Production findings

The merged `prepareDisplay13RGBMode`, `e6SpatialDither`, `tglPanelDepthPort`, `cachePanelDepth`, all three gamma wrappers and `wrapDisplay13GMBusWrite` match their CI829 bodies exactly at review time. The companion JSON records SHA-256 for each body. No runtime E6 policy was replaced with upstream behavior.

The merged tri-state boot flow preserves initial E6 plan preparation before native or firmware decisions. A native partial-mode decision is checked against the current color state. Firmware handoff is retained only after the production color validator accepts it. A lost E6 precision/truncation/dither bit requires the existing full mode path; E6 never directly overwrites the running PIPE_MISC register. DisplayPort Alt Mode ownership failure still returns the upstream error code rather than collapsing it to the bool full-mode decision.

Panel admission remains exact: physical 46A3, qualified internal DDI, explicit spatial argument, valid EDID with manufacturer 0x0DAE, product 0x15F5, model N156HGA-EA3 and physical 6-bpc DP input. ST1 and ST2 retain the CI829 precision bit and register words 0x01800154 and 0x01800158. Stream BPC and framebuffer geometry remain independent.

## Regression additions

- `tests/e6_color_pipeline.py` and its fixture execute actual production cache, admission, E6 policy, RGB mode preparation and real power-bridge transitions. They cover three pipes and both internal DDIs, twenty identity/path rejection classes, precision and truncation loss, safe retained-mode refusal, native output-depth preservation and seven semantic mutants.
- `tests/e6_gamma_pipeline.py` and its fixture execute actual pre/post gamma wrappers, receipt verification and the write consumer. Independent curves check near-black interpolation, extended-range knots and three unequal RGB endpoint conversions. They reject incomplete, duplicate, stale, nested and foreign uploads. Six semantic mutants cover precision and receipt defects.
- The `display13_boot_handoff.py` merge retains both Enhanced E6 cases and upstream 0.9.0 boot/Alt Mode cases; neither side was removed.

## Results and scope

Both new suites passed using GCC 14.2.0 and UBSan in normal and NDEBUG builds. All 13 distinct semantic mutants were detected in each build, for 26 expected runtime aborts with their specified diagnostics. Compiler or sanitizer failure does not qualify as detection. The resolved display13_boot_handoff suite also passed a supplemental GCC/UBSan execution.

The actual committed scripts continue to default to qualified Clang with ASan and UBSan. Those authoritative invocations are registered and required by CI. This host lacks Clang and ruff; local Python compilation and git diff whitespace checks passed. A supplemental ASan attempt on the boot suite was blocked by the local LeakSanitizer ptrace limitation; no CI sanitizer settings were weakened.

These tests compose production functions while modeling OS object storage, lock/thread primitives, boot argument delivery and MMIO responses at test boundaries. They are not physical display validation. Native donor replay, optical gradients, real panel transitions, macOS graphics and hardware qualification remain separate gates.
