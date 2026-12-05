# Enhanced E5 finalization — experimental release candidate

**Maintainer decision (2026-11-27):** close E5 on reviewed engineering deliverables and a successful integrated CI, without requiring new physical hardware tests; defer unresolved functional fixes and hardware qualification. This is not authorization to activate unverified audio, power or Metal paths. E6 may begin after the E5 experimental release gate, not after a claim of full physical qualification.

## Historical milestone decision (2026-11-28)

This records the decision at that date, not the current roadmap. See the [current E6 qualification record](docs/E6-CI591-QUALIFICATION.md).

- **E5 — experimental graphics baseline.** Close against the integrated baseline and release checks below. Preserve the existing HDMI picture and include external video in regression checks. HDMI sound, reconnect audio and HDMI wake recovery are E7 deliverables. Prior HDMI investigations remain historical evidence.
- **E6 — Metal 3.** Start from the CI-approved experimental E5 baseline, without implying new hardware qualification. Record the current Metal capabilities and run reproducible on-device workloads before enabling or advertising additional features.
- **E7 — HDMI audio and external display recovery.** Carry forward draft PR #27. First qualify the framebuffer, codec, digital pin and ELD route on each target OS; then implement playback and reconnect; finally verify external display and audio recovery after real sleep. Acceptance on the Acer 46A3 requires audible stereo from the selected HDMI sink, reconnect, successful wake with restored picture and sound, and regression checks for internal panel, analog audio and Metal. Document results separately for Sequoia and Tahoe. HDMI image already observed on the Acer is the video baseline.

## Scope and evidence

- Base: WhateverXe 0.8.6; compatible Graphics companion 0.4.5 as documented upstream.
- Integrated diagnostic work: HDMI preflight/ELD/hotplug replay, GPU telemetry, frequency and RC6 decoders, display power/restore guards, advanced Metal probe, frame pacing, memory accounting/time series, bounded flight recorder and installation preflight. See PRs #4–#21 and the E5 roadmap in main README.
- PR #22: read-only HDMI hotplug pair, CI #77 successful, integrated as b254155. PR #23: native HDMI payload/ABI/route/lifecycle/DIP preparation, CI #83 successful. PR #24: host-only transactional DIP and rollback with readback, CI #84 successful, integrated into audio branch as eb3f4d6. PR #25: reference ABI CI, CI #85 successful as a job, but the ABI result itself is incomplete (AppleHDA/controller unavailable or unsupported; three framebuffer symbols present).
- Combined integration [CI #88](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46007717922) passed for `567c4b466e72e6fc90cdfe192542998c7ff0f00e`: CPU, scoped static analysis, Metal host-only checks, DEBUG/RELEASE builds and packaging. PR #26 merged as `5ec5e30fba9bc46be10319bef53a08adf73ac2bf`; `e21eb73c81cb16e542b7b8a346251dc1055de437` changes only this document relative to that integrated source. CI artifact 15202269386 is available, but the final release must be built and verified for its own exact source. PR #27 remains a separate E7 draft.

## Explicitly unresolved / deferred

| Area | Engineering disposition | Required future evidence |
|---|---|---|
| HDMI audio stream and hotplug | Native payloads and rollback are standalone; upstream reference is attributed and not compiled/registered. Keep active path unchanged. No functional fix claimed. | Target AppleHDA ABI/layout, exact loaded framebuffer identity, digital codec and pin/transcoder ownership, DIP semantics, hook/rollback integration, audible playback, reconnect and internal audio regression. |
| Suspend/resume and display power | Existing E5.7 scoped restoration guards and diagnostics retained; no additional unverified power writes or sleep workaround. | Controlled sleep/wake, panel and external display restoration, power-state and assertion captures. |
| GPU clocks/RC6/telemetry | Read-only decoders and diagnostics, not a new clock or power policy. | Synchronized workloads, verified counters, residency and power measurements. |
| Memory accounting | Detect anomalous values and temporal gaps without changing allocation accounting. | Live captures, ownership and root-cause analysis. |
| Metal/graphics | Preserve existing Metal path; CPU/compile checks are not GPU tests. No new Metal 3 claims. | Feature-specific and prolonged GPU workloads, E4/E5 comparison, internal/external display and brightness. |
| Multimedia, performance, battery | No new measured improvement or hardware video decode claim. | Repeatable benchmarks, decode/encode and energy measurements. |

## Release gate

Review combined changes and licensing, run all required CPU/static checks and DEBUG/RELEASE builds on Intel macOS, verify packaged artifacts and checksums, prepare installation/rollback guidance and publish only as experimental after the final integrated commit passes. Preserve E4 as a bootable fallback; do not install alongside WhateverGreen or change EFI/security settings automatically. Do not release failed checks or claim physical qualification. No new kernel audio hooks, MMIO writes or codec commands are introduced by the HDMI prep. E6 is dedicated to Metal 3 research; track every deferred E5 item without marking it resolved.

## Experimental publication checklist

- Proposed tag: `v0.8.6-enhanced-e5`, with the kext bundle version kept at `0.8.6`.
- Require a successful CI on the release source and a tagged build; attach DEBUG/RELEASE ZIPs and SHA256SUMS from that build, verify checksums, and mark the GitHub release as a prerelease. Do not replace the E4 fallback or advertise Metal 3.
- Before installation, retain a bootable EFI backup and the matching working Graphics package. Replace only the kext in the test EFI, validate OpenCore configuration, and boot the fallback if a regression occurs. Never enable WhateverGreen alongside WhateverXe. Record exact OS/build and package versions.
- Pending physical qualification: internal display and brightness, HDMI picture regression, Metal compute/render and advanced workload outputs, GPU counter integrity and sleep. HDMI sound, reconnect audio and HDMI wake recovery remain E7 work. No promise of a new hardware result on either Sequoia or Tahoe.
