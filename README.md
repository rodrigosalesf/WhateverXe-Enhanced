# WhateverXe Enhanced

[![Published E5](https://img.shields.io/badge/Published-E5%20%7C%200.8.6-blue)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)
[![E6 display quality](https://img.shields.io/badge/E6-Experimental%20hardware%20results-orange)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/32)
[![E7.1 Metal research](https://img.shields.io/badge/E7.1-Metal%203%20research-purple)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/35)
[![Metal baseline](https://img.shields.io/badge/Metal%202-40%2C000%20verified%20operations-brightgreen)](#real-hardware-validation)

**Intel Xe-LP graphics enhancements for macOS.** An independent experimental fork of [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe), derived from WhateverGreen and powered by Lilu. We focus on reliable GPU execution, display quality, defensive driver engineering, hardware diagnostics and genuine graphics capabilities — not cosmetic GPU names or fabricated feature flags.

[Download E5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) · [All releases](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases) · [E6 development](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/32) · [E7.1 development](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/35) · [Report an issue](https://github.com/rodrigosalesf/WhateverXe-Enhanced/issues/new)

> **December 1, 2026:** E5 is the latest public experimental release. E6 has favorable physical display-quality observations, with stability qualification still open. E7.1 is investigating functional Metal 3. Selected upstream 0.8.7 corrections passed isolated CI; no 0.8.7 Enhanced release has been published. The main branch is the project homepage, not the latest development binary.

## Where we started — where we are now

| Generation | What we added | Evidence / status |
|---|---|---|
| E1 — Core stability | Bounded clock/PCODE waits, safer eDP power checks, sleepable delays | [Published Nov 25](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e1) |
| E2 — Hardware intelligence | MMIO bounds, reservation and fuse checks, physical GPU identity and topology | [Published Nov 25](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e2) |
| E3 — Display intelligence | Defensive DVMT/DDI/AUX handling, brightness capability checks, Metal compute probe | [Published Nov 25](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e3) |
| E4 — Graphics and rendering | GGTT ownership checks, bounded recovery, compute/render output and pixel verification | [Published Nov 25](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e4); 40,000 verified operations |
| E5 — Stability and diagnostics | Telemetry, frequency/RC6, frame pacing, memory observations, flight recorder, install preflight | [Published Nov 29](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5); experimental |
| E5.1 — Scheduler engineering | CSB safety, rejection replay, experimental NoCCS and qualification checkpoints | [PR #31](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/31); development evidence, no separate public tag |
| E6 — Advanced display quality | Panel-aware color depth, spatial dithering/rounding, RPS response and scheduler safeguards | [PR #32](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/32); favorable visual observations, stability gate open |
| E7.1 — Advanced Metal support | MSL 3 pipeline probes, resource/ABI audits, isolated AIR-to-SPIR-V experiments, selected 0.8.7 backport | [PR #35](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/35); in development |

E4 was 35 commits ahead of its upstream reference, with 40 changed files, 1,052 inserted lines and 60 removed lines. [Historical source comparison](https://github.com/rodrigosalesf/WhateverXe-Enhanced/compare/d965747f8814cd1eed381e1b50b96a6a0e2d074a...v0.8.5-enhanced-e4). These are engineering statistics, not speed measurements.

## Real hardware validation

| Reference platform | Configuration |
|---|---|
| Laptop | Acer Aspire A515-57 |
| CPU / GPU | Intel Core i5-12450H / Intel UHD Xe-LP, PCI 8086:46A3 |
| macOS | Sequoia 15.8.3 and Tahoe 26.7.3 (25G342), separate observations |
| Display | 1920 × 1080 internal, 6-bit panel detected; HDMI 1080p picture observed |
| Memory | 20 GB system RAM; 1536 MB reported graphics memory (shared, not dedicated VRAM) |

### E4: verified Metal 2 baseline

Maintainer report, November 25, 2026, Sequoia 15.8.3:

| Workload | Successful submissions | Failures |
|---|---:|---:|
| Compute with output verification | 20,000 | 0 |
| Offscreen render with pixel verification | 20,000 | 0 |
| **Total** | **40,000** | **0** |

Twenty runs of 1,000 iterations per workload verified changing outputs and each pixel of a 16 × 16 render. No timeout was reported. Median command-buffer times were approximately 0.004 ms compute and 0.034–0.039 ms render including blit. These are small correctness workloads, not gaming FPS or a comparative speed benchmark. The original report did not establish the exact E4 release executable UUID. [Metal probe source](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.5-enhanced-e4/tools/metal_probe.swift).

### E6: display quality on a 6-bit panel

The maintainer reported better gradients, reduced banding, transparency and interface appearance with the selected experimental configuration. [Frozen visual reference](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/e6/visual-reference-20261129) · [E6 technical evidence](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/9a798f13fc37539ef9a520a4b6a85ec556f8783c/docs/E6-DEVELOPMENT.md). These are perceptual observations, not optical measurements or universal improvements.

A subsequent sustained qualification reproduced a CSB12 rejection and freeze. Defensive changes fix a separate late-DMA intake race, not the actual same-submission rejection. The visual baseline remains preserved; E6 is not fully qualified.

### E7.1: progress toward functional Metal 3

| Capability | Evidence |
|---|---|
| Metal 2 | Working on reference baseline |
| MSL 3 compute and render | Pipeline creation on target, no new execution qualification |
| Matrix, SIMD, atomic, threadgroup | Control pipelines compiled; no claim of specialized matrix hardware |
| Argument buffers | Tier 2 reported; initial CPU encoding |
| Direct binding / heaps | Address query and heap allocation; residency/execution unqualified |
| Dynamic libraries | Native serialized request rejected |
| Compute ICB | Native compute state rejected |
| Render ICB | Matched pipeline probe prepared; physical result pending |
| Binary archives | Native archive architecture unavailable |
| Metal 3 | Not qualified or advertised by tested device |

[Offline AIR Lab #1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46713947553): four MSL 2/3 control translations passed SPIR-V validation for two Intel reference profiles (Vulkan 1.2). [Lab #2](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46717349816): repeated control success using the recorded dependency lock; linked-library inputs refused for both profiles. No physical GPU execution or new macOS backend is demonstrated.

VideoToolbox reports H.264 and HEVC hardware decoding support on Tahoe; VP9/AV1 unavailable. Actual decoding/encoding correctness and 4K60 playback remain separate qualification targets.

## Engineering progress

| Validation | Result |
|---|---|
| [GitHub CI #362](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46717349815) | Passed; host checks, DEBUG and RELEASE |
| [Engineering Quality #96](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46717349950) | Passed |
| [GitLab #51](https://gitlab.com/rodrigosalesf/whateverxe-enhanced/-/pipelines/3139419214) | Passed |
| [0.8.7 backport candidate #2](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46720653005) | 261 host regressions + 3 targeted donor replays, zero failures; DEBUG/RELEASE compiled; 81 optional cases skipped in host regression |
| [Graphics 0.4.6 static comparison](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46720653005) | New compiler adapter and Metal binaries audited; runtime unqualified |

[WhateverXe 0.8.7](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.7) and [Graphics 0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6) were released December 1. Selected heap-depth, texture-copy ordering and scheduler-backpressure corrections passed isolated validation. The full upstream release is not automatically adopted. Keep the E6 reference and matching older payloads for comparison and rollback. CI does not prove hardware correctness.

## Enhanced roadmap

| Milestone | Focus | Status |
|---|---|---|
| E1–E4 | Core, hardware, display, Metal baseline | Published |
| E5 | Graphics stability and diagnostics | Published experimental |
| E5.1 | Scheduler and CSB engineering | Experimental |
| E6 | Advanced display quality | Visual results; stability gate open |
| E7.1 | **Functional Metal 3 / advanced graphics** | Active — existing batch 10 |
| E7.2–E7.9 | Advanced graphics and media acceleration | Planned |

[Current E7 roadmap](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/e7/metal3-initial/docs/E7-ROADMAP.md): VP9, AV1, H.264/HEVC encode, VideoToolbox, WebGPU, 4K60 playback, media energy and consolidated benchmarks. The previous HDMI audio/recovery/suspend roadmap was removed from active scope; unresolved reports remain documented and working HDMI picture is a regression target.

Preserve genuine Metal 2. Require exact hardware/OS/payload identity, reproducible host checks, actual GPU results, stability and rollback before claiming new capabilities. No feature spoofing or arbitrary driver replacement.

## Download and installation

- Latest public release: [E5 experimental 0.8.6](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5), with matching [Graphics 0.4.5](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.5).
- Previous fallback: [E4 experimental 0.8.5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e4).
- E6/E7/0.8.7 development sources are not qualified public releases. Do not mix unmatched Graphics and kext versions.
- See [upstream compatibility and installation](https://github.com/b00t0x/WhateverXe#installation) and [device selection](docs/device-selection.md). Upstream supports selected Xe-LP systems on Big Sur through Tahoe; Enhanced has not validated every configuration.
- Follow the exact release instructions, Lilu and AMFIAnchor requirements. Never load WhateverGreen together with WhateverXe. Keep a bootable backup EFI and matching Graphics package.

To build the published baseline with macOS, Xcode tools, Python, MacKernelSDK and Lilu development files:

```sh
git checkout v0.8.6-enhanced-e5
python3 tools/build.py --release
python3 tools/test.py
```

## Known limitations and community testing

HDMI audio, sleep/wake and external display recovery are unresolved/outside active scope. Some mixed workloads may freeze. Shutdown discoloration remains unqualified. No universal FPS, battery, optical quality or Metal 3 conformance claim is made. Share reproducible results in [Issues](https://github.com/rodrigosalesf/WhateverXe-Enhanced/issues/new), including tag, CPU/GPU PCI ID, macOS build, Graphics version and sanitized logs. Remove private identifiers.

## Research references

[Linux i915](https://github.com/torvalds/linux/tree/master/drivers/gpu/drm/i915), [Intel IGC](https://github.com/intel/intel-graphics-compiler), [metal2vulkan](https://github.com/steelbrain/metal2vulkan), [NullMoth](https://github.com/nullmoth/nvidia-macos-driver), [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx), [DXMT](https://github.com/3Shain/dxmt), [MetalCyan](https://github.com/amethyst8118/MetalCyan), [i915-sriov-dkms](https://github.com/strongtz/i915-sriov-dkms). These are research references, not proof of equivalent support or automatic code reuse. Preserve license terms and attribution.

[Historical homepage and full earlier documentation](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/8bca01c111bae3dd52efba417486976ab2fbc9a4/README.md).

## License and credits

WhateverXe retains WhateverGreen's copyright notices and BSD-3-Clause license.
See [LICENSE.txt](LICENSE.txt). Lilu and MacKernelSDK are separate dependencies.

Thanks to [JulioNectar/XPS13Plus](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe) for sharing its Xe graphics work. Its compiler adapter and LLVM bridge informed the OS-native AIR conversion used in WhateverXe Graphics.

Internal-panel work also draws on [WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP), [X1Carbon-G11](https://github.com/dssoftx/Hackintosh-X1Carbon-G11-IrisXe-Tahoe), XPS13Plus and the [Linux i915 display sources](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915/display) for hardware behavior and implementation comparisons.

eDP boot-handoff and startup corrections also reference the reports and patches from [ann0see](https://github.com/ann0see/WhateverXe/tree/522c0a1bd60b9beac66e00dfd7414823680639dd), [belugaa-01](https://github.com/belugaa-01/WhateverXe-Patched), [Thatisjigen](https://github.com/Thatisjigen/WhateverXe), and [zsz-of](https://github.com/zsz-of/WhateverXe).

The optional MiniBook X 60 Hz panel timing also draws on the [minibookx-ctl display guide](https://github.com/ishad0w/minibookx-ctl/blob/main/docs/guide/display.md).

Display wake rearming and GGTT restoration were informed by [jkbuha/WhateverXe](https://github.com/jkbuha/WhateverXe). The AUX brightness investigation also referenced [JulioNectar](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe); the VESA implementation uses protocol facts from Linux DRM, without copying NootedGreen code.
