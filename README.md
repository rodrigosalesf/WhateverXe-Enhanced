# WhateverXe-Enhanced

> **E6 integration status (4 Dec 2026):** CI #591 passed initial physical qualification on the reference Acer Aspire A515-57 with ST1; ordinary usability was reported normal. Prolonged stability remains under observation. E5 remains the public experimental download; this is not a stable release. [Current qualification and limitations](docs/E6-CI591-QUALIFICATION.md).

[Português (Brasil)](README.pt-BR.md) · [日本語](README_ja.md)

**A smoother, more reliable graphics experience for Intel Xe-LP Hackintosh systems.**

An independent, open-source fork of [WhateverXe](https://github.com/b00t0x/WhateverXe), built for people who want to enjoy macOS on compatible Intel integrated graphics.

[![Download experimental E5](https://img.shields.io/badge/Download-E5%20experimental-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) [![Stable release in development](https://img.shields.io/badge/v1.0.0-In%20development-orange?style=for-the-badge)](docs/TECHNICAL-GUIDE.md#roadmap-to-v100)

[Download & installation](#download--installation) · [Compatibility](#compatibility) · [Technical details for enthusiasts](docs/TECHNICAL-GUIDE.md)

## What makes Enhanced different?

| | Our focus |
| --- | --- |
| **Beautiful visuals** | Development focuses on smoother gradients and reduced visible color banding. |
| **A responsive desktop** | We are working to reduce stutter when moving windows, switching apps and using macOS animations. |
| **Reliable graphics** | Defensive driver improvements and verified graphics workloads help establish a more dependable foundation. |
| **Everyday compatibility** | Targets Metal 2 acceleration and HDMI picture on compatible configurations. |
| **Careful releases** | Each production candidate must pass code review, security checks, real hardware tests and a verified rollback procedure. |

E6 display-quality work is not all included in the current public E5 download. Performance and reliability gains vary by system and configuration.

## Where we are today

- **Available now:** E5 (0.8.6), an experimental release, with graphics reliability and diagnostic improvements.
- **In development:** v1.0.0, our first official stable Enhanced release, bringing together the work from E1 through E6 in one package.
- **Still being improved:** unexpected freezes, shutdown-logo discoloration, HDMI audio, long sleep/wake reliability, display artifacts and desktop smoothness.

We will only label v1.0.0 stable after it meets our documented acceptance criteria. There is no claim of universal compatibility or guaranteed freedom from bugs.

## Compatibility

Enhanced targets selected Intel Xe-LP integrated GPUs. The following **upstream E5 reference coverage** is not independent Enhanced v1.0.0 certification.

| GPU families | Upstream status |
| --- | --- |
| Tiger Lake-U (48/80 EU), Alder Lake-N (16/24 EU), Twin Lake (32 EU), Alder Lake-H (96 EU), Alder Lake-S (UHD 770), Raptor Lake-U (48 EU) | Hardware-tested configurations |
| Other supported Tiger Lake-U/H35/H45, Alder Lake-N/Twin Lake, Alder Lake-H/P/U/S/HX and Raptor Lake-H/P/U/S/HX configurations | Expected, not yet hardware-tested |
| Rocket Lake-S | Further display implementation required |
| Xe-LPG (including Meteor Lake), Xe2 and later | No support planned |

[Supported macOS versions and GPU details](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#compatibility) · [Tested features and known issues](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#tested-features-and-known-issues) · [Device selection](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/docs/device-selection.md)

**MIPI DSI (experimental):** upstream support is limited to the tested internal panels of the GPD MicroPC 2 and CHUWI MiniBook X N100/U300. Do not expect it to work on other devices. See the [E5 compatibility reference](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#tested-features-and-known-issues).

HDMI audio, prolonged sleep/wake and desktop stability remain qualification targets. Check your exact GPU and OS before installing.

## Download & installation

**[Download E5 — experimental release](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)** · [All releases](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

Requirements: OpenCore, Lilu 1.7.2 or later, compatible WhateverXe Graphics, AMFIAnchor and its injector. Follow the E5 [installation guide](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#installation) and [configuration guide](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#configuration). Keep AMFI enabled. Keep a bootable EFI backup, and never enable WhateverGreen and WhateverXe together. The main branch contains development source and documentation, not a stable binary.

## For enthusiasts and developers

Want to know how it works, what we tested, or how the next release is being built?

**[Explore the technical guide →](docs/TECHNICAL-GUIDE.md)**

It includes the E1–E6 history, complete v1.0.0 roadmap, validation criteria, development batches, GitHub/GitLab validation, security and release-integrity requirements.

<details>
<summary>Build and test (advanced)</summary>

For the public E5 release, check out the [E5 source tag](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.8.6-enhanced-e5). For the integrated development source, see [driver reference](README.driver.md) and the current qualification record. Requires macOS, Xcode command-line tools, Python 3.9+, MacKernelSDK and Lilu 1.7.2 development headers/library.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[Full build instructions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#build-and-test) · [Test contracts](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

## Open source & credits

Enhanced builds on the work of the original WhateverXe, WhateverGreen and Lilu communities. We welcome reproducible reports and contributions.

[Upstream project](https://github.com/b00t0x/WhateverXe) · [BSD-3-Clause license](LICENSE.txt) · [Full credits](docs/TECHNICAL-GUIDE.md#license-and-credits)
