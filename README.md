# WhateverXe-Enhanced

[Português (Brasil)](README.pt-BR.md) · [日本語](README_ja.md)

## HDMI sound and hardware VP9 playback

**[Download 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [Source](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

The Acer Aspire 5 A515-57 played 4K60 video in Safari and Chrome. HDMI audio worked on a TV. Speakers and headphones work with the separate SimpleHDA layout 66 update.

**Intel 8086:46A3 · 1025:1616 · macOS Tahoe 26.7.3 · Graphics 0.4.6**

Experimental release for this configuration. VP9 requires the matching XeVP9 companion and a trusted local signature. The kext alone cannot enable it. No new AV1 or VP8 support.

**[Developer and enthusiast guide](docs/TECHNICAL-GUIDE.md)**

![WhateverXe-Enhanced](docs/images/WhateverXe-pagina-inicial.png)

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

[Compatibility / MIPI DSI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/README.md#compatibility)

## Download & installation

**[Download 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [Source](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

Keep a bootable USB recovery EFI and AMFI enabled. Use OpenCore, Lilu 1.7.2+, Graphics 0.4.6 and its AMFIAnchor components. Never load WhateverGreen alongside WhateverXe. Check SHA256SUMS before testing.

## For enthusiasts

Start with HDMI. Add VP9 only after preparing the signed driver. Keep TGLDmic separate and use SimpleHDA without external AppleALC. To roll back VP9, restore the original VA bundle and configuration files as well as the EFI.

[Developer and enthusiast guide](docs/TECHNICAL-GUIDE.md)

## For developers

Want to know how it works, what we tested, or how the next release is being built?

**[Explore the technical guide →](docs/TECHNICAL-GUIDE.md)**

It includes the E1–E6 history, complete v1.0.0 roadmap, validation criteria, development batches, GitHub/GitLab validation, security and release-integrity requirements.

<details>
<summary>Build and test (advanced)</summary>

For developers, check out the intended [Acer 1 source tag](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1), not the homepage branch. Requires macOS, Xcode command-line tools, Python 3.13+ for macOS host tests (`tools/test.py`), MacKernelSDK and Lilu 1.7.2 development headers/library.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[Full build instructions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/README.md#build-and-test) · [Test contracts](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

## Open source & credits

Enhanced builds on the work of the original WhateverXe, WhateverGreen and Lilu communities. We welcome reproducible reports and contributions.

[Upstream project](https://github.com/b00t0x/WhateverXe) · [BSD-3-Clause license](LICENSE.txt) · [Full credits](docs/TECHNICAL-GUIDE.md#license-and-credits)

[b00t0x · WhateverXe](https://github.com/b00t0x/WhateverXe) · [Acidanthera · WhateverGreen, Lilu, AppleALC](https://github.com/acidanthera) · Kohaku & [jkbuha · HDMI](https://github.com/jkbuha/WhateverXe-contrib/commit/94b8fb60da84079d33e33ace2134d4a9d28cc88a) · [rodgod-rr · XeVP9](https://github.com/rodgod-rr/XeVP9/tree/717b5d1e182443258da5bebe6b57624fe834cb74) · [#295](https://github.com/b00t0x/WhateverXe/issues/295) · laobamac (SimpleHDA) · lgs3137 (ALC256) · TGLDmic & Enhanced contributors
