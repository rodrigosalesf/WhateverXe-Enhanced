# E6 — Advanced Graphics & Media Acceleration (planned)
Do not begin activation until the E5.1 stability gate is satisfied. Preserve genuine Metal 2; never advertise unsupported feature bits or codecs. Sequoia and Tahoe are separate qualification targets.

| Module | Scope and exit evidence |
|---|---|
| E6.1 | Metal 3 feature/ABI research; real GPU workloads, not feature spoofing |
| E6.2 | VP9 hardware decode; verify actual VideoToolbox session and decoded output |
| E6.3 | AV1 hardware decode; same real-session validation |
| E6.4 | H.264/HEVC hardware encode; verify actual encoder, bitstream and quality |
| E6.5 | VideoToolbox / Intel media integration; compare same payload/OS/codecs |
| E6.6 | WebGPU and Metal interoperability; real application and conformance tests |
| E6.7 | 4K60 playback; matched codec/profile, frame drops, CPU load and decode path |
| E6.8 | Media energy efficiency; matched measurements, no inferred battery benefit |
| E6.9 | Integrated benchmarks, regression tests, documentation and rollback |

E7 remains HDMI audio, display recovery, suspend/resume. All modules are planned, not implemented or guaranteed by physical silicon capability alone.
