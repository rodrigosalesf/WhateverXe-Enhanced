# XeGfx — Foundation / Performance First

Resumed 2026-12-06 on the isolated E7.1-B branch. Baseline e42c552d2620a588ecc8a805587276660499dc25; preserve production WhateverXe, EFI and installed system. PR #38 remains draft. No installation authorization.

## Pre-build gate

The four experimental build labs now depend on a common read-only Ubuntu workflow: Python syntax, existing firmware/PCI/ABI refusal tests, Clang static analyzer and ASan/UBSan on the portable passive observer contract. The firmware object lab also depends on successful firmware preparation. This is a fast host gate; it does not analyze the entire imported i915 tree or the kernel-only sections of Probe.cpp, prove ABI compatibility, or replace the existing signed binary, source pin and target collection checks. Cancellation, missing evidence or any failure does not authorize a test. Third-party source review and additional analyzers are separate pending work.

## Research and implementation order

* A (0–3): preserve the completed passive physical receipt; audit stage 1 CPU/thread/VM/lock lifetimes and stage 2 PCI enumeration. Stage 2 snapshot is not exclusive ownership. The link-lab generated PCI probe currently lacks the explicit scan/client limits and invalid-read checks present in the independent passive observer; qualify a bounded fail-closed implementation with negative controls before physical activation. Stage 3 DMA/MMIO remains blocked; validate ownership, mappings, ordering, interrupt lifetime and cleanup separately. Audit exact pinned upstream, not moving branch tips.
* B (4–6): ADL-P firmware provenance, GT, exposed engines, guarded readback and offscreen workloads; no assumed Metal capability.
* C (7–8): power and memory management, display and macOS integration, process sharing and compositor contracts.
* D (9): compare reproducible frame latency, CPU overhead, sustained performance and energy versus the stable baseline and Linux. 60 Hz frame budget is 16.67 ms, a target not a measured result.

## Technical references

- Apple IOKit fundamentals: https://developer.apple.com/documentation/kernel/iokit_fundamentals
- Apple IOKit architecture and object lifetime: https://developer.apple.com/library/archive/documentation/DeviceDrivers/Conceptual/IOKitFundamentals/ArchitectOverview/ArchitectOverview.html
- Apple mutex/spin lock contracts: https://developer.apple.com/documentation/kernel/1553021-iolockalloc and https://developer.apple.com/documentation/kernel/1553017-iosimplelockalloc
- Linux DMA mapping: https://docs.kernel.org/core-api/dma-api-howto.html (device addresses are not CPU virtual addresses; map/unmap and direction contracts must be adapted, not guessed).
- Linux MMIO ordering: https://docs.kernel.org/6.17/driver-api/device-io.html
- LLVM host checks: https://clang.llvm.org/docs/AddressSanitizer.html and https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html

## Physical release boundary

Keep source evidence, host tests, ABI/firmware and actual runtime evidence separate. No stages >=3, firmware upload, accelerated ownership or global installer. A separate EFI on the production volume is not independent isolation. No live unload or forced detach. Record exact source, host and target OS, artifact digest, negative controls and results. No repeat of unchanged stage-zero physical test.
