# Changelog

## Enhanced v1.0.13 — unreleased

- Extend Display13 spatial-policy CPU regression coverage for disabled and external outputs, preserving native output depth and unrelated flags; require existing color and visual-model checks and retain owner-only engineering analysis on the visual-continuity development branch. No kernel behavior change.

## Enhanced v1.0.12 — unreleased

- Consolidate scheduler and memory qualification: require the targeted regressions explicitly in automated host validation, extend only the benchmark job timeout from 10 to 20 minutes, and document the exact-source and physical qualification gates. No kernel behavior change.

- Reduce CSB fatal formatter stack temporaries by selecting the published return suffix or immutable zero backing once. Keep acquire publication checks, diagnostics and the 2048-byte stack budget; add an extracted Darwin-target frame regression and runtime suffix checks.

- Gate CSB return-field diagnostics on their own acquire-published handler-return marker in live/startup exporters and fatal formatting. Preserve all prefix fields and existing wire width, hide unpublished suffixes and add full-slot regression coverage. Native admission, dispatch and recovery unchanged.

- Avoid intermediate GGTT map and completed host IRQ receipt copies in live diagnostics using OSData's documented immediate copy/zero-fill contract. Preserve live schema, staged partial histories, failure propagation and GPU synchronization policy; extend extracted publisher tests.

- Prevent catch-up bursts in the read-only memory collector by requiring a quiet interval after each capture; retain GART used/free observations and gap-aware counter segments to investigate progressive slowdown. Document a matched early/late ordinary-use evidence protocol. No kernel or native allocation policy change.

- Reject short CPS allocations before either native address getter and invalid CPU backing before the GPU getter; retain single-release cleanup and published-buffer reuse. Verify retries and read-only reuse across 4/8 KiB in the actual extracted preparation fixture, and keep context-cache tests active under NDEBUG. Native allocation and retirement policy unchanged.

- Compact CSB, wait and IRQ receipt backing by 744 KiB on x86_64, retaining all slots, live schema 4, startup property limits and existing release/acquire publication. Expand actual-publisher regressions; native allocation and recovery policy unchanged.

- Fix CI503 macOS SDK byte-pointer compatibility in compact GGTT startup publication; retain the mutable record reference and tighten the host fixture to the SDK overloads. No change to storage or output schema.

- Compact 1024 GGTT diagnostic map records from 128 to 16 words each, saving 896 KiB of static backing on x86_64. Preserve ready publication, map count, capacity, startup properties and live schema 4; add extracted publisher regressions. No native mapping or allocation policy change.

- Require the reported native CPS allocation extent to cover the requested 4/8 KiB initialization before writing or publishing it. Preserve existing single-release failure, native reuse and cache publication. Add independent extracted-wrapper tests and update the donor fixture. Reject two unprofitable GGTT lookup experiments; preserve the existing implementation.

- Extend the native CSB admission integration fixture to replay the CI211 historical pair at all twelve ring positions and reject an incorrect default handler, with release-active checks. Document the unresolved native ownership and recovery evidence requirements. No production kernel change.

- Keep recovery fixture checks and semantic mutation verdicts active under C++ NDEBUG and Python optimization; bound subprocess duration and require explicit fixture rejection rather than accepting an arbitrary failure. No change to native recovery policy.

- Keep failed CPU translation outputs unpublished in PPGTT chain diagnostics; preserve prior successful observations and mismatch reporting. Test all four failure levels without changing native mapping or recovery policy.

- Publish CPU virtual-memory diagnostic entries only after complete reads; keep successful observations, existing mapping policy and invalid status. Exercise partial reads at each level with release-active tests.

- Require complete scalar reads and nonwrapping address spans in PPGTT diagnostic walks, preserving successful root observations and native mapping behavior.

- Clear incomplete scalar fields in submit-history diagnostic receipts while preserving invalid status, error accounting and pointer guards. Keep the wire format and native scheduler behavior unchanged.

- Extend the owner-only PVS push allowlist to frame-pacing and scheduler-memory-integrity, with additional submit capture/history and startup GGTT host units. Preserve the exact baseline, opt-in and credential guards; add candidate CodeRabbit base configuration. No kernel behavior change.

- Define scheduler and memory integrity requirements using CI #486 as the development baseline; defer reverse display handoff until the last functional package.
- Make native submit-capture scalar widths explicit with unsigned conversions and regression cases for adjacent high bytes. Preserve field encoding, admission, copy ordering and ownership checks; clarify the binding development baseline and public quality requirements.

## Enhanced v1.0.11 — unreleased

