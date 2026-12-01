# WhateverXe Enhanced

[日本語](README_ja.md)

[![Published E5](https://img.shields.io/badge/Published-E5%20%7C%200.8.6-blue)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)
[![E6 display quality](https://img.shields.io/badge/E6-Experimental%20hardware%20results-orange)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/32)
[![E7.1 Metal research](https://img.shields.io/badge/E7.1-Metal%203%20research-purple)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/35)
[![Metal baseline](https://img.shields.io/badge/Metal%202-40%2C000%20verified%20operations-brightgreen)](#real-hardware-validation)

**Intel Xe-LP graphics enhancements for macOS.** An independent experimental fork of [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe), derived from WhateverGreen and powered by Lilu. We focus on reliable GPU execution, display quality, defensive driver engineering, hardware diagnostics and genuine graphics capabilities — not cosmetic GPU names or fabricated feature flags.

[Download E5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) · [All releases](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases) · [E6 development](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/32) · [E7.1 development](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/35) · [Report an issue](https://github.com/rodrigosalesf/WhateverXe-Enhanced/issues/new)

> **December 1, 2026:** E5 is the latest public experimental release. E6 has favorable physical display-quality observations, with stability qualification still open. E7.1 is investigating functional Metal 3. Selected upstream 0.8.7 corrections passed isolated and integrated CI; no 0.8.7 Enhanced release has been published. The main branch is the project homepage, not the latest development binary.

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

These are verified small correctness workloads, not gaming FPS or a comparative speed benchmark. The original report did not establish the exact E4 release executable UUID. [Metal probe source](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.5-enhanced-e4/tools/metal_probe.swift).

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

[WhateverXe 0.8.7](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.7) and [Graphics 0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6) were released December 1. Selected heap-depth, texture-copy ordering and scheduler-backpressure corrections have been integrated into the E7.1 development branch. [Integrated CI #364](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46723813926) passed host tests and DEBUG/RELEASE builds; the [isolated candidate](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46720653005) additionally passed three targeted donor replays. Optional donor cases and physical qualification remain incomplete. This is not a full upstream merge or a public 0.8.7 release.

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

## Download

Latest: [E5 experimental 0.8.6](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5). Fallback: [E4 experimental 0.8.5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.5-enhanced-e4). E6/E7 development builds are not qualified public releases. Keep a bootable backup EFI and matching Graphics package.

## Compatibility

The following minimum versions and GPU-family coverage describe the upstream baseline used for E5, not independent Enhanced qualification. See the reference hardware above for Enhanced observations.

| macOS | Required version |
| --- | --- |
| Big Sur | 11.7.11 |
| Monterey | 12.7.6 |
| Ventura | 13.7.8 |
| Sonoma | 14.8.9 |
| Sequoia | 15.8.x |
| Tahoe | 26.7 or newer |

Sequoia and Tahoe accept compatible updates within their OS family. Future Apple changes may require an update to WEX or Graphics.

### Tested on hardware (upstream)

- Tiger Lake-U: 48- and 80-EU configurations.
- Alder Lake-N: 16- and 24-EU configurations.
- Twin Lake: 32-EU configurations.
- Alder Lake-H: 96-EU configurations, including single-channel operation.
- Alder Lake-S: UHD Graphics 770.
- Raptor Lake-U: 48-EU configurations.

See [tested features and known issues](#tested-features-and-known-issues) for OS coverage and display configurations. PCI IDs are listed in [device selection](docs/device-selection.md).

### Expected to work, not yet tested on hardware

- Other supported Tiger Lake-U/H35 configurations, including 96 EU, and Tiger Lake-H45.
- Other supported Alder Lake-N / Twin Lake configurations.
- Other supported Alder Lake-H/P/U and Raptor Lake-H/P/U configurations.
- Other supported Alder Lake-S/HX and Raptor Lake-S/HX configurations.
- Internal eDP on Alder Lake-N / Twin Lake and Alder Lake-H/P/U / Raptor Lake-H/P/U is implemented but has not been tested on hardware. Brightness supports PCH PWM and standard VESA AUX; panel-specific OLED/Intel HDR brightness remains unqualified.

### Further implementation required

- Rocket Lake-S: display control requires additional support.

### No support planned

- Xe-LPG, including Meteor Lake integrated graphics.
- Xe2 and later graphics architectures.

## Installation

1. Add Lilu 1.7.2 or later and `WhateverXe.kext` from the [Enhanced E5 **RELEASE** ZIP](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) to OpenCore, with WEX after Lilu. Install [AMFIAnchor](https://github.com/b00t0x/AMFIAnchor/releases/latest) and [`AMFIAnchorInjector.kext`](https://github.com/b00t0x/AMFIAnchor/tree/main/Injectors) as described in the [OpenCore instructions](https://github.com/b00t0x/AMFIAnchor/blob/main/README.md#install-with-opencore).
2. Set `csr-active-config=03080000` (`0x803`) and apply the [configuration](#configuration).
3. Boot the target macOS, install the version-matched [WhateverXe Graphics 0.4.5 pkg](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.5) (not the newer 0.4.6 package), then restart. [Package installation and removal](https://github.com/b00t0x/WhateverXe-Graphics#install).

If upgrading from AMFIPass 1.4.1 Mod, remove its OpenCore entry. Keep AMFI enabled. WhateverGreen and WhateverXe must not be enabled together. `amfi=0x80` and `ipc_control_port_options=0` are unnecessary.

Graphics installs under `/Library` and rebuilds AuxKC without patching System files or snapshots. Restore an old Xe System patch before installing. If you use [OCLP](https://github.com/dortania/OpenCore-Legacy-Patcher) for other root patches, load OCLP's AMFIPass after AMFIAnchor and its injector.

## Configuration

### Required boot arguments

Add to OpenCore's `boot-args`:

```text
-allow3d -disablegfxfirmware
```

### DVMT

Set **DVMT Pre-Allocated to 96MB** in BIOS/UEFI where possible.
If it is fixed at **60MB**, also add `-igfxdvmt` and set these iGPU properties under `DeviceProperties > Add` (usually `PciRoot(0x0)/Pci(0x2,0x0)`):

| Property | Type | Value (hex) |
| --- | --- | --- |
| `framebuffer-patch-enable` | Data | `01000000` |
| `framebuffer-stolenmem` | Data | `0000C003` |

These settings are unnecessary at 96MB and do not increase firmware-allocated memory.

### Other settings

- Add `SSDT-PNLF` for internal-display brightness control.
- GPU selection is automatic; a `device-id` override is normally unnecessary.
- Alder Lake-N / Twin Lake and Alder Lake-H/P/U / Raptor Lake-H/P/U select tiling automatically. Do not use `-yTileDisable`; `AAPL,GfxYTile` is unnecessary.

## Tested features and known issues

The upstream common regression checks cover Metal, OpenGL, OpenCL, hardware H.264 encode/decode and HEVC decode. The table summarizes OS coverage and configuration-specific display features.

| Configuration | Verified coverage |
| --- | --- |
| Tiger Lake mini PCs | Big Sur–Tahoe: 80 EU, two 1080p60 displays, display off/on, Safari video and Widevine |
| Tiger Lake laptops | Big Sur–Tahoe: 48 EU, internal eDP and brightness, HDMI/USB-C, up to three displays and display off/on |
| Alder Lake-N mini PCs | Big Sur–Tahoe: 16/24 EU, two 1080p60 HDMI displays and display off/on |
| Alder Lake-N / Twin Lake laptops | MicroPC 2 and MiniBook X N100 on Big Sur/Tahoe: MIPI DSI, brightness, rotation, display off/on and HDMI/USB-C coexistence. MicroPC 2: HiDPI and up to three displays; MiniBook X N100: optional 60 Hz |
| Raptor Lake-U laptop | MiniBook X U300 on Big Sur/Tahoe: internal MIPI DSI, brightness, rotation, HiDPI and up to two USB-C displays. Internal panel: 50 Hz; optional 60 Hz also tested on Big Sur |
| Alder Lake-H | Big Sur–Tahoe: 96 EU, three displays using HDMI and a DP-to-HDMI adapter. Single-channel `4626` graphics acceleration checked on Big Sur |
| Alder Lake-S | Big Sur–Tahoe: UHD 770, HDMI/DP/USB-C and up to three displays; Safari video, with Widevine checked on Big Sur/Tahoe |

MIPI DSI support is **experimental**, limited to the tested GPD MicroPC 2 and CHUWI MiniBook X N100/U300 panels. Do not expect it to work on other devices.

System sleep/wake support is **experimental**. Tested configurations are MiniBook X N100/U300 (MIPI DSI) on Big Sur and Tahoe with model-specific ACPI settings, using the internal display alone or up to two external displays. Other models, OS versions and prolonged DarkWake cycles remain unverified.

### Known issues and limits

- DisplayPort reconnection can cause black screens or freezes. Tiger Lake USB-C reconnection is also unreliable; Alder Lake-S DP output/reconnection can be slow.
- Some image-conversion operations can crash applications.
- Safari video may occasionally drop frames. FairPlay-protected playback is unsupported.
- Up to three displays are supported. Resolutions beyond the tested configurations remain unverified.
- Some connector layouts and backlight methods, MST and Thunderbolt-managed outputs are unsupported.


## Build and test

To build the published baseline, use macOS, Xcode command-line tools, Python 3.9+, MacKernelSDK and Lilu 1.7.2 development files. Place `MacKernelSDK/` and `Lilu.kext/` in the repository root, or use `--sdk` and `--lilu` to specify alternative paths:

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
