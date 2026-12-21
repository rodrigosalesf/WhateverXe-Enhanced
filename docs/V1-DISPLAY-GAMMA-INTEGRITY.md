# v1 stability: Display13 gamma endpoint admission

## Observed defect in the existing code
The post-CSC endpoint conversion requires a user gamma upload, a ready table, 1024 DATA writes and no nesting. However, it can still convert an endpoint when a DATA word differs from the expected table, when a table becomes ready after an earlier DATA write, or when a second table replaces the original. The existing receipt counts mismatches only for writes observed while tableReady is true. A completed write count alone is insufficient.

Track the count of DATA words whose values were verified against the ready table, and admit endpoint conversion only with one table update, exactly 1024 observed and 1024 matching writes, no nested call, mismatch or overflow, and the existing channel/user-gamma/readiness guards. If evidence is insufficient, leave the native endpoint value unchanged. No new register reads/writes, waits, offsets, dithering mode, ICC changes or default boot arguments. Existing receipt ABI unchanged; old receipts are not proof of the new admission contract. A value-verified receipt is not hardware readback.

## Test evidence
The repository display13_color regression passed in [GitHub CI #440](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46991805574) and [GitLab #95](https://gitlab.com/whateverxe-enhanced/whateverxe-enhanced/-/pipelines/3145730270). Earlier local extracted-harness claims could not be independently verified and are withdrawn. No GPU execution or optical improvement is inferred.

## Research
- [Intel i915 color pipeline](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/f51cae6603c05b4b1fac65c773592e5bc8037251/drivers/gpu/drm/i915/display/intel_color.c) separates pre-CSC LUT and post-CSC precision palette programming. Reference only; no transplanted driver code.
- Scite searches on LCD depth extension and FRC: [Bit-depth extension](https://doi.org/10.1889/1.1867100) and [Analyzing and Enhancing Display Quality in FRC Algorithm](https://doi.org/10.1002/sdtp.17065). Abstract-level context, not proof of the reference panel's FRC or any new mode.
- Preserve the CI322-based E6 visual configuration. Actual visual quality, shutdown coloration and sleep/HDMI behavior remain subject to physical qualification.