- Analyze 3–10 matched presentation captures with `tools/e6_ui_probe.py --repeat`; report per-run ranges and reject incomplete or incompatible evidence. Offline analysis only; no driver change or performance claim.
- Compare 3–10 ordered A/B pairs with `--repeat` and `--reference-repeat`, reporting per-pair latency, pacing and admission differences without pooling receipts or certifying gains.
- Separate drawable acquisition, command setup, precommit setup, Metal CPU scheduling interval and completion-lock wait in the bounded presentation probe. Optional timings remain unknown unless complete across comparisons; use the same probe build in both arms. No driver policy change.
- Preallocate 90 value-type frame receipts in the presentation probe instead of ten growing dictionaries. Snapshot under the existing lock and format JSON outside it; retain optional fields, zero values, callback ordering and the existing command admission policy. Add a GPU-free Swift receipt self-test to CI. No claim of desktop or driver performance gains.
- Skip already-resolved interior ranges in startup GGTT receipt selection while retaining newest-record semantics, immutable history and native PTE validation. Add overlap oracle cases and synthetic benchmark patterns. No mapping ownership, PTE writes or scheduler policy change.

- Derive pending ring-page mask directly in bounded submit diagnostics, visiting only selected pages in original ascending order, including wrap and empty cases. Preserve copy attempts, partial-copy evidence, native validation and submission ordering; no live scheduler policy change.

- Skip one-shot Alder Lake-N execution/fault observations whose image-lifetime slots are already reserved or published before the existing BAR/ACK lookup. Keep native admission, CAS ownership, release publication, fresh-slot ACK checks and forcewake unchanged. Bypass queue-trace finish on an empty reservation mask. Host regressions exercise extracted native collector code; no measured GPU or Alder Lake-P desktop gain.

## Enhanced E6 — unreleased

- Integrated candidate: retained precision/rounding receipt parity, RPe capture, metadata-only default, revalidate CSB submit generation/sticky state, private adversarial test fixtures. Original CSB root cause and red shutdown logo remain unresolved. See docs/E6-INTEGRATED-CANDIDATE.md.

- Model-scoped optional spatial dithering and truncation, matched conditional register evidence on reference Acer, Metal offscreen RGB8/RGB10A2/FP16 tests; not physical panel precision certification.
- CSB intake late-DMA fallback, sticky-error boundary checks, null streamer admission, bounded panic formatting and real incident regression fixtures.
- Improved IORegistry collector and bounded 3–60 minute workload harness with periodic scheduler evidence and baseline rejection.
- CI #213 passed host tests/build/analyzer; physical CI #211 failed prolonged scheduler test. Same-identity rejection, recovery ABI and red shutdown logo remain unresolved. No final release, merge or claim of sustained stability.
- EFI/audio frozen; former E7 audio/wake roadmap retired on 30 Nov 2026; Metal 3/media renumbered E7.

## 0.8.6-enhanced-e5.1

- Final candidate: preserves RC2–RC9 CSB admission, reset deadline, sample consistency, recursive drain and reset overlap guards, and opt-in recent receipts.
- Bounds existing LOAD observer reads and rejects absent input pointers; no additional MMIO, scheduling or recovery policy changes.
- Flags suspect memory accounting values without rewriting counters; adds a UUID-bound three-minute qualification harness and host regression tests.
- RC9 short physical evidence is encouraging; final candidate requires its own CI and hardware check. Prior same-identity panics, cross-CPU ownership and deferred recovery remain unresolved. Long-duration stability, frequency gains, media acceleration and battery savings are not certified.
- Tahoe 4K playback difficulty was also reported with upstream; exact codec/driver A/B remains incomplete. E6 covers Metal 3 and media research; E7 covers HDMI audio and sleep/wake.
- See [final qualification](docs/E5.1-FINALIZATION.md). Publish only after review and physical gate; do not confuse a draft or CI pass with qualification.

## 0.8.6-enhanced-e5

- Integrates upstream 0.8.6 and the E5 read-only diagnostics, scoped graphics restoration safeguards, Metal validation tools and installation preflight.
- Adds redacted paired HDMI observations, offline native HDMI payload and transaction preparation, and reference ABI auditing. No active HDMI audio fix or new audio hooks; actual playback remains unresolved.
- Adds memory-counter anomaly and temporal diagnostics without modifying allocation accounting.
- See [E5 finalization and deferred qualification](E5-FINALIZATION.md). Publication requires combined CI and artifact verification; no new hardware qualification or performance claim.

## 0.8.6

Use with WhateverXe Graphics 0.4.5.

### Added

- On Tiger Lake laptops whose internal eDP display goes dark when macOS takes over from the boot screen, `-wex-tgl-edp-keep` lets you try keeping the firmware display mode. This can retain a lower color depth.

### Fixed

