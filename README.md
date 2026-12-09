# WhateverXe-Enhanced

[Português (Brasil)](README.pt-BR.md) · [日本語](README_ja.md)

**A smoother, more reliable graphics experience for Intel Xe-LP Hackintosh systems.**

An independent, open-source fork of [WhateverXe](https://github.com/b00t0x/WhateverXe), built for people who want to enjoy macOS on compatible Intel integrated graphics.

[![Download CI739 Community Preview](https://img.shields.io/badge/Download-CI739%20Preview-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview) [![Stable release in development](https://img.shields.io/badge/v1.0.0-In%20development-orange?style=for-the-badge)](docs/TECHNICAL-GUIDE.md#roadmap-to-v100)

[Download & installation](#download--installation) · [Compatibility](#compatibility) · [Developer guide](docs/TECHNICAL-GUIDE.md)

![WhateverXe-Enhanced — project concept](docs/images/WhateverXe-pagina-inicial.png)

*Project vision — conceptual artwork in Portuguese, not a screenshot of the live website. CI739 is the public preview; CI741 remains a separate development candidate.*

## What's new — CI739 Community Preview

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

## Visual quality: gradients, colors and transparency

![Illustrative comparison of gradients, colors and transparency](docs/images/WhateverXe-degrades-cores.png)

*Generated illustration of the visual improvements we are investigating, not measured before/after screenshots. Actual results vary by hardware and configuration.*

## Compatibility

Enhanced targets selected Intel Xe-LP integrated GPUs. The following **upstream E5 reference coverage** is not independent Enhanced v1.0.0 certification.

| GPU families | Upstream status |
| --- | --- |
| Tiger Lake-U (48/80 EU), Alder Lake-N (16/24 EU), Twin Lake (32 EU), Alder Lake-H (96 EU), Alder Lake-S (UHD 770), Raptor Lake-U (48 EU) | Hardware-tested configurations |
| Other supported Tiger Lake-U/H35/H45, Alder Lake-N/Twin Lake, Alder Lake-H/P/U/S/HX and Raptor Lake-H/P/U/S/HX configurations | Expected, not yet hardware-tested |
| Rocket Lake-S | Further display implementation required |
| Xe-LPG (including Meteor Lake), Xe2 and later | No support planned |

[Supported macOS versions and GPU details](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#compatibility) · [Tested features and known issues](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#tested-features-and-known-issues) · [Device selection](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/device-selection.md)

**MIPI DSI (experimental):** upstream support is limited to the tested internal panels of the GPD MicroPC 2 and CHUWI MiniBook X N100/U300. Do not expect it to work on other devices. See the [preview compatibility reference](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#tested-features-and-known-issues).

HDMI audio, prolonged sleep/wake and desktop stability remain qualification targets. Check your exact GPU and OS before installing.

## Download & installation

**[Download CI739 — experimental preview](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview)** · [All releases](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

Requirements: OpenCore, Lilu 1.7.2 or later, [WhateverXe Graphics 0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6), AMFIAnchor and its injector. Follow the CI739 [installation guide](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#installation) and [configuration guide](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#configuration). Keep AMFI enabled. Keep a bootable EFI backup, and never enable WhateverGreen and WhateverXe together. The main branch is documentation, not a stable binary.

## For enthusiasts

- Check your GPU PCI ID and OS against the [device list](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/device-selection.md).
- Use RELEASE for normal preview testing and DEBUG for troubleshooting; verify SHA256SUMS. Use a separate bootable test EFI and keep a working recovery EFI.
- Test everyday graphics, gradients, animations, Safari and video with unchanged settings. Stop and revert if hangs or artifacts appear.
- Share reproducible reports in [Issues](https://github.com/rodrigosalesf/WhateverXe-Enhanced/issues) with exact build, hardware, OS, dependencies, steps and redacted logs, not private EFI identifiers.

<details>
<summary>Development artwork — CI741</summary>

![CI741 development candidate artwork](docs/images/WhateverXe-banner-release.png)

*This artwork describes the experimental CI741 candidate, not the downloadable CI739 release. ForceWake CCS0 and its physical validation remain under review.*

</details>

## For developers

Want to know how it works, what we tested, or how the next release is being built?

**[Explore the technical guide →](docs/TECHNICAL-GUIDE.md)**

It includes the E1–E6 history, complete v1.0.0 roadmap, validation criteria, development batches, GitHub/GitLab validation, security and release-integrity requirements.

<details>
<summary>Build and test (advanced)</summary>

For developers, check out the intended [CI739 source tag](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview), not the homepage branch. Requires macOS, Xcode command-line tools, Python 3.9+, MacKernelSDK and Lilu 1.7.2 development headers/library.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[Full build instructions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#build-and-test) · [Test contracts](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

## Open source & credits

Enhanced builds on the work of the original WhateverXe, WhateverGreen and Lilu communities. We welcome reproducible reports and contributions.

[Upstream project](https://github.com/b00t0x/WhateverXe) · [BSD-3-Clause license](LICENSE.txt) · [Full credits](docs/TECHNICAL-GUIDE.md#license-and-credits)
