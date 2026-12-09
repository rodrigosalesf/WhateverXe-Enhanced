# Regression reference matrix
Target: Acer Aspire A515-57, i5-12450H, Xe-LP 8086:46A3, 6-bit internal display. Production untouched. Issue numbers refer to https://github.com/b00t0x/WhateverXe/issues/ and are reported observations, not established causes. Scoped search, not exhaustive.
| Area | Upstream | VM reference | Physical validation still required |
|---|---|---|---|
| Boot/shutdown red logo | 189,282,311,281,122 | direct/staged RGBA/BGRA, odd stride | actual logo, scanout and boot handoff |
| Banding/color | 105,128,285,74,268 | synthetic 6/8-bit quantization | real panel gradient and dithering |
| UI stutter/freezes | 230,130,280,259,126 | Canvas/WebGL, CoreImage and readback | frame pacing, WindowServer stability |
| HEIC/CoreImage | 234 | 1080p/4K rendering, HEIC roundtrip CPU/Metal context | actual Preview/Quick Look interaction |
| Video/fullscreen | 290,75,168,262,235 | existing capability flags; image reference only | clear video playback, seek, fullscreen, codec and encode fidelity |
| HDMI video/audio | 124,181,283,268 | existing CoreAudio transport inventory | physical sink detection, audio and color |
| DRM | 48 | prior EME probes and AVFoundation | authorized playback, no DRM bypass |
| Power/sleep | 87,269,316,299,279 | prior power metadata | physical idle/load watts and sleep/wake |
| Metal memory/queues | 47,239,293,309 | texture readback and sequential event reference | bounded resource lifetime and mixed workloads |
| WebGL | 276 | WKWebView WebGL1/2 pixel readback | actual Safari/Chrome on Xe-LP |
No physical GPU exposed by GitHub. This workflow does not reproduce hardware hangs, sleep or firmware failures. No changes to platform security, no proprietary binaries. New results are controls for subsequent user-authorized physical validation.
