# v1 stability batch: monotonic submission history

## Evidence
The pre-existing receipt ring assigns an attempt sequence before acquiring a slot's non-spinning gate. A delayed writer can acquire a recycled slot after a newer writer and overwrite its receipt with an older sequence. This is a diagnostic integrity defect, not proof of the cause of a physical freeze. Preserve the newer receipt, reject duplicates and sequence zero, and allow subsequent newer receipts. No new device access, wait, allocation, or scheduling policy.

The repository regression tests for stale/duplicate sequence admission passed in [GitHub CI #438](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46985289963) and [GitLab #93](https://gitlab.com/whateverxe-enhanced/whateverxe-enhanced/-/pipelines/3145593589). Earlier local extracted-harness results could not be independently verified and are withdrawn. No physical freeze-resolution claim.

## Research boundaries
- [Linux v6.12 i915 execlists](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_execlists_submission.c): compare active/pending ownership, CSB consumption and serialized reset. Do not copy Linux scheduler decisions into the donor.
- [Linux i915 reset implementation](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/1f57f68c4dd101e5e8ffc9ffa6428f45bcdd776a/drivers/gpu/drm/i915/gt/intel_reset.c): recovery and remaining request ownership require explicit coordination.
- Scite literature search: [Deadline-Based Scheduling for GPU with Preemption Support](https://doi.org/10.1109/rtss.2018.00021), [Algorithmic Techniques for GPU Scheduling: A Comprehensive Survey](https://doi.org/10.3390/a18070385). These establish general preemption overhead and architecture-dependent policy constraints, not Xe-LP donor ABI or an implementation prescription.

## Qualification
GitHub native DEBUG/RELEASE build and packaged artifact audit; GitLab independent exact-source Linux tests, sanitizer and security gates. Physical qualification remains separate. Same-submission rejection, display shutdown artifacts, HDMI and sleep recovery are unresolved; no change to RC6 or frequency policy.