- Fix a timeout when re-establishing the internal eDP link after display sleep.
- Fix incorrect color-depth signaling when macOS reuses an existing eDP or DisplayPort link.
- Fix an unnecessary delay during DisplayPort link training on displays that advertise extended receiver capabilities.
- Fix a hardware video processing stall that could occur if interrupt retry setup failed at startup.

## 0.8.5

Update WhateverXe to 0.8.5 and keep WhateverXe Graphics at 0.4.5.

### Fixed

- Fix an issue in WhateverXe 0.8.4 that prevented Safari from loading a library required for hardware video decoding with WhateverXe Graphics 0.4.5.
- Fix a startup issue on some laptops where the internal display stayed black or graphics acceleration was unavailable after the firmware handed over the display.

## 0.8.4

Update WhateverXe and [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases) together.

### Fixed

- Fix an issue on some laptops where the internal display worked but Metal and hardware video acceleration were unavailable.
- Fix a framebuffer allocation failure that could leave the display blank at startup when the image ends partway through a memory page, as on some 2880×1800 panels.
- Fix display startup on supported Alder Lake and Raptor Lake systems where an unused USB-C display port could block the boot display.
- Fix an eDP handoff failure where the panel could keep display stream compression enabled when switching to an uncompressed link.
- Prevent a kernel panic when the driver cannot identify a video engine interrupt in time.

## 0.8.3

### Added

- Add experimental VESA AUX brightness control for internal eDP on Alder Lake and Raptor Lake. Hardware validation on internal panels is pending.

### Fixed

- Improve experimental internal eDP support on Alder Lake and Raptor Lake at startup and after display sleep.
- Fix a GPU recovery failure that could stall a normal restart after a graphics hang.

## 0.8.2

Update WhateverXe and [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases) together.

### Fixed

- Fix a regression introduced in 0.8.1 that could leave displays black after macOS starts.

### Added in 0.8.1

- Add experimental 10-bit framebuffer support for the supported MIPI DSI panels.

### Fixes from 0.8.1

- Preserve firmware display output when only one of the two graphics components is installed.
- Correct missing or duplicate display wake notifications after system sleep.
- Fix graphics memory mapping at buffer boundaries.

## 0.8.0

Use the latest [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases) package with this update.

### Added

- Add Raptor Lake-U graphics support.
- Add experimental system sleep/wake support, tested on MIPI DSI laptop configurations with Big Sur and Tahoe and model-specific ACPI settings.
- Add an optional 60 Hz mode for matching MIPI DSI panels in MiniBook X N100 and U300.

### Fixed

- Fix a regression introduced in 0.7.0 that disabled graphics acceleration on some supported Tiger Lake configurations.
- Fix restart and shutdown with the supported MIPI DSI panels, and accelerated startup with USB-C displays already connected.
- Fix rotated MIPI DSI display-mode selection and improve display restoration after sleep.
- Improve compatibility with supported macOS updates when kernel or system-driver code placement changes.

## 0.7.0

Use the latest [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases) package with this update.

### Added

- Add USB-C DisplayPort Alt Mode output on Alder Lake-class GPUs, including multi-display startup and reconnection.
- Add experimental MIPI DSI display support with graphics acceleration, brightness control, display off/on, rotation, HiDPI and external-display coexistence. Tested on GPD MicroPC 2 and CHUWI MiniBook X N100 only; do not expect it to work on other devices. System sleep/wake remains unsupported.

### Fixed

- Fix graphics initialization and acceleration on additional supported Tiger Lake and Alder/Raptor Lake GPU variants, including single-channel configurations.
- Fix graphics initialization on compatible Sequoia and Tahoe updates without requiring an exact OS build match.
- Fix display freezes during cursor resizing and improve multi-display startup and display off/on with MIPI DSI panels.
- Fix system power-off hangs with a USB-C display connected on Alder Lake-class GPUs.

## 0.6.1

Use the latest [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases) package.

### Added

- Add experimental internal display (eDP) and brightness support for Alder Lake-N / Twin Lake and Alder Lake-H/P/U / Raptor Lake-H/P/U GPUs. Not yet tested on hardware.

### Fixed

- Fix DEBUG boot freezes and restart loops caused by excessive kernel stack usage.

## 0.6.0

Use the latest [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases) package.

### Added

- Add Alder Lake-H/P/U and Raptor Lake-H/P/U GPU support with automatic resource detection and VBT-selected fixed HDMI routes.
- Add experimental fixed TC DisplayPort output with matching AUX wiring; Alder Lake-H has been tested through a DP-to-HDMI adapter.
- Support startup with multiple fixed TC displays, including supported firmware-scaled boot displays.

### Fixed

