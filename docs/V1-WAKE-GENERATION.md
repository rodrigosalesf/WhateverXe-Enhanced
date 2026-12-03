# v1.0.07 — Wake generation validation

## Finding and scope
The shared Display13 wake notifier captures restoreEpoch under the owner lock, then restores ports and sends framebuffer notifications without that lock (required for native reentry). Its only generation recheck was after all notifications. If a new restore generation became visible during those unlocked operations, the old attempt could still send subsequent notifications before returning false. Add checks immediately after port restoration, before retaining each peer and after each notification boundary. Stop on observed generation mismatch, release any retained framebuffer and let the existing completion guard release the busy flag. Keep event selection, native delegation and stable-epoch receipt unchanged. Early supersession returns false without publishing a new success receipt. No locks across native calls, new register access, timer, power policy, EFI change or hibernation setting. This detects observed generation changes, not atomic exclusion of all concurrent transitions: an already-entered callback cannot be recalled, and the check-to-call interval remains subject to native serialization. No proof that this interleaving occurred on the Acer.

## Test evidence
Local isolated C++17 generation-order harness, clang++ -Wall -Wextra -Werror -fsanitize=address,undefined: original failed the assertion of zero notifications after a changed restore generation (exit 134); corrected model passed all three cases (exit 0), including a generation change during the first notification and the unchanged generation. This is a manually extracted ordering model, not full driver execution. The existing repository fixture extracts the production notifier and is extended for changes during port restore, DidWake and DidPowerOn, balanced retains and callback guard, and normal retry. GitHub/GitLab validation required. Physical sleep, long wake and battery behavior remain unqualified.

## References
- [Apple IOKit Managing Power](https://developer.apple.com/library/archive/documentation/DeviceDrivers/Conceptual/IOKitFundamentals/PowerMgmt/PowerMgmt.html)
- [Linux device power management](https://www.kernel.org/doc/html/latest/driver-api/pm/devices.html)
- [Drowsy power management](https://doi.org/10.1145/2815400.2815414), Scite search result; general energy context, no evidence for Apple donor event delivery.
