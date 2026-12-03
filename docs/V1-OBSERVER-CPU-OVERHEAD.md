# v1.0.05 — Reduce synchronous observer CPU overhead

## Scope
The existing Display13 gamma upload already uses a read-only sequentially consistent CPU owner predicate. Extend that predicate to the Display13 GMBus **receipt observer** and the legacy TGL gamma receipt/nesting checks. The previous add-zero is a read-modify-write semantic operation; a full barrier is not needed merely to identify the calling thread. The new predicate also refuses a zero identity and accepts the existing volatile GMBus owner representation. Keep CAS claim and release unchanged. Keep GMBus polling admission itself unchanged, and preserve an explicit sequentially consistent fence at the existing legacy gamma hardware readback boundary. No MMIO address, order, count, poll budget, timing policy, GPU frequency, RC6, boot flag or display mode is changed. This is a CPU-path optimization, not evidence of a faster WindowServer or a modified GPU scheduler.

## Verified CI evidence
The repository display13_color fixture and [GitHub CI #441](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46994026701) / [GitLab #96](https://gitlab.com/whateverxe-enhanced/whateverxe-enhanced/-/pipelines/3145775577) passed. The previously stated local timing ranges, generated instructions and sanitizer results were not independently verified and are withdrawn. A read-only atomic load replaces the add-zero operation, but no measured speedup or physical energy/FPS gain is claimed.

## Research and validation
- [GCC legacy atomic builtins](https://gcc.gnu.org/onlinedocs/gcc/_005f_005fsync-Builtins.html) and [atomic memory model](https://gcc.gnu.org/onlinedocs/gcc/_005f_005fatomic-Builtins.html): distinguish read-only ownership from full barriers; do not apply this change to hardware synchronization.
- Prior Scite frame-time research: [Impact of Graphical Fidelity and Frame-Time Stutter](https://doi.org/10.1145/3804493). Frame-time tails matter independently of average rate; no inference of macOS gain from this paper.
- Existing `display13_color` CPU fixture adds volatile-owner comparison and invalid owner tests. GitHub native builds and GitLab exact-source independent tests are required. Future physical comparison must match the CI322-based visual policy, display mode, power/thermal conditions and workload and report P95/P99 alongside average rate.
