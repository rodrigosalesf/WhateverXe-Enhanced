# E7 — Graphics API evolution and media acceleration

Metal 2 compatibility is the first priority of the graphics API laboratory.
Run the laboratory alongside stability, performance, power and display work.
Keep new backends and private ABI experiments on isolated branches until they
have independent evidence for the affected capabilities. Qualify Sequoia and
Tahoe separately.

| Workstream | First useful qualification |
|---|---|
| M1 Metal 2 | Check render, compute and blit output, then measure pipeline creation, resource reuse and submission latency under matched workloads. |
| M2 Later Metal capabilities | Use matched legacy controls for dynamic libraries, binary archives, and render and compute ICB. Record the first rejected stage and verify correct output before changing capability reports. |
| M3 Vulkan portability | Exercise an application and record the selected ICD, portability extensions, shader translation, synchronization and output. Track native Vulkan transport as separate work with its own driver ownership contract. |
| M4 Intel drivers and compilers | Compare Linux ANV, Iris, i915/Xe and Intel compiler behavior on pinned source revisions. Document kernel, firmware, memory and licensing requirements for proposed reuse. |
| M5 Application translation | Evaluate ANGLE, Dawn or wgpu against a specific application or conformance gap. Record the backend actually used and any software fallback. |
| M6 Compute and media | Check real output for each codec, profile and decode or encode path. Record hardware decoder or encoder selection separately from CPU and presentation measurements. |
| M7 Validation | Maintain small render, compute, texture, heap and synchronization probes with deliberate failures and reproducible input identities. |

Record capability advertisement, compilation, pipeline creation, submission,
execution, output correctness, stability and measured performance separately.
Include the OS build, backend and device identity. Hosted compilation and
software execution remain valid observations at their tested boundaries. Use
physical GPU receipts for physical execution claims and matched measurements
for performance or energy claims.

## Media and release qualification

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
