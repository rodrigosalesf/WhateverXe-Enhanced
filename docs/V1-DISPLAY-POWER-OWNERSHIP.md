# v1 stability — Display13 request ownership

## Defect and scope
The power-domain state distinguishes requests owned by the bridge from predecessor requests observed already set. In both acquire and restore, an absent request may be written and marked owned without clearing the old borrowed bit. The two classifications then overlap even after the new request is released. The native engine-stop path uses the PW1 borrowed marker when deciding whether to re-arm idle HPD, so a stale marker is not merely a reporting issue. This is a concrete lifecycle bookkeeping defect; it does not establish the cause of a red shutdown logo or battery drain.

Clear only the specific borrowed bit when the existing path writes a new request and records ownership. Do not change MMIO addresses, timing, ordering, reference counts, wait behavior, fail-closed handling, or boot parameters. Preserve unrelated borrowed markers and initial hardware snapshots. No new HPD behavior is introduced.

## Evidence
An extracted C++ host harness of the two acquisition branches was compiled with UBSan and strict warnings. Both stale-marker assertions failed on the old statements (exit 134); both passed with the corrected statements (exit 0). This is an isolated state-transition test, not the full repository fixture or physical GPU execution. The full display13_power fixture adds a suspend/restore ownership assertion and an unreferenced predecessor-loss acquisition regression. Require both CI platforms before integration.

## References
- [Linux i915 display power lifecycle](https://kernel.googlesource.com/pub/scm/linux/kernel/git/netdev/net-next/+/7dda2a8bfde23c8f787aa34e5ce40725a6be65b9/drivers/gpu/drm/i915/display/intel_display_power.c): review suspend/resume and state sanitization.
- [Linux display power wells](https://kernel.googlesource.com/pub/scm/linux/kernel/git/liveupdate/linux/+/9147566d801602c9e7fc7f85e989735735bf38ba/drivers/gpu/drm/i915/display/intel_display_power_well.c): reference for hardware ownership; no Linux code transplanted.
- Scite search on device runtime power management, suspend and resume; [Drowsy power management](https://doi.org/10.1145/2815400.2815414) is general mobile-system context, not evidence of the Apple donor contract or a quantitative power saving.

## Remaining validation
Observe real shutdown, display artifacts, sleep/resume, HDMI reconnect and battery separately. Do not report a physical fix from host fixtures or claim reduced off-state power consumption.
