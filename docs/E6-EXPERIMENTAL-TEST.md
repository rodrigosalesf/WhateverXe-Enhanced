# E6 single integrated experimental candidate

Source baseline CI254; physically qualified short reference CI241, rollback CI239. Wait for green full CI and keep a bootable backup EFI. Do not overwrite the only bootable EFI. This is not a release and the unresolved CSB12 failure prohibits sustained stress. If the panel goes dark, flickers, displays artifacts or the system hangs, stop and boot the backup EFI. Do not proceed if you are sensitive to flicker. Remove the new flag to return to baseline; keep all existing unrelated boot args and pinned Lilu/Graphics payload.

| Arm | Required E6 flags | Expected PIPE_MISC mask 0x1fc |
|---|---|---|
| Baseline spatial/truncation | -wex-e6-spatial -wex-e6-trunc | 0x150 |
| Hybrid ST1 | -wex-e6-spatial -wex-e6-trunc -wex-e6-st1 | 0x154 |
| Explicit round-up | -wex-e6-spatial -wex-e6-round | 0x050 |

Test baseline on new binary first. Keep existing response flag unchanged for color comparison. Try ST1 only after backup boot is verified, then restore baseline before trying round-up. Never combine ST1 and round-up. No hot switching. ST1 is an experimental adjacent-generation-derived encoding, not proven supported on this panel. Use the same static grayscale/dark/RGB ramp, brightness, ICC, resolution, refresh and camera exposure. Stop on flicker or artifacts. No new GPU load required to assess visual patterns. Existing e6_display_probe.py decodes WEXE6ExperimentPlan and WEXE6ExperimentObserved from a saved ioreg plist; a plan alone is not evidence of application. Readback only available at the retained mode boundary; missing readback is inconclusive. For optional bounded offscreen qualification once ordinary use is stable, e6_qualification.py collect supports --arm e6-st1 / e6-round with the exact expected loaded UUID. It runs a short Metal benchmark; skip if any instability. Never use 3/15/30/60-minute stress until CSB12 is resolved.

RPS V3: after restoring spatial/truncation, compare identical boot args with and without -wex-e6-rps-v3, keeping -wex-e6-rps-response. Only valid native active demand may gain a second 50MHz step below RPe and RP0; idle and native limits unchanged. Read WEXE6RPSV3Enabled and existing power/frequency receipts; a true property is not proof of a frequency increase. Stop if heat, artifacts or instability. Use short ordinary desktop observations only; no forced clocks, RC6 override or sustained GPU workloads.

Unresolved: CSB same-identity no-newQueue detail4; no speculative admission/retirement. Native allocator texture cache, zero-copy, CCS and buffer reuse need ownership/coherence proof. No new gamma curve or global WindowServer changes; physical FRC, actual ST1 support and visual benefit unknown. No stable release until all required physical gates close.
