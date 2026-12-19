# WhateverXe-Enhanced — Technical guide

[← Back to homepage](../README.md)
[Português (Brasil)](TECHNICAL-GUIDE.pt-BR.md) · [日本語](TECHNICAL-GUIDE.ja.md)

## HDMI sound and hardware VP9 playback

**[Download 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [Source](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

The Acer Aspire 5 A515-57 played 4K60 video in Safari and Chrome. HDMI audio worked on a TV. Speakers and headphones work with the separate SimpleHDA layout 66 update.

**Intel 8086:46A3 · 1025:1616 · macOS Tahoe 26.7.3 · Graphics 0.4.6**

Experimental release for this configuration. VP9 requires the matching XeVP9 companion and a trusted local signature. The kext alone cannot enable it. No new AV1 or VP8 support.

Keep a bootable USB recovery EFI and AMFI enabled. Use OpenCore, Lilu 1.7.2+, Graphics 0.4.6 and its AMFIAnchor components. Never load WhateverGreen alongside WhateverXe. Check SHA256SUMS before testing.

Start with HDMI. Add VP9 only after preparing the signed driver. Keep TGLDmic separate and use SimpleHDA without external AppleALC. To roll back VP9, restore the original VA bundle and configuration files as well as the EFI.

| Component | OpenCore · boot-args |
| --- | --- |
| HDMI · Intel 8086:281C | `-wex-hdmi-audio -wex-audio-wake -wex-audio-pinbuf` |
| VP9 · XeVP9 717b5d1 | `-wex-acer-vp9` |
| SimpleHDA · ALC256 | `shdaid=66` |

### VideoToolbox · hardware required

| Codec | Verified frames |
| --- | --- |
| VP9 P0 / P2 · 640×360 | 30/30 + 30/30 · MD5 |
| VP9 P0 · 3840×2160 60 fps | 60/60 · MD5 |
| H.264 / HEVC Main10 | 30/30 + 30/30 · decode |

Short clips do not establish sustained throughput or HDR.

```sh
git clone --branch v0.9.0-enhanced-acer.1 https://github.com/rodrigosalesf/WhateverXe-Enhanced.git
cd WhateverXe-Enhanced
python3 tools/build.py --release
python3 tools/test.py
ioreg -lw0 | grep -E 'WEXAcerVP9Advertised|IOGVAXDecode|SimpleHDAPlatformDelivered'
system_profiler SPAudioDataType
```

[b00t0x · WhateverXe](https://github.com/b00t0x/WhateverXe) · [Acidanthera · WhateverGreen, Lilu, AppleALC](https://github.com/acidanthera) · Kohaku & [jkbuha · HDMI](https://github.com/jkbuha/WhateverXe-contrib/commit/94b8fb60da84079d33e33ace2134d4a9d28cc88a) · [rodgod-rr · XeVP9](https://github.com/rodgod-rr/XeVP9/tree/717b5d1e182443258da5bebe6b57624fe834cb74) · [#295](https://github.com/b00t0x/WhateverXe/issues/295) · laobamac (SimpleHDA) · lgs3137 (ALC256) · TGLDmic & Enhanced contributors

<details>
<summary>Archive · CI739 and earlier development plans</summary>

[![Latest experimental release: CI739](https://img.shields.io/badge/Download-CI739%20Preview-blue)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview)
[![Target: v1.0.0](https://img.shields.io/badge/Target-v1.0.0%20stable-blueviolet)](#roadmap-to-v100)
[![Status: in development](https://img.shields.io/badge/Status-in%20development-orange)](#release-acceptance)
[![Metal 2 baseline](https://img.shields.io/badge/Metal-2%20baseline-informational)](#validation-scope)

**Intel Xe-LP graphics reliability, display quality and performance for macOS.**

WhateverXe-Enhanced is an independent BSD-3-Clause fork of [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe), derived from WhateverGreen and powered by Lilu. Its goal is to deliver a carefully qualified daily-use graphics solution through defensive engineering, accurate communication with the GPU, measurable improvements and reproducible validation. We aim to exceed the upstream baseline where evidence supports it, not to claim superiority before comparative tests.

**Current public release:** [CI739 Community Preview (0.8.7), experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview). **Development target:** the first official stable release of this independent fork, v1.0.0. It has not been released or qualified yet.

[Releases](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases) · [CI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions) · [Upstream](https://github.com/b00t0x/WhateverXe)

## CI739 release and reproducible validation

**WhateverXe-Enhanced 0.8.7 · Experimental public test build.** Consolidates selected upstream 0.8.7 fixes and Enhanced improvements beyond CI486.

| Area | Included in this preview |
| --- | --- |
| Gradients & colors | Panel-aware dithering and display safeguards; earlier short trials reported subjective improvements. |
| Desktop & HiDPI | Display13 scaling, MBUS, CDCLK and physical watermark timing corrections. |
| Reliability | Bounded CSB/submission history, GGTT safeguards, qualified RPS and scanout inputs. |
| Safari & WebGL | Scoped Graphics 0.4.6 CS dependency admission; physical WebGL 2 validation remains pending. |
| Multimedia | Opt-in H.264 encoder SurfacePitch candidate on eligible Tahoe configurations. |
| Diagnostics | Bounded memory collection and more precise callback latency measurement (not proven performance gains). |

**[Download CI739](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview)** · [CI739 passed](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48184776050) · [Engineering Quality #668](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48184780733) · [Recovery reference CI486](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-ci486)

CI741 ForceWake CCS0 is **not included**; [PR #75](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/75) remains under review. Advanced Metal is paused. Prolonged stability, sleep/wake, HDMI audio and performance remain qualification targets. No calibrated visual comparison, FPS gain or battery improvement has been established for this exact build.

Research archive: [ACC-01–32 and source inventory](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/docs/intel-macos-driver-research/docs/research). Use the [integration branch](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/next-release) for development and the [pinned source](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview) for reproducing the preview. Record exact source/UUID, OS, PCI ID, dependencies, display mode, power and workload. Separate host fixtures, donor replay and physical GPU evidence. See [test contracts](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md), [E6 visual research](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/E6-VISUAL-PERFORMANCE.md) and [frame pacing](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/V1-FRAME-PACING.md). PVS-Studio and OpenSSF Scorecard were skipped in the preview's engineering pipeline; do not count them as passed. Research topics are not shipped features.


## From E1–E6 to one stable release

E1 through E6 are the research and engineering foundations of a single integrated release. Development will use internal candidates and grouped changes; only one final production package will be promoted after all applicable release gates pass. Previously rejected experiments are not automatically carried forward.

| Generation | Foundation to preserve |
| --- | --- |
| E1 — Core Stability | Bounded clock/PCODE waits, sleepable delay accounting, eDP power-state guards. |
| E2 — Hardware Intelligence | Aligned/bounded MMIO, memory reservation validation, physical identity, topology and hardware constraints. |
| E3 — Display Intelligence | Defensive DVMT, DDI/AUX, lane and brightness checks, wake-input diagnostics. |
| E4 — Graphics Stability | GGTT ownership checks, bounded reset paths, verified Metal compute and render workloads. |
| E5 — Optimization and Diagnostics | GPU telemetry, frequency and power observations, frame pacing, memory accounting, flight recorder and installation preflight. |
| E5.1 — Scheduler Stability | CSB safety, exact rejection regression replay, diagnostic checkpoints and ownership analysis. |
| E6 — Advanced Display Quality | Panel-aware output depth, spatial dithering, gradient/banding evaluation, RPS response and display safeguards. |

Integrate only reviewed fixes from the accepted development baseline. Retain compatible upstream corrections independently and reject regressions. Do not use unverified register programming, artificial capability flags or fabricated results.

## Validation scope

The public CI739 preview remains experimental. Metal 2, display quality, graphics correctness and media support are qualification areas. Unexpected freezes, shutdown discoloration, HDMI audio, prolonged sleep/wake and desktop responsiveness remain open release targets. Host checks and successful builds do not establish physical GPU behavior. Detailed investigation records and machine-specific results are not part of the public instructions.

## Roadmap to v1.0.0

All modules below are planned release work, not completed fixes.

**Proposed roadmap extension (December 15, 2026):** [0.9.0 → 1.0.0 research roadmap (PT-BR)](ROADMAP-090-1.0-pt-BR.md). Advanced Metal research is proposed to resume in isolated branches; the CI739 preview's historical status and release claims remain unchanged. Modules 1.0.13–22 extend the plan, with final qualification (1.0.12) performed after applicable work.

| Module | Work and required outcome |
| --- | --- |
| 1.0.01 — Core Consolidation | Inventory E1–E6 commits, regressions and test evidence; reconcile the chosen baseline; retain proven fixes, eliminate duplication and reject regressions. Pin compatible dependencies and configuration. |
| 1.0.02 — GPU Scheduler & Stability | Investigate sudden interface freezes, WindowServer stalls, CSB12 rejection, HWSP/MMIO synchronization, context ownership, queues, interrupts, memory lifetime and native recovery. Exact incident replay, correctness and physical regression tests required. |
| 1.0.03 — Shutdown & Red Apple | Reproduce red shutdown logo; compare warm reboot and cold boot, inspect native display teardown, LUT/gamma/dither and framebuffer restoration. Correct the demonstrated cause, not the appearance alone. |
| 1.0.04 — Display Integrity | Prevent artifacts, flicker, black screens and color corruption; preserve validated spatial dithering, adaptive output depth, gradients, ICC and brightness. Compare screenshots and fixed-exposure panel photos; validate internal/external displays and safe native fallback. |
| 1.0.05 — Smooth Graphics & FPS | Measure presentation intervals, dropped/late frames, stutter while dragging/resizing windows, Dock, Mission Control, Finder, Safari and transparency. Study VBlank, GPU frequency response, queues and memory pressure; compare matched upstream and baseline workloads. |
| 1.0.06 — HDMI Audio & External Display | Investigate EDID audio support, ELD, connector/framebuffer/HDA/codec association and system audio integration. Require actual audio playback, hotplug and wake tests without regressions to internal audio or display. |
| 1.0.07 — Sleep, Wake & Hibernation | Reproduce prolonged sleep failures; compare HibernationFixup configurations and power logs; distinguish system/ACPI issues from GPU restoration. Test lid, AC/battery, display and HDMI recovery. |
| 1.0.08 — Power & Thermal Efficiency | Verify clock/utilization counters, RPS, RC6, DC5/DC6 and ForceWake ownership; compare temperature and power under matched workloads; avoid speculative power policies. |
| 1.0.09 — Metal 2 & Multimedia | Preserve real compute/render correctness; validate textures, heaps, memory coherence, H.264/HEVC decoding and supported encoding; measure 1080p/4K playback and applicable OpenGL/OpenCL. Report unavailable capabilities accurately. |
| 1.0.10 — Build Security & Code Hardening | Review C++/Python/Swift syntax, types, bounds, lifetime, concurrency, error handling, compiler warnings and static findings. Run applicable sanitizers, fuzzing, dependency and CI security checks; no bypass of mandatory checks. |
| 1.0.11 — Release Integrity | Pin source, toolchain, dependencies and exact payload; verify ABI, Info.plist, executable UUID and SHA-256; record SBOM, build provenance and reproducibility limits. Validate installation and rollback; publish the exact qualified artifact. |
| 1.0.12 — Final Qualification | Complete automated and physical tests, resolve release-blocking defects, document OS/hardware coverage, known limitations and rollback. Publish v1.0.0 only after acceptance. |

### Execution batches

1. **A — Foundation:** 1.0.01, establish provenance, evidence inventory and regression baseline.
2. **B — Reliability:** 1.0.02–04, 1.0.06–07, resolve known stability, display, audio and recovery issues.
3. **C — Optimization:** 1.0.05, 1.0.08–09, measure performance and efficiency without regressions.
4. **D — Assurance:** 1.0.10–11, final review and packaging; security and quality checks also run in every preceding batch.
5. **E — Qualification:** 1.0.12, test and promote one stable production artifact.

Each batch has an explicit scope, acceptance criteria, evidence review, implementation, tests, independent checks and a documented decision. A blocked batch remains blocked; no passing status is inferred from unrelated checks.

## Engineering and validation policy

- **GPU communication:** establish documented hardware behavior, exact OS/driver ABI, ownership and state transitions before changing kernel code. Prefer bounded, readable, typed code, minimal justified changes and native fallback. Do not treat simulated behavior as physical evidence.
- **Real implementations:** reproduce defects first, write targeted regression tests, implement the smallest correct fix, review resource lifetimes and error paths, then compare before/after evidence. No cosmetic claims, fabricated capabilities, placeholder fixes or warning suppression to force a pass.
- **GitHub:** use applicable Actions DEBUG/RELEASE builds, compiler diagnostics, CodeQL, Clang-Tidy, Cppcheck, PVS-Studio, Ruff, SwiftLint, sanitizers, CodSpeed, Codecov, SonarQube Cloud, DeepSource, Qodana and CodeRabbit. Record which tools actually ran and which were unavailable or inapplicable.
- **GitLab:** independent host validation with SAST, secret and dependency scanning, Trivy, Gitleaks, OSV Scanner, GCC Analyzer, Valgrind, AFL++, LLVM LibFuzzer, GCovr and compiler comparisons as applicable. Investigate failures, distinguish actionable findings from unfixable dependency issues, document justified dispositions.
- **Research:** use public Intel documentation, Linux i915, Apple developer interfaces, upstream sources and licensed community evidence; use AI-assisted review and research tools to cross-check hypotheses, never as a substitute for tests. Review licenses and retain attribution.
- **Physical tests:** macOS tests on supported reference configurations; Linux can corroborate hardware behavior, but cannot prove macOS compatibility. Use pinned OS, boot configuration, dependencies, loaded binary UUID and comparable workloads. Keep a bootable fallback. Redact private EFI identifiers and logs before public sharing.
- **Testing cadence:** short guided smoke tests between batches; repeat shutdown, hotplug and sleep/wake, including prolonged sleep and normal daily use, before final release. Record failures, workload duration, repetitions and coverage limits.

## Release acceptance

| Area | Required evidence before stable publication |
| --- | --- |
| Stability | No observed graphics panic, interface freeze or unresolved reproducible release-blocking scheduler defect during the defined qualification matrix. |
| Shutdown | No red-logo corruption in repeat cold/warm cycles; investigate demonstrated root cause. |
| Display | No observed new artifacts or flicker; visual quality at least as good as the accepted E6 comparator. |
| Responsiveness | Matched A/B frame-time distributions and dropped-frame counts; demonstrable improvement in targeted stutter or documented physical limit. |
| HDMI | Actual audio playback, image, reconnect and wake on qualified configuration. |
| Sleep/wake | Repeated short and prolonged sleep with functional recovery; dependency/configuration documented if required. |
| Graphics/media | Real Metal 2 output verification and preservation of supported media/display workloads. |
| Security | Mandatory checks pass; no unresolved critical release-blocking finding; all exceptions justified and reviewed. |
| Integrity | Exact tested executable, SHA-256, dependency inventory, build record and rollback verified. |
| Compatibility | Explicit hardware and macOS qualification scope, not universal claims. |

A 60 Hz display has a nominal 16.67 ms refresh interval; actual presentation timing, not a claimed FPS label, is the optimization metric. Absolute freedom from future failures cannot be guaranteed; stability claims must be tied to measured coverage. If a required item remains unresolved, do not promote the package as stable.

## Planned production package

The proposed release tag is `v1.0.0` of the Enhanced fork. The package contains one production `WhateverXe.kext`, installation instructions, compatibility and known-issues documentation, changelog, validation report, release manifest, SHA-256 checksums, SBOM and license. Matching external dependencies are pinned and documented; no experimental binaries are shipped as production components. Final packaging and publication are conditional on qualification.

## Downloads, installation and compatibility

The latest available binary is [CI739 Community Preview (0.8.7)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview); [E4 experimental 0.8.5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e4) remains a historical fallback. The `main` branch is the homepage, not a stable production binary. Use the chosen release's own installation instructions and compatible [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases), [Lilu](https://github.com/acidanthera/Lilu) and upstream configuration guidance. Back up a bootable EFI before changes; do not combine WhateverGreen and WhateverXe. Do not treat security settings as universally applicable.

The original project's hardware and macOS coverage are inherited references, not proof of Enhanced v1.0.0 support. See [upstream compatibility and known issues](https://github.com/b00t0x/WhateverXe), [device selection](../docs/device-selection.md) and [release history](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases). Contributions with redacted logs, exact binary/OS identity, repeatable steps and workload results are welcome.

## Release-specific setup, compatibility and build

For the public CI739 preview: [installation](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#installation), [configuration](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#configuration), [OS and GPU coverage](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#compatibility), [tested features and known issues](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#tested-features-and-known-issues), [build and test](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#build-and-test), [test contracts](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md). These are pinned to the published source tag and do not certify the next release.

## Build and test (advanced)

For developers, check out the intended [CI739 source tag](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview), not the homepage branch. Requires macOS, Xcode command-line tools, Python 3.13+ for macOS host tests (`tools/test.py`), MacKernelSDK and Lilu 1.7.2 development headers/library.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[Full build instructions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#build-and-test) · [Test contracts](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md)

## License and credits

WhateverXe retains WhateverGreen's copyright notices and BSD-3-Clause license.
See [LICENSE.txt](../LICENSE.txt). Lilu and MacKernelSDK are separate dependencies.

Thanks to [JulioNectar/XPS13Plus](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe) for sharing its Xe graphics work. Its compiler adapter and LLVM bridge informed the OS-native AIR conversion used in WhateverXe Graphics.

Internal-panel work also draws on [WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP), [X1Carbon-G11](https://github.com/dssoftx/Hackintosh-X1Carbon-G11-IrisXe-Tahoe), XPS13Plus and the [Linux i915 display sources](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915/display) for hardware behavior and implementation comparisons.

eDP boot-handoff and startup corrections also reference the reports and patches from [ann0see](https://github.com/ann0see/WhateverXe/tree/522c0a1bd60b9beac66e00dfd7414823680639dd), [belugaa-01](https://github.com/belugaa-01/WhateverXe-Patched), [Thatisjigen](https://github.com/Thatisjigen/WhateverXe), and [zsz-of](https://github.com/zsz-of/WhateverXe).

The optional MiniBook X 60 Hz panel timing also draws on the [minibookx-ctl display guide](https://github.com/ishad0w/minibookx-ctl/blob/main/docs/guide/display.md).

Display wake rearming and GGTT restoration were informed by [jkbuha/WhateverXe](https://github.com/jkbuha/WhateverXe). The AUX brightness investigation also referenced [JulioNectar](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe); the VESA implementation uses protocol facts from Linux DRM, without copying NootedGreen code.

</details>
