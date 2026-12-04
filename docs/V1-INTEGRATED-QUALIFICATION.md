# v1.0.15 — Integrated Qualification

Development baseline: PR55 source `ffc59c69ada3dab414f8b4d5e3e70aee62ee6f45`. GitHub comparison against original stacked base cac1d967: 116 commits ahead, zero behind, 78 changed files. PR50 -> PR51 -> PR52 -> PR54 -> PR55 exact base/head chain, all open. Keep stack unmerged until final gates. No kernel change in this stage's initial batch.

## Evidence already established

- CI564: 265 tests, zero failures and required skips; engineering #388/#389 and GitLab #191 (254 tests, 16 jobs) passed. Artifact https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/47402400423/artifacts/15879816839 ; inner RELEASE SHA256 e7747d1357387a157382b91cff03ec9d7cec2e66c8507affecd156e4cb9941b5 ; UUID FC24951A-638E-34B8-9D1F-E3F4F4A39D4D confirmed loaded on Acer, Tahoe build 25G342.
- Both shutdown hooks ready and trace flag active; two empty histories; no matched shutdown log. Missing evidence is inconclusive.
- Owner validated a manual clean shutdown: save work, authorize System Events in advance, then `/usr/bin/pmset displaysleepnow && sleep 1 && /usr/bin/osascript -e 'tell application "System Events" to shut down'`. Panel remained black until power-off. Optional mitigation, not normal Apple-menu shutdown repair or root-cause resolution. Do not intercept power events or install a daemon. Repeatability remains unverified.
- Reported improvements in responsiveness and colors are subjective, not benchmark claims. HibernationFixup resolved suspension per owner; independent energy issue resolved. E7/Metal 3 stays isolated; HDMI audio outside current scope.

## Initial integrated gates

1. Confirm the exact current source in GitHub host/compile/stack/package/security, engineering quality and independent GitLab. Require actual check execution, no hidden mandatory skips.
2. Keep currently loaded CI564 as physical reference; no reinstall solely for new host tooling. Use checkout of integrated branch and isolated Python with requirements-diagnostics.txt. Verify exact UUID, OS build and boot session. Preserve graphics payload, brightness, power mode, resolution, ICC and boot settings.
3. Three-minute ordinary use memory observation: `python3 tools/e6_qualification.py memory-checkpoint --expected-uuid FC24951A-638E-34B8-9D1F-E3F4F4A39D4D --phase early --out memory-early`. Roughly one minute idle, one minute ordinary desktop activity, one minute return to idle. Record actual phase times, pressure, swap, WindowServer CPU, subjective symptoms. Repeat with phase late and out memory-late only if degradation naturally recurs before reboot. No forced GPU stress. Same identity dictionary and comparable workload are prerequisites, not proof of accelerator identity. Captured-observation means queries succeeded, not usable counters or hardware PASS. Output is private and non-overwriting; boot UUID and bootargs hashed. Missing samples, changed boot, absent symptom or suspicious counter values remain explicit. Stop on freeze/panic or display loss; use recovery EFI.
4. Metadata-only display collect with arm e6-st2 on matching UUID; no offscreen flag. Check visual quality manually (normal desktop, Dock, scrolling, gradients, lock/unlock) without changing color policy. Any initial login flicker or color difference remains a known observation until reproduced. Frame pacing requires genuine presentation timestamps; do not substitute synthetic traces or CPU timing.
5. Review memory/scheduler evidence, classify regressions, create focused fixes only with evidence, rerun exact-source gates and repeat targeted physical checks. No stable release from CI alone. Internal panel only until final qualification; no HDMI test required now. No claim of sustained stability, Metal 3, or resolved CSB root cause.

## Release gate

After integrated evidence review, consider stacked merge and final publication in a separate stage. Distinguish the development label v1.0.15 from the actual 0.8.6 kext bundle version; do not relabel unqualified binaries. Keep known limitations, rollback procedure, checksums and test boundaries explicit.
