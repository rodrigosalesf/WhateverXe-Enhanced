# WhateverXe

[Acer 1 preview](docs/ACER1.md) · HDMI sound, VP9 prerequisites and recovery for the Acer A515-57 on Tahoe 26.7.3.

[日本語](README_ja.md)

**Enhanced integration candidate: 0.9.0-RC1.** This branch starts at CI829
(`964ef8aa7017d3be99557d0f02ef5356c80413d6`) and semantically integrates upstream
0.9.0 (`6a928354b034fa6f43eafba795d0293a6d8ea37c`). The CI829 E6 color pipeline,
exact CMN15F5/N156HGA-EA3 panel qualification and Enhanced media/power safeguards
remain part of the candidate. See the Acer 1 notes for the tested subset.
The upstream [hardware coverage](#tested-features-and-known-issues) is not independent qualification of this fork.

See the [candidate qualification and rollback procedure](docs/integration-0.9.0/INSTALL-ROLLBACK.md).
Metal 3/4, MPS, Vulkan, MoltenVK and advanced media research remain available
for separate development; this candidate does not claim experimental support.
Historical evidence is retained in [STATUS](STATUS.md),
[E6 development](docs/E6-DEVELOPMENT.md) and the existing research directories.

WhateverXe is a Lilu plugin, derived from WhateverGreen, that adapts Apple graphics drivers for selected Intel Xe-LP integrated GPUs.
Use the latest releases of [WhateverXe](https://github.com/b00t0x/WhateverXe/releases) and [WhateverXe Graphics](https://github.com/b00t0x/WhateverXe-Graphics/releases) together. See [CHANGELOG](CHANGELOG.md) for release notes.

## Compatibility

| macOS | Required version |
| --- | --- |
| Big Sur | 11.7.11 |
| Monterey | 12.7.6 |
| Ventura | 13.7.8 |
| Sonoma | 14.8.9 |
| Sequoia | 15.8.x |
| Tahoe | 26.7 or newer |

Sequoia and Tahoe accept compatible updates within their OS family. Future Apple changes may require an update to WEX or Graphics.

### Tested on hardware

- Tiger Lake-U: 48- and 80-EU configurations.
- Alder Lake-N: 16- and 24-EU configurations.
- Twin Lake: 32-EU configurations.
- Alder Lake-H: 96-EU configurations, including single-channel operation.
- Alder Lake-P: 96-EU configurations.
- Alder Lake-S: UHD Graphics 770.
- Raptor Lake-U: 48-EU configurations.

See [tested features and known issues](#tested-features-and-known-issues) for OS coverage and display configurations. PCI IDs are listed in [device selection](docs/device-selection.md).

### Expected to work, not yet tested on hardware

- Other supported Tiger Lake-U/H35 configurations, including 96 EU, and Tiger Lake-H45.
- Other supported Alder Lake-N / Twin Lake configurations.
- Other supported Alder Lake-H/P/U and Raptor Lake-H/P/U configurations.
- Other supported Alder Lake-S/HX and Raptor Lake-S/HX configurations.
- Internal eDP on Alder Lake-N / Twin Lake and Alder Lake-H/P/U / Raptor Lake-H/P/U outside the tested ThinkPad X13 Gen 3 configuration. Brightness control supports PCH PWM and standard VESA AUX. Panel-specific OLED and Intel HDR brightness controls remain unverified.

### Further implementation required

- Rocket Lake-S: display control requires additional support.

### No support planned

- Xe-LPG, including Meteor Lake integrated graphics.
- Xe2 and later graphics architectures.

## Installation

1. Add Lilu 1.7.2 or later and `WhateverXe.kext` from the **RELEASE** ZIP to OpenCore, with WEX after Lilu. Install [AMFIAnchor](https://github.com/b00t0x/AMFIAnchor/releases/latest) and [`AMFIAnchorInjector.kext`](https://github.com/b00t0x/AMFIAnchor/tree/main/Injectors) as described in the [OpenCore instructions](https://github.com/b00t0x/AMFIAnchor/blob/main/README.md#install-with-opencore).
2. Set `csr-active-config=03080000` (`0x803`) and apply the [configuration](#configuration).
3. Boot the target macOS, install the latest [WhateverXe Graphics pkg](https://github.com/b00t0x/WhateverXe-Graphics/releases), then restart. [Package installation and removal](https://github.com/b00t0x/WhateverXe-Graphics#install).

If upgrading from AMFIPass 1.4.1 Mod, remove its OpenCore entry. Keep AMFI enabled. WhateverGreen and WhateverXe must not be enabled together. `amfi=0x80` and `ipc_control_port_options=0` are unnecessary.

Graphics installs under `/Library` and rebuilds AuxKC without patching System files or snapshots. Restore an old Xe System patch before installing. If you use [OCLP](https://github.com/dortania/OpenCore-Legacy-Patcher) for other root patches, load OCLP's AMFIPass after AMFIAnchor and its injector.

See [H.264 hardware encoding on Tahoe](docs/H264-SURFACE-PITCH.md) for the experimental SurfacePitch correction and its scope.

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

- On a Tiger Lake machine with no internal eDP panel connected, add `-wex-no-edp` to skip polling the absent panel during startup. Use this only when the internal panel is physically absent or disconnected. External DP/HDMI outputs remain available.
- On a Tiger Lake laptop whose internal eDP panel goes dark as macOS takes over from the boot screen, try `-wex-tgl-edp-keep`. It can keep the working firmware display mode at startup, including its lower color depth. Remove the argument to let macOS select the depth normally.
- Add `SSDT-PNLF` for internal-display brightness control.
- GPU selection is automatic; a `device-id` override is normally unnecessary.
- Alder Lake-N / Twin Lake and Alder Lake-H/P/U / Raptor Lake-H/P/U select tiling automatically. Do not use `-yTileDisable`; `AAPL,GfxYTile` is unnecessary.

## Tested features and known issues

The common regression checks cover Metal, OpenGL, OpenCL, hardware H.264 encode/decode and HEVC decode. The table summarizes OS coverage and configuration-specific display features.

| Configuration | Verified coverage |
| --- | --- |
| Tiger Lake mini PCs | Big Sur–Tahoe: 80 EU, two 1080p60 displays, display off/on, Safari video and Widevine |
| Tiger Lake laptops | Big Sur–Tahoe: 48 EU, internal eDP and brightness, HDMI/USB-C, up to three displays and display off/on |
| Alder Lake-N mini PCs | Big Sur–Tahoe: 16/24 EU, two 1080p60 HDMI displays and display off/on |
| Alder Lake-N / Twin Lake laptops | MicroPC 2 and MiniBook X N100 on Big Sur/Tahoe: MIPI DSI, brightness, rotation, display off/on and HDMI/USB-C coexistence. MicroPC 2: HiDPI and up to three displays; MiniBook X N100: optional 60 Hz |
| Raptor Lake-U laptop | MiniBook X U300 on Big Sur/Tahoe: internal MIPI DSI, brightness, rotation, HiDPI and up to two USB-C displays. Internal panel: 50 Hz; optional 60 Hz also tested on Big Sur |
| Alder Lake-H | Big Sur–Tahoe: 96 EU, three displays using HDMI and a DP-to-HDMI adapter. Single-channel `4626` graphics acceleration checked on Big Sur |
| Alder Lake-P laptop | ThinkPad X13 Gen 3 on Sequoia/Tahoe: internal eDP (1920×1200), brightness, display off/on and up to three displays using HDMI and USB-C. On Tahoe, we also tested starting up with the lid closed on HDMI or USB-C and opening the lid to use the internal display |
| Alder Lake-S | Big Sur–Tahoe: UHD 770, HDMI/DP/USB-C and up to three displays; Safari video, with Widevine checked on Big Sur/Tahoe |

MIPI DSI support is **experimental**, limited to the tested GPD MicroPC 2 and CHUWI MiniBook X N100/U300 panels. Do not expect it to work on other devices.

System sleep/wake support is **experimental**. Tested configurations are MiniBook X N100/U300 (MIPI DSI) on Big Sur and Tahoe with model-specific ACPI settings, using the internal display alone or up to two external displays. Other models, OS versions and prolonged DarkWake cycles remain unverified.

### Known issues and limits

- A USB-C display may stay black after reconnection.
- DisplayPort reconnection can cause black screens or freezes. On Alder Lake-S, DisplayPort output can be slow to start or resume.
- Some image-conversion operations can crash applications.
- Some compute and simultaneous video workloads can still hang the GPU.
- Low-latency hardware H.264 encoding can drop frames on Big Sur.
- On the tested Alder Lake-H system, low-latency hardware H.264 session creation fails on Big Sur through Tahoe.
- Safari video may occasionally drop frames. FairPlay-protected playback is unsupported.
- Up to three displays are supported. Resolutions beyond the tested configurations remain unverified.
- Some connector layouts and backlight methods, MST and Thunderbolt-managed outputs are unsupported.

### Roadmap

- Complete DisplayPort, USB-C and internal-display support on Alder Lake-N / Twin Lake and Alder Lake-H/P/U / Raptor Lake-H/P/U.
- Improve display reconnection reliability and extend system sleep/wake coverage.

## Build and test

Requires macOS, Xcode command-line tools, Python 3.9+ (Python 3.13+ for qualified diagnostic launches and host tests on macOS), MacKernelSDK and Lilu 1.7.2 development headers/library. Place `MacKernelSDK/` and `Lilu.kext/` in the repository root, or pass `--sdk` and `--lilu`.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

Output is under `build/`. AppleIntelTGLCompat is built here and distributed through Graphics. Optional exact-donor tests accept `--donor` and `--accelerator` paths.

### XePlayer (experimental)

On Intel macOS 13+ with a recent Xcode SDK, build the optional SDR player separately. AVPlayer selects the decoder and runs the audio clock. Metal presents only this app's output. No kext installation is required. Use local, unprotected video. For multiple GPUs, pass `--gpu 0xID` with the current Metal registry ID. Use `--ten` to request P010. Space pauses or resumes, arrows seek five seconds, F toggles full screen, L toggles looping and Q exits.

```sh
xcrun swiftc -O -swift-version 5 -target x86_64-apple-macos13.0 tools/player/main.swift -o XePlayer
./XePlayer
```

For offline, lossy VP9/AV1 SDR 4:2:0 conversion on CPU, use `python3 tools/codecs/prepare.py input.webm new.mp4`. Requires FFmpeg 6+, ffprobe, libx264 or libx265 and a filesystem supporting hard links. Only the first video and first optional audio track are retained.

### Original AV1 / VP8 / VP9 (experimental, Intel)

Local MP4/WebM with limited-range SDR 4:2:0 up to 3840×2160. AV1 and VP9 support 8 or 10 bits. VP8 supports 8-bit WebM. PyAV decodes and repacks on CPU. XePlayer copies into pooled IOSurfaces and renders with Metal. Video only. Space pauses, F toggles fullscreen and Q exits. No seek or loop in this mode. No kext installation required.

```sh
python3.12 -m venv .venv
.venv/bin/python -m pip install --require-hashes -r tools/codecs/requirements-stream.txt
mkdir -p build
xcrun swiftc -O -swift-version 5 -target x86_64-apple-macos13.0 tools/player/main.swift -o build/XePlayer
PYTHON=.venv/bin/python bash tools/player/direct.sh original.webm --trace
```

### Enhanced v1.0.11: repeated presentation analysis (unreleased)

Analyze 3–10 previously collected, matched windowed presentation JSON captures (one positional path and 2–9 `--repeat` paths):

```sh
python3 tools/e6_ui_probe.py capture1.json --repeat capture2.json --repeat capture3.json
```

This offline command does not submit GPU work. Match hardware, OS, kext UUID, display mode, ICC, power, thermal and workload conditions externally. The summary reports per-run distributions, not pooled percentiles, desktop FPS or a certified performance gain. `--repeat` and `--reference` are mutually exclusive.

For matched A/B runs, supply 3–10 candidate captures and the same number of ordered reference captures:

```sh
python3 tools/e6_ui_probe.py candidate1.json --repeat candidate2.json --repeat candidate3.json --reference-repeat baseline1.json --reference-repeat baseline2.json --reference-repeat baseline3.json
```

Pairing follows argument order; keep queue cap, GPU/display identity and refresh identical. The tool reports ranges of candidate-minus-reference differences, retains unknown timing as unknown, and rejects reused capture starts or incomplete evidence. Use matched external conditions and check submission/admission tradeoffs; this does not certify performance or execute GPU work.

Newly collected receipts additionally separate drawable acquisition (including clear setup), command-buffer/encoder creation, remaining host setup before commit, Metal-reported CPU driver scheduling, and completion receipt-lock wait. These are optional observations; old or partial receipts remain unknown for missing metrics. The Metal scheduling interval is not GPU queue residence, and stages can overlap. Keep the same probe build across arms; instrumentation has overhead. No new scheduler policy or driver optimization is inferred.

### Enhanced E3: Metal diagnostics

The optional user-space probe distinguishes Metal device enumeration from a completed GPU compute workload with verified output. It does not change the kernel, OpenCore configuration or system files.

On the target Mac or Hackintosh, with Xcode command-line tools installed:

```sh
xcrun swiftc -swift-version 5 tools/metal_probe.swift -o metal_probe
./metal_probe
```

Each device is identified by its Metal registry ID. On a multi-GPU system, identify the target Intel iGPU in IORegistry before attributing a PASS to it. To test only that device, run `./metal_probe --registry-id 0xYOUR_ID` (replace the placeholder with the actual hexadecimal ID). The probe reports command queue, shader compilation, pipeline, completion and output failures, and exits nonzero if a selected device fails. Command-buffer completion is bounded to 15 seconds; driver compilation calls themselves are not time-limited.

E4 extends the probe with separate vertex/fragment shader compilation, render-pipeline creation, an offscreen triangle and a GPU-to-CPU blit. The readback verifies every pixel of a 16×16 RGBA8 texture against an exact two-channel checker pattern. Render is skipped after a compute failure. A complete pass requires both `compute-output-verified` and `render-pixels-verified` for the intended registry ID. Each submitted workload has a 15-second completion timeout; compilation itself is not time-limited. E4.6 adds repeatable micro-workloads and timing statistics. Run `./metal_probe --iterations 100` (optionally combined with `--registry-id`) to reuse each pipeline and validate the results of every submission with changing inputs. The default is one iteration; the allowed range is 1–1000. The report includes min, median, nearest-rank p95 and max host submit-to-completion latency, plus GPU command-buffer time when valid timestamps are exposed. Samples include the first submission; shader compilation, CPU encoding and output validation are outside the measured interval. Render time includes the readback blit. Compare only identical workloads, hardware, macOS and Graphics package versions. These small workloads measure latency and correctness, not application FPS, peak throughput, complete Metal support, hardware media codecs, display stability or sleep/wake. The CI compiles the utility and runs host-only timing/argument checks but does not execute GPU workloads. The Enhanced E3/E4 changes and this utility require target hardware validation; the upstream compatibility table is not a new Enhanced hardware qualification.

## License and credits

WhateverXe retains WhateverGreen's copyright notices and BSD-3-Clause license.
See [LICENSE.txt](LICENSE.txt). Lilu and MacKernelSDK are separate dependencies.

Thanks to [JulioNectar/XPS13Plus](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe) for sharing its Xe graphics work. Its compiler adapter and LLVM bridge informed the OS-native AIR conversion used in WhateverXe Graphics.

Internal-panel work also draws on [WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP), [X1Carbon-G11](https://github.com/dssoftx/Hackintosh-X1Carbon-G11-IrisXe-Tahoe), XPS13Plus and the [Linux i915 display sources](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915/display) for hardware behavior and implementation comparisons.

eDP boot-handoff and startup corrections also reference the reports and patches from [ann0see](https://github.com/ann0see/WhateverXe/tree/522c0a1bd60b9beac66e00dfd7414823680639dd), [belugaa-01](https://github.com/belugaa-01/WhateverXe-Patched), [Thatisjigen](https://github.com/Thatisjigen/WhateverXe), and [zsz-of](https://github.com/zsz-of/WhateverXe).

The optional MiniBook X 60 Hz panel timing also draws on the [minibookx-ctl display guide](https://github.com/ishad0w/minibookx-ctl/blob/main/docs/guide/display.md).

Display wake rearming and GGTT restoration were informed by [jkbuha/WhateverXe](https://github.com/jkbuha/WhateverXe). The AUX brightness investigation also referenced [JulioNectar](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe); the VESA implementation uses protocol facts from Linux DRM, without copying NootedGreen code.