- Improve display clock ownership, output shutdown and reuse across the shared external-display paths.
- Stop display teardown and reuse when required shutdown steps fail.
- [WhateverXe Graphics 0.3.0](https://github.com/b00t0x/WhateverXe-Graphics/releases) fixes shader compilation failures on Sonoma–Tahoe by expanding supported AIR inputs.

Alder Lake-H hardware checks cover Big Sur–Tahoe. Other newly accepted mobile configurations remain untested. Internal panels and Type-C-managed output on the newly supported mobile GPUs still need implementation; existing DisplayPort reconnection and Sequoia App Store video hangs remain unresolved. See the [README](https://github.com/b00t0x/WhateverXe#tested-features-and-known-issues) for coverage and limits.

## 0.5.0

The newly added GPUs require [WhateverXe Graphics 0.2.0](https://github.com/b00t0x/WhateverXe-Graphics/releases). Its rendering fixes also benefit previously supported GPUs; updating both components is recommended.

### Added

- Add Alder Lake-S graphics acceleration and HDMI/DisplayPort output, including compatible USB-C wiring and up to three displays.
- Accept Tiger Lake-H45, Alder Lake-HX and Raptor Lake-S/HX using shared support. These configurations still need hardware testing.
- Use firmware information to configure more display layouts automatically.

### Fixed

- Avoid some startup panics caused by display hardware not being ready.
- Restore Safari graphics-driver access regardless of where macOS installs Safari updates.
- [WhateverXe Graphics 0.2.0](https://github.com/b00t0x/WhateverXe-Graphics/releases) fixes observed Chrome drawing failures and rendering errors on smaller integrated GPUs.

DisplayPort/USB-C reconnection can still freeze the computer. See the [README](https://github.com/b00t0x/WhateverXe#tested-features-and-known-issues) for tested configurations and other known issues.

## 0.4.0

Add experimental Tiger Lake laptop display support and automatic Display 13 tiling selection.

- Read connector routing from structurally valid firmware VBT tables even when their checksum is stale, while retaining bounds and connector checks.
- Add Tiger Lake internal eDP output with EDID-derived color depth, firmware-derived panel setup and brightness control with SSDT-PNLF.
- Add firmware-selected Tiger Lake USB-C DisplayPort Alt Mode output, including PHY, AUX and lane assignment handling.
- Keep eDP scrambler settings synchronized with the panel during link training to restore normal output after display sleep.
- Remove the `-wex-nopanel` boot argument: it is no longer needed because internal displays are detected automatically on laptops and mini PCs.
- Select Y-tiled scanout automatically on the supported Display 13 backend, removing the OpenCore `AAPL,GfxYTile` requirement.

Laptop display and brightness checks cover Big Sur through Tahoe. HDMI and both tested USB-C ports passed reconnection checks on Tahoe; Tiger Lake and Alder Lake-N mini PCs passed Big Sur/Tahoe regression checks. Automatic Display 13 Y tiling was verified on Alder Lake-N with Big Sur and Tahoe.

This update does not require updating or reinstalling the WhateverXe Graphics package. Fixed DisplayPort reconnection remains a known issue, and system sleep is not validated; see the [README](https://github.com/b00t0x/WhateverXe#tested-features-and-known-issues) for coverage and limitations.

## 0.3.0

Xe-LP graphics compatibility for the configurations described in the [README](https://github.com/b00t0x/WhateverXe#compatibility).

- One WEX binary supports Big Sur through Tahoe on the implemented Tiger Lake and Alder Lake-N / Twin Lake backends.
- Graphics installation uses the signed [WhateverXe Graphics pkg](https://github.com/b00t0x/WhateverXe-Graphics/releases), with no Xe System-volume patch or OCLP dependency.
- Includes cross-version OS/driver ABI adaptations, OpenCL compatibility and late semaphore mapping invalidation fixes.
- Supports signed Data graphics bundles with Mod AMFIPass, without `amfi=0x80` or `ipc_control_port_options=0`.
- Preserve debug information in the bundled dSYM before stripping the kext.
- Tiger Lake and Alder Lake-N have completed the six-OS functional checks described in the README. Known issues and hardware coverage limits still apply.

## 0.2.3

Fix DisplayPort startup and hotplug issues.

- Fix a kernel panic when booting with only DisplayPort connected.
- Fix DisplayPort detection when first connected after an HDMI-only boot.

The text-rendering fix is provided separately by the Xe root patch in [OpenCore Legacy Patcher 3.0.0-rc.3+m.2](https://github.com/b00t0x/OpenCore-Legacy-Patcher/releases/tag/3.0.0-rc.3%2Bm.2).

## 0.2.2

Xe-LP graphics compatibility for the configurations described in the [README](https://github.com/b00t0x/WhateverXe#compatibility).
