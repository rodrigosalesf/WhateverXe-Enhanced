# Changelog

## 0.9.0-enhanced-acer.1

Experimental release for Acer Aspire 5 A515-57, 8086:46A3 / 1025:1616 on Tahoe 26.7.3 with Graphics 0.4.6. Based on Enhanced CI894 with the HDMI port and VP9 integration. Includes the prior E6 display color, power, scheduling and media work. Existing experimental switches remain optional.

1. Keep a working USB recovery EFI. Use OpenCore, Lilu 1.7.2+, [Graphics 0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6) and its AMFIAnchor components. Keep AMFI enabled. Replace WhateverXe.kext on a test EFI, after Lilu. Do not load WhateverGreen alongside it.
2. **HDMI audio** — add `-wex-hdmi-audio -wex-audio-wake -wex-audio-pinbuf`. Connect the TV and select it as output. For ALC256 speakers and headphones see [SimpleHDA layout 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1). Keep TGLDmic separate.
3. **VP9 for advanced users** — back up the entire original VA bundle and any G15VP9 files outside /Library/GPUBundles. Run `python3 preparar-vp9.py --check` against the original driver. Only proceed with a signing identity already trusted by your system. Run `python3 preparar-vp9.py --identity 'Trusted identity' --output ./VP9`. Install the signed bundle and both G15VP9 files in /Library/GPUBundles with root:wheel ownership. Verify with codesign --verify --strict on the installed bundle. Add `-wex-acer-vp9` only with that matching companion. No personal certificates, EFI or Apple VA driver are included.
4. To revert, restore the original bundle, original configuration files and EFI, removing new G15VP9 files if absent before. Restart. EFI rollback alone does not restore the driver.

On this Acer, HDMI audio worked on a TV. Safari and Chrome played 4K60. Hardware-required decoding matched 30/30 reference frames for each VP9 profile 0 and 2, plus 60/60 for a 4K60 profile 0 sample with the optimized verifier. H.264 and HEVC Main10 decoded 30/30 each. Short samples do not establish sustained performance, HDR, encoding, AV1 or VP8 support.

