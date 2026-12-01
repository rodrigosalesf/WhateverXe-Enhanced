# E6 integrated experimental candidate — 2026-12-01

Single candidate across E6.1–E6.10.8, based on 3f7b5b558a7ce1a94dae6a3845b9d01bae3db256 (CI317/318 and engineering51/52 passed, GitLab32 15/15). Preserve ST2, existing RPe and Metal 2, no EFI/audio/HDMI recovery or E7 activation. Not a stable release.

## Actual changes
- E6.1–E6.9: align retained-color receipt decoding with kernel E6DisplayQuality, including PIPE_MISC precision bit23 and rounding bit8. Reject false match and retain valid negative observations. Expose precision bit; preserve native color paths and panel gate. No new display writes. Regression tests for all three experiments.
- E6.10.1: revalidate initialized CSB streamer, generation and sticky state during submit preparation, before optional same-tail operation and immediately before native submission. Existing fatal policy retained. This closes a source-level stale-authorization gap under native serialization, not a proven cross-CPU lock or CI211 root-cause fix. No new MMIO writes or speculative recovery. New helper tests and kernel wiring checks.
- E6.10.2: reviewed donor resetAndResume, bounded one-pass recovery and BCS stamp timeout tests; no speculative reset/replay for unknown CSB events.
- E6.10.3: include RPe in capture and comparison; reject RPe without response or mismatched RPS configuration. Existing RPS, texture/cache/allocator policies unchanged. No claimed throughput gain.
- E6.10.4: replace shared predictable /tmp test strings with actual private TemporaryDirectory fixtures; retain environment rejection test. Keep defusedxml, clean environment, strict DTD, bounded executor and all scanner rules. Prior 11 Codacy findings include two exception-class warnings and three fake-path warnings. Individual classification and new scan remain required.
- E6.10.5: reviewed native shutdown lifecycle, active-reference exclusions and error handling; red logo not solved without qualified reverse-handoff evidence.
- E6.10.6–8: default collection to metadata only; explicit --run-offscreen reserved for scheduler-qualified operation. One candidate, changelog and acceptance matrix, no automatic release.

## Evidence and literature
Historical reports and E6-DEVELOPMENT.md identify same-identity/newQueue=0 events on several engines. CI211 raw 0x0004000000040000, previous 0x0004000500040001, head10/index11, matching HWSP/MMIO, zero retries. Earlier NoCCS crash log records engine2 raw 0x0002800000028018. Original CI211 full panic file not recovered. Proposed lite-restore explanation is a hypothesis, not proof of Apple's native retirement contract.

Scite consulted: Daly and Feng, bit-depth extension, https://doi.org/10.1889/1.1867100 (metadata/abstract; restricted full text); Kim et al., predictable GPU access, https://doi.org/10.1016/j.sysarc.2018.05.003 (abstract/excerpts); Capodieci et al., deadline scheduling with preemption, https://doi.org/10.1109/RTSS.2018.00021 (abstract/excerpts). These inform perceptual assessment and explicit synchronization, not Alder Lake temporal mode or Apple ownership. Existing primary research: Linux i915 v6.12 https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_execlists_submission.c and https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_display_regs.h.html.

## Acceptance
One GitHub DEBUG/RELEASE and GitLab pinned source candidate, existing engineering gates retained. New tests pending CI, not certified locally against full checkout. Preserve known-good EFI and exact loaded UUID. Only short ordinary desktop/static-pattern observation until scheduler incident solved; no sustained stress, forced temporal mode, automatic RPe activation, fabricated 8-bpc/FRC, speculative retirement or shutdown fix. Physical proof and stable release gates remain open.
