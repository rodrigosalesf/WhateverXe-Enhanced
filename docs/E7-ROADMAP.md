# E7 — Advanced Graphics & Media Acceleration (planned)
Renumbered from the former E8 on 30 Nov 2026 by maintainer direction. Maintainer approved isolated E7.1 research and implementation on 1 Dec 2026 before E6 closure; physical GPU execution, integration and release remain subject to applicable stability gates. Preserve genuine Metal 2; never advertise unsupported feature bits or codecs. Sequoia and Tahoe are separate qualification targets.

| Module | Scope and exit evidence |
|---|---|
| E7.1 | Started: [initial qualification](E7.1-METAL3.md); feature/ABI research and real GPU workloads, not feature spoofing; [isolated alternative backend research](E7.1-ALTERNATIVE-BACKEND.md) |
| E7.2 | VP9 hardware decode; verify actual VideoToolbox session and decoded output |
| E7.3 | AV1 hardware decode; same real-session validation |
| E7.4 | H.264/HEVC hardware encode; verify actual encoder, bitstream and quality |
| E7.5 | VideoToolbox / Intel media integration; compare same payload/OS/codecs |
| E7.6 | WebGPU and Metal interoperability; real application and conformance tests |
| E7.7 | 4K60 playback; matched codec/profile, frame drops, CPU load and decode path |
| E7.8 | Media energy efficiency; matched measurements, no inferred battery benefit |
| E7.9 | Integrated benchmarks, regression tests, documentation and rollback |

E6 now owns Advanced Display Quality; The former HDMI audio, display recovery and suspend/resume roadmap is removed from active project scope. E7.1 initial diagnostic implementation is in progress; remaining modules are planned. No new GPU capability is guaranteed by physical silicon capability alone.

E7.1 physical Linux checkpoint (2026-12-02): maintainer receipts show 256/256 compute values and 4/4 persistent lowering reuse on exact Intel 46A3/ANV. This qualifies only the tested translated Linux workloads. Native Metal3, native archives/ICB, scheduler and macOS transport are still unqualified. DGC-free indexed rendering is an isolated software experiment, pending CI; see [execution evidence](E7.1-AIR-EXECUTION.md).

Checkpoint 099ea26: all seven GitHub workflows and GitLab #66 approved. DGC-free indexed render (64/64 pixels) and three synchronization controls (48/48 output words) passed on software Vulkan. Physical Linux compute evidence is unchanged. Next isolated macOS work: CPU-only IOSurface backing and exact 46A3 registry association; see [architecture contract](E7.1-ARCHITECTURE-CONTRACT.md). Not a native GPU transport or driver port; no Metal3 capability change.

Checkpoint 0c4caf7: all seven GitHub workflows and GitLab #67 approved; CPU IOSurface Mach-port backing 32/32 pixels verified in macOS CI. Next isolated batch adds descriptor admission and actual public Metal IOSurface texture wrapping/lifetime controls, with explicit NOT_RUN on hosted runners lacking an unambiguous Metal device. No native GPU dispatch, transport or Metal3 qualification. Codacy deferred to final integrated quality validation by maintainer direction.

Checkpoint 1b067e0: all seven GitHub workflows and GitLab #68 approved; reference Metal IOSurface wrappers retained backing and verified 64/64 CPU pixels. Next isolated batch tests bounded public Metal shared-buffer command submission across two queues on hosted macOS only, with explicit NOT_RUN when prerequisites are absent. No Acer GPU submission, no private accelerator transport, no native scheduler or Metal3 qualification. Codacy remains deferred.

Checkpoint a146880: seven GitHub workflows and GitLab #70 approved; host range/oracle and sanitizers passed, but two-queue Metal submission explicitly NOT_RUN because the reference-device admission gate refused. Next batch splits refusal diagnostics and adds Intel/Apple Silicon hosted comparison with independent GitLab Tahoe reference lane. No paid larger runner or physical GPU submission on Acer. Codacy deferred. See [current E7.1 milestone checklist](E7.1-STATUS.md).