Credits: [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe), WhateverXe Graphics, Acidanthera (WhateverGreen, Lilu, AppleALC), Kohaku and [jkbuha](https://github.com/jkbuha/WhateverXe-contrib/commit/94b8fb60da84079d33e33ace2134d4a9d28cc88a) for HDMI, [rodgod-rr/XeVP9](https://github.com/rodgod-rr/XeVP9/tree/717b5d1e182443258da5bebe6b57624fe834cb74) and [issue #295](https://github.com/b00t0x/WhateverXe/issues/295), laobamac/SimpleHDA, lgs3137, TGLDmic contributors, 91270 and the Enhanced community.

## 0.9.0

WhateverXe-Enhanced 0.9.0-RC1, based on CI829 (`964ef8aa`) and upstream
0.9.0 (`6a928354`). Use with WhateverXe Graphics 0.4.6. Candidate awaiting
physical validation; CI and CPU replays do not establish display or GPU behavior.

### Development after CI858

- Keep incomplete pre-STOP reads out of TGL slot comparisons and bind the
  frozen submission export to the schema dimensions. No RCS policy change.
- Reject ambiguous power, memory and ELD inputs and impossible Metal ramp
  counts. Report the longest run of consecutive long frame intervals.

### Host scheduler candidate after CI854

- Keep the effective RCS priority paired with its native stamp index when an
  idle wait prevents migration on the verified TGL Host Scheduler 5 donor.
  This allows a later retry and prevents debiting an unowned binding on free.
  Adapted from [91270/WhateverXe](https://github.com/b00t0x/WhateverXe/issues/319).
  Display-off synchronization on hardware remains under investigation.

### Display and color

- Integrate owned DisplayPort Alt Mode boot handoff, including closed-lid and
  firmware-mirrored configurations, with per-port PHY loss tracking and bounded
  AUX completion before returning ownership.
- Select a free display path when opening the lid after external-display boot;
  scope watermark updates and latch exclusion to the pipe being updated.
- Complete inherited DP Alt teardown after display power loss when no restore
  occurs, retaining native reset, power, quiescence and real ownership-loss checks.
  A newly observed ownership bit is preserved until its owner can be established.
- Retain explicit PHY-release intent when the final readback fails. Cleanup can
  retire an already-clear claim without treating our own release as owner loss;
  a returning claim is preserved and cannot enable new work or a second clear.
- Admit the optional internal panel only after the complete panel-path install.
  Failed or partial installation restores both owned native call sites before
  external-only startup. Preserve foreign bytes and refuse shared startup if a
  caller or the native lid entry cannot be restored; retain native path counts
  and the existing boot panel when the optional path is unavailable.
- Fall back to VBT panel profile zero only after a complete identity lookup
  misses. Preserve explicit panel selection and verified EDID/backlight facts.
- Retry transient DisplayPort equalization reads within the native budget and
  require interlane alignment on every active lane before accepting training.
- Restrict explicit `-wex-no-edp` wiring to Tiger Lake only; shared ADL-S/RPL-S
  backends keep native AUX behavior, covered by all-family negative regressions.
- Propagate failed scanout allocation through mode completion and free unpublished
  logical buffers while preserving Enhanced publication, IRQ and ownership guards.
- Preserve CI829 E6 ST1/ST2 reference precision for the exact CMN15F5/N156HGA-EA3
  6-bpc panel, internal framebuffer precision, gamma/LUT validation and full/partial
  modeset restoration. Do not apply this panel profile to other displays.
- Preserve Enhanced HiDPI watermarks, 2-PPC CDCLK checks, MBUS slice grouping,
  contiguous backing inspection and power-reference optimizations.

### Accelerator and media

- Integrate upstream Gen12 low-latency AVC VDEnc packet adaptation and native Media
  context routing. This does not qualify Alder Lake-H session creation or add codecs.
- Keep transactional heap-depth, texture-copy, IOSurface and opt-in H.264 pitch
  recovery, CSB/RPS policies and the earliest outstanding media IRQ retry deadline.
- Retain the existing audit-only meaning of `-wex-experimental-push-wait`; the
  unreserved upstream scheduler pre-wait wrapper is not enabled by this integration.
- Keep Tiger Lake table-rate/eDP retention changes scoped to that backend; its
  experimental sleep behavior is not enabled on Alder Lake.
- Preserve AppleIntelTGLCompat 0.8.1 and its 0.5.0 compatible ABI floor. Graphics
  0.4.6, EFI, audio extensions and system protections are unchanged.

### Qualification

- Correct the native AUX/equalization replay boundary for the real string-valued
  framebuffer diagnostic, preserving the production call and existing cases.
- Reject unsupported patch cardinality/length in the scanout fixture before any
  memory access, with required independent positive and negative contract tests.
- Run exact CI829 graphics probes after the candidate on the same Tahoe Intel VM,
  retaining both WebGL gates and separate evidence for each checkout.
- Compile the scanout layout adapter against both the candidate and CI829;
  unavailable original-input replays remain explicitly unexecuted.
- Strengthen gamma destinations, retained RGB8 decisions, watermark binding,
  boot AUX release, retained wake, DP readiness and submitted VDEnc payload checks.
  Native media replays use the same donor bytes that passed identity verification.
- Declare native host/process prerequisites and reject optimized scanout replay
  execution before inputs are loaded; required omissions remain failures.
- Preserve all Enhanced test modes and add upstream production/donor replays for
  DP Alt boot, VBT fallback, AUX/equalization, scanout failure and VDEnc routing.
- Require E6 color producer/consumer and gamma/LUT regressions in the integration
  CI, with negative cases and semantic mutation controls.
- Run the integration branch on Tahoe Intel with DEBUG/RELEASE, package/stack
  audits, Engineering Quality and Qodana. Hardware remains the release gate.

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

## 0.8.7

- Keep the full Display13 MBUS slice group powered for active scanout, including partial allocations shared by secondary pipes. Based on [coolchenK's Display13 fix](https://github.com/b00t0x/WhateverXe/issues/297).
- Add an opt-in Tahoe workaround for the duplicate H.264 encoding surface pitch on the qualified Intel accelerator ABI. Based on [moliyu's investigation and hardware verification](https://github.com/b00t0x/WhateverXe/issues/235#issuecomment-7506029912). See [compatibility and activation](docs/H264-SURFACE-PITCH.md).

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
