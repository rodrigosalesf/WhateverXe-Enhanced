# Next steps

Ordered by dependency; none require changing SIP/AMFI or SSD EFI.

1. **Maintainer physical boot of the read-only hook (B4)**
   - On an experimental USB EFI only, boot with `-wexbridge` added to existing WhateverXe
     flags. Capture `build/tools/wexbridge-probe`, `kmutil showloaded --list-only`, kernel log
     lines containing `WexBridge`, and a baseline boot without the flag for comparison.
   - Expected: `WexBridgeState=active`, `WexBridgeHardwareDispatch=false`, identity fields
     matching `8086:46a3`, no new kext dependencies, no panic, no change to display/accel.
   - If a mismatch appears, treat as blocker and fix before any further hardware step.

2. **Owner-side backend design (B1/B2)**
   - Design an internal WhateverXe media/engine service API owned by WhateverXe (not XeGfx):
     explicit job format, command-buffer validation, memory pinning rules, fence/timeline
     ownership, cancellation, timeout/reset semantics, and per-client accounting.
   - Bind bridge `SubmitRequest`/`MediaPlan` to that service behind `-wexbridge` with a
     fail-closed path; keep hardware submission feature bit off until tests and hardware
     evidence exist.
   - Implement actual NV12/P010 surface allocation via owner-approved memory descriptors and
     validate against real hardware readback (e.g. encode a generated 320x240 frame with
     H.264/HEVC and inspect output with ffprobe on the target).

3. **Colour integration (display)**
   - Study whether WhateverXe's Display13 pipeline has a safe colour-stage seam; wire
     `Display/WexBridgeColour.hpp` only behind `-wexbridge` and only after register-level
     qualification. Add readback/CRC checks against a software oracle on test patterns.
   - Until then, keep the port as hosted math only.

4. **Zero-copy/IOSurface work (B5)**
   - Define owner-issued surface provenance (IOSurface backing, lifetime, protection bits)
     instead of relying on flags supplied by a client. Extend `SurfaceDesc` with opaque
     owner token, and make `Direct` require matching owner token in addition to layout.
   - Keep protected content always rejected; add tests for detach/close races at the owner
     boundary.

5. **Kernel-side hardening and tests**
   - Add a TinyCC-style host-unit replay of `kern_xe_bridge.hpp` logic (mapFamily/Display/GT,
   - property publication) with mocked IORegistry; compile with `-Wall -Wextra` clean.
   - Document and test concurrency if bridge state ever becomes shared across threads/CPUs;
     current design assumes caller serialization and must say so explicitly.

6. **CI and packaging follow-through**
   - Keep `.github/workflows/ci.yml` steps for `wexbridge selftest`, tool build/ad-hoc
     signatures, package.py-based candidate packaging and artifact upload (already added on
     this branch); record run URL/result in `TEST_RESULTS.md` after push.
   - Add a job that downloads the uploaded candidate artifact and runs `verify_candidate.sh`
     from a clean checkout to prove artifact reproducibility.

7. **Optional upstream tracking**
   - Re-audit XeGfx if a future release adds a permissively licensed standalone kernel media
     interface or removes PCI ownership conflicts. Re-pin SHA-256 hashes if parsers/colour
     files change; never silently update vendored bytes (tests fail on mismatch by design).
