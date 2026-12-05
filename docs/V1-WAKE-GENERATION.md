# v1.0.07 — Wake generation validation

## Finding and scope
The shared Display13 wake notifier captures restoreEpoch under the owner lock, then restores ports and sends framebuffer notifications without that lock (required for native reentry). Its only generation recheck was after all notifications. If a new restore generation became visible during those unlocked operations, the old attempt could still send subsequent notifications before returning false. Add checks immediately after port restoration, before retaining each peer and after each notification boundary. Stop on observed generation mismatch, release any retained framebuffer and let the existing completion guard release the busy flag. Keep event selection, native delegation and stable-epoch receipt unchanged. Early supersession returns false without publishing a new success receipt. No locks across native calls, new register access, timer, power policy, EFI change or hibernation setting. This detects observed generation changes, not atomic exclusion of all concurrent transitions: an already-entered callback cannot be recalled, and the check-to-call interval remains subject to native serialization. No proof that this interleaving occurred on the Acer.

## Test evidence
The repository fixture extracts the production notifier and covers generation changes during port restore, DidWake and DidPowerOn, balanced retains and callback guard, and normal retry. [GitHub CI #444](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/47000268715) and [GitLab #99](https://gitlab.com/whateverxe-enhanced/whateverxe-enhanced/-/pipelines/3145905778) passed. Earlier local extracted-model results could not be independently verified and are withdrawn. Physical sleep, long wake and battery behavior remain unqualified.

## References
- [Apple IOKit Managing Power](https://developer.apple.com/library/archive/documentation/DeviceDrivers/Conceptual/IOKitFundamentals/PowerMgmt/PowerMgmt.html)
- [Linux device power management](https://www.kernel.org/doc/html/latest/driver-api/pm/devices.html)
- [Drowsy power management](https://doi.org/10.1145/2815400.2815414), Scite search result; general energy context, no evidence for Apple donor event delivery.
