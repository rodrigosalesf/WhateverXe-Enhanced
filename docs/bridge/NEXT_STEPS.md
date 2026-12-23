# Next steps

Checkpoint state for `research/whateverxe-xegfx-native-backend` is recorded in
`CHECKPOINT.md`. NEXUS First Light ran on the reference GPU on 2026-12-23: a deterministic
transformation executed through the owner contract on the physical Intel Xe-LP device and
matched an independent CPU reference byte for byte (`docs/bridge/NEXUS_EXECUTION.md`). That
makes Metal-assisted execution the first `HARDWARE_VALIDATED` route; direct engine submission
remains blocked.

Stage 1 of the cooperative backend is done: the owner-side contract, the
IOUserClient transport and a host-proven end-to-end loopback proof all exist and are covered
by CI. The remaining work is reaching hardware (Stage 2: `/dev/dri` + DRM ioctl subset,
Stage 3: bounded engine submission, Stage 4: codecs) plus the physical boot validation.
None of these steps require changing SIP/AMFI or the SSD EFI.
Do not load XeGfx or treat native VideoToolbox as XeGfx execution.

0. **Owner-side cooperative media/engine service inside WhateverXe (B2/B8) — Stage 1 done**
   - Delivered on this branch: `WhateverXeBridge/Core/WexBridgeOwnerService.hpp` (versioned,
     fixed-size, bounded contract: 11 operations, owner-side address window, resource quota,
     loopback backend) and `WhateverXe/kern_xe_bridge_service.hpp` (IOService + IOUserClient
     transport, single selector, fixed-size in-band records, session binding, one call at a
     time). Both are opt-in behind `-wexbridge` and fail closed.
   - Proven end to end on the host: `tests/wexbridge_owner_service.cpp` runs
     submit -> fence -> readback through the same contract the kernel transport drives, and
     `build/tools/wexbridge e2e` emits a deterministic pass/fail JSON. `hardwareDispatch`
     stays 0: this is contract proof, not hardware execution.
   - Still outstanding from this item: codec submission routed through existing owner
     scheduler/CSB paths, per-operation completion on real hardware, coherency, timeout/
     cancel/retirement against a live device, and reset/power coordination. Do not copy
     XeGfx's kernel stack or expose raw memory/MMIO/commands.

1. **Maintainer physical boot of the hook and transport (B4)**
   - On an experimental USB EFI only, boot with `-wexbridge` added to existing WhateverXe
     flags. Capture `build/tools/wexbridge-probe`, `kmutil showloaded --list-only`, kernel log
     lines containing `WexBridge`, and a baseline boot without the flag for comparison.
   - Expected: `WexBridgeState=active`, `WexBridgeTransport="iokit-userclient"`,
     `WexBridgeSubmissionBackend="loopback"`, `WexBridgeHardwareDispatch=false`, identity
     fields matching `8086:46a3`, no new kext dependencies, no panic, no change to
     display/accel.
   - This is the first point at which the transport is exercised by a real IOConnect call.
     Until it passes, treat every later hardware step as blocked. If a mismatch appears, fix
     it before going further.

2. **Stage 2 — userspace surface: `/dev/dri` node + DRM ioctl subset**
   - Add a bounded device node and a small, validated DRM ioctl subset on top of the existing
     transport, sized for out-of-line (descriptor) arguments, which the current in-band
     contract deliberately refuses. Optional `NMXAccel` compatibility work belongs here.
   - Keep every new entry point behind `-wexbridge`, fail-closed, and behind the same
     fixed-size/no-pointer discipline for anything that stays in-band.

3. **Stage 3 — bounded engine submission**
   - Execlist context, doorbell and fence only, driven by an already-owned engine primitive.
     Prove one small real operation end to end (submission -> completion fence -> readback)
     before integrating codecs, on an authorized experimental USB EFI boot.
   - Keep `WexBridgeHardwareDispatch=false` until that hardware evidence exists.

4. **Stage 4 — connect the preserved XeGfx codec logic to the owner service**
   - The license-compatible XeGfx video/Vulkan source subset is preserved and hash-pinned in
     `XeGfxAdapter/Backend/XeGfxVideo` and `Compatibility/Vulkan` (see `XEGFX_VIDEO_ORIGIN.md`).
     Add the in-repo build script/adapter only now that the owner contract exists; keep the
     unmodified Vulkan path fail-closed when no XeGfx DRM/Vulkan device is available.
   - Bind bridge `SubmitRequest`/`MediaPlan` to the owner service behind `-wexbridge` with a
     fail-closed path; keep hardware submission feature bit off until tests and hardware
     evidence exist. First target VP9 P0/P2 or the smallest validated engine operation, then
     H.264/HEVC encode, AV1/HEVC decode, using real fixtures and reference hashes.
   - Preserve the native VideoToolbox XeVP9 path as a clearly labelled fallback/control; never
     attribute its results to XeGfx.

5. **Colour integration (display)**
   - Study whether WhateverXe's Display13 pipeline has a safe colour-stage seam; wire
     `Display/WexBridgeColour.hpp` only behind `-wexbridge` and only after register-level
     qualification. Add readback/CRC checks against a software oracle on test patterns.
   - Until then, keep the port as hosted math only.

6. **Zero-copy/IOSurface work (B5)**
   - Define owner-issued surface provenance (IOSurface backing, lifetime, protection bits)
     instead of relying on flags supplied by a client. Extend `SurfaceDesc` with opaque
     owner token, and make `Direct` require matching owner token in addition to layout.
   - Keep protected content always rejected; add tests for detach/close races at the owner
     boundary.

7. **Kernel-side hardening and tests**
   - Add a TinyCC-style host-unit replay of `kern_xe_bridge.hpp` logic (mapFamily/Display/GT,
     property publication) with mocked IORegistry; compile with `-Wall -Wextra` clean.
   - Add a host-side model of the transport's refusal rules (descriptor arguments, size
     mismatch, second `OwnerOpen`, call without session) so the fail-closed behaviour is
     covered without booting a kernel.
   - Document and test concurrency if bridge state ever becomes shared across threads/CPUs;
     the transport already serialises on one `IOLock` and the contract is single-threaded.

8. **CI and packaging follow-through**
   - Keep `.github/workflows/ci.yml` steps for `wexbridge selftest`, `wexbridge e2e`, the
     `wexbridge_owner_service` host test, tool build/ad-hoc signatures, package.py-based
     candidate packaging and artifact upload (already added on this branch); record run
     URL/result in `TEST_RESULTS.md` after push.
   - Add a job that downloads the uploaded candidate artifact and runs `verify_candidate.sh`
     from a clean checkout to prove artifact reproducibility.

9. **Optional upstream tracking**
   - Re-audit XeGfx if a future release adds a permissively licensed standalone kernel media
     interface or removes PCI ownership conflicts. Re-pin SHA-256 hashes if parsers/colour
     files change; never silently update vendored bytes (tests fail on mismatch by design).
