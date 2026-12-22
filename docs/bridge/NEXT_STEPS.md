# Next steps

Checkpoint state for `research/whateverxe-xegfx-native-backend` is recorded in
`CHECKPOINT.md`. Priority for the next session is the cooperative backend (roughly 80% of
effort): owner-side contract, communication, memory/context sharing, bounded submission and
fences, then codecs and tooling. None of these steps require changing SIP/AMFI or the SSD EFI.
Do not load XeGfx or treat native VideoToolbox as XeGfx execution.

0. **Implement the owner-side cooperative media/engine service inside WhateverXe (B2/B8)**
   - Add a versioned, fixed-size, bounded owner contract in `WhateverXe/kern_xe_bridge.hpp`
     (and supporting headers as needed) for media context creation, resource allocation/import
     into the owner's GPU address space, validated codec submission routed through existing
     owner scheduler/CSB paths, per-operation completion/fence, coherency, timeout/cancel/
     retirement and reset/power coordination. Keep it opt-in (existing `-wexbridge` gate) and
     fail-closed. Do not copy XeGfx's kernel stack or expose raw memory/MMIO/commands.
   - Prove one small real operation end to end (submission -> completion fence -> readback)
     before integrating codecs. Prefer an already-owned resource/engine primitive and verify
     on an authorized experimental USB EFI boot.
   - Only if needed, add a bounded lab transport (fixed-size records, no pointers/raw
     addresses) for a userspace client; keep the first proof host/kernel-only if possible.

1. **Maintainer physical boot of the read-only hook (B4)**
   - On an experimental USB EFI only, boot with `-wexbridge` added to existing WhateverXe
     flags. Capture `build/tools/wexbridge-probe`, `kmutil showloaded --list-only`, kernel log
     lines containing `WexBridge`, and a baseline boot without the flag for comparison.
   - Expected: `WexBridgeState=active`, `WexBridgeHardwareDispatch=false`, identity fields
     matching `8086:46a3`, no new kext dependencies, no panic, no change to display/accel.
   - If a mismatch appears, treat as blocker and fix before any further hardware step.

2. **Connect the preserved XeGfx codec logic to the owner service**
   - The license-compatible XeGfx video/Vulkan source subset is preserved and hash-pinned in
     `XeGfxAdapter/Backend/XeGfxVideo` and `Compatibility/Vulkan` (see `XEGFX_VIDEO_ORIGIN.md`).
     Add the in-repo build script/adapter only when the owner contract exists; keep the
     unmodified Vulkan path fail-closed when no XeGfx DRM/Vulkan device is available.
   - Bind bridge `SubmitRequest`/`MediaPlan` to the owner service behind `-wexbridge` with a
     fail-closed path; keep hardware submission feature bit off until tests and hardware
     evidence exist. First target VP9 P0/P2 or the smallest validated engine operation, then
     H.264/HEVC encode, AV1/HEVC decode, using real fixtures and reference hashes.
   - Preserve the native VideoToolbox XeVP9 path as a clearly labelled fallback/control; never
     attribute its results to XeGfx.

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
