# WhateverXe-Enhanced

[Português (Brasil)](README.pt-BR.md) · [日本語](README_ja.md)

**A smoother, more reliable graphics experience for Intel Xe-LP Hackintosh systems.**

An independent, open-source fork of [WhateverXe](https://github.com/b00t0x/WhateverXe), built for people who want to enjoy macOS on compatible Intel integrated graphics.

[![Download experimental E5](https://img.shields.io/badge/Download-E5%20experimental-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) [![Stable release in development](https://img.shields.io/badge/v1.0.0-In%20development-orange?style=for-the-badge)](docs/TECHNICAL-GUIDE.md#roadmap-to-v100)

[Download & installation](#download--installation) · [Compatibility](#compatibility) · [Technical details for enthusiasts](docs/TECHNICAL-GUIDE.md)

## What makes Enhanced different?

| | Our focus |
| --- | --- |
| **Beautiful visuals** | Selected development builds have shown smoother-looking gradients and less visible color banding on the reference laptop. |
| **A responsive desktop** | We are working to reduce stutter when moving windows, switching apps and using macOS animations. |
| **Reliable graphics** | Defensive driver improvements and verified graphics workloads help establish a more dependable foundation. |
| **Everyday compatibility** | Real Metal 2 acceleration and HDMI picture have been observed on our test system. |
| **Careful releases** | Each production candidate must pass code review, security checks, real hardware tests and a verified rollback procedure. |

Visual improvements observed in E6 development builds are not all included in the current public E5 download. Performance and reliability gains vary by system and configuration.

## Where we are today

- **Available now:** E5 (0.8.6), an experimental release, with graphics reliability and diagnostic improvements.
- **In development:** v1.0.0, our first official stable Enhanced release, bringing together the work from E1 through E6 in one package.
- **Still being improved:** unexpected freezes, shutdown-logo discoloration, HDMI audio, long sleep/wake reliability, display artifacts and desktop smoothness.

We will only label v1.0.0 stable after it meets our documented acceptance criteria. There is no claim of universal compatibility or guaranteed freedom from bugs.

## Compatibility

Our main test laptop is the **Acer Aspire 5 A515-57**, with Intel Core i5-12450H and Intel Xe-LP UHD graphics. We have tested graphics functionality on macOS Sequoia and Tahoe separately.

Other systems may work depending on the GPU, macOS version and configuration. The original project's compatibility list is not an independent Enhanced certification. See the [technical guide](docs/TECHNICAL-GUIDE.md#hardware-evidence) before installing.

## Download & installation

**[Download E5 — experimental release](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)** · [All releases](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

Follow the instructions for the selected release and use compatible Lilu and WhateverXe Graphics components. Keep a bootable EFI backup, and never enable WhateverGreen and WhateverXe together. The main branch is documentation, not a stable binary.

## For enthusiasts and developers

Want to know how it works, what we tested, or how the next release is being built?

**[Explore the technical guide →](docs/TECHNICAL-GUIDE.md)**

It includes the E1–E6 history, complete v1.0.0 roadmap, hardware evidence, development batches, GitHub/GitLab validation, security and release-integrity requirements.

## Open source & credits

Enhanced builds on the work of the original WhateverXe, WhateverGreen and Lilu communities. We welcome reproducible reports and contributions.

[Upstream project](https://github.com/b00t0x/WhateverXe) · [BSD-3-Clause license](LICENSE.txt) · [Full credits](docs/TECHNICAL-GUIDE.md#license-and-credits)
