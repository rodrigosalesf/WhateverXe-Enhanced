# E7 — Advanced Graphics & Media Acceleration (planned)

> Historical research — frozen by CI486 maintenance on 2026-12-06. Retained for reference, not an active roadmap. See [maintenance policy](CI486-MAINTENANCE.md) and [knowledge index](CI486-KNOWLEDGE-INDEX.md).

Renumbered from the former E8 on 30 Nov 2026 by maintainer direction. Begin after the display-quality cycle and applicable stability gates; sequencing can be revised. Preserve genuine Metal 2; never advertise unsupported feature bits or codecs. Sequoia and Tahoe are separate qualification targets.

| Module | Scope and exit evidence |
|---|---|
| E7.1 | Metal 3 feature/ABI research; real GPU workloads, not feature spoofing |
| E7.2 | VP9 hardware decode; verify actual VideoToolbox session and decoded output |
| E7.3 | AV1 hardware decode; same real-session validation |
| E7.4 | H.264/HEVC hardware encode; verify actual encoder, bitstream and quality |
| E7.5 | VideoToolbox / Intel media integration; compare same payload/OS/codecs |
| E7.6 | WebGPU and Metal interoperability; real application and conformance tests |
| E7.7 | 4K60 playback; matched codec/profile, frame drops, CPU load and decode path |
| E7.8 | Media energy efficiency; matched measurements, no inferred battery benefit |
| E7.9 | Integrated benchmarks, regression tests, documentation and rollback |

E6 now owns Advanced Display Quality; The former HDMI audio, display recovery and suspend/resume roadmap is removed from active project scope. All modules are planned, not implemented or guaranteed by physical silicon capability alone.
