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

## Optional native clean shutdown experiment

Owner requested an explicit `-wex-shutdown-black` option for normal Apple-menu power-off, not restart or sleep. Initial implementation registers a priority IOKit power notification only on the accepted, unoverridden physical 46A3 Tahoe Display13 owner with qualified native panel hooks. `WEXShutdownBlackReady` confirms registration, not successful blanking. One attempt on `kIOMessageSystemWillPowerOff`; other events return immediately. Try-only panel and owner locks and existing workloop gate; verify native owner and active PW1 using the existing power-domain contract, captured PWM (not AUX), powered PPS and matching polarity. Clear only the existing PWM enable bit; read back once. No new power acquisition, new register, scanout mutation, polling, NVRAM, delayed task, or native result override. Release all acquired locks/gate on return. If any admission fails, preserve normal shutdown; no retry. Registration is removed on plugin deinit.

This is an experimental visual mitigation, not a fix for framebuffer corruption. The Apple XNU priority notification precedes power-plane driver shutdown but can follow the first visible artifact; a successful PWM readback is not optical proof and native teardown may subsequently re-enable illumination. AUX and unqualified panels remain unsupported. Do not enable by default or assume it works from CI. Test only a separately backed-up build after all gates: add the opt-in flag once, verify registration, use the original Apple-menu shutdown, observe a black screen through complete power-off, then check boot, restart, brightness, sleep/wake and ordinary use. If ineffective or any regression occurs, remove the flag and use the validated manual workaround. No extra HDMI test for this iteration.

References: https://github.com/apple-oss-distributions/xnu/blob/main/iokit/Kernel/IOPMrootDomain.cpp ; https://github.com/apple-oss-distributions/xnu/blob/main/iokit/IOKit/pwr_mgt/RootDomain.h .


## Lot 6 — memory counter provenance, 2026-12-04

CI573 physical baseline: 18/18 captures, 17 modular matches of GART used minus reusable orphan bytes, all strict text series unusable because of duplicate occurrences or high-bit observations. The report does not preserve registry entry identities or distinguish properties on an entry from its PerformanceStatistics dictionary. The text collector remains unchanged. Add a separate, bounded, stdin-only structured plist diagnostic, using the existing safe plist parser and counter validation; retain only registry entry IDs, two explicit property locations, and allowlisted counters. Repeated IDs and distinct entries are preserved, not merged. No inferred zero, no signed normalization, no claim of ownership, and no raw plist exported. Use only within the same boot. An empty report is not evidence of absence of allocations.

Optional future physical collection (not requested now), on the same verified WEX boot and using the pinned diagnostic environment:
```sh
set -o pipefail
/usr/sbin/ioreg -a -r -c IOAccelerator -d 1 -l -w0 | python3 tools/gpu_memory_provenance.py
```
Apple public IOKit API reference: https://developer.apple.com/documentation/iokit/1514719-ioregistryentrygetregistryentryi . The exact Tahoe archive structure and native publisher must still be validated on hardware. Entry ID is not allocation identity.

Complementary clean-room architectural reference only: IrisXeMetal Driver v0.70.10, src/IrisXeGPU.cpp (mtlSpaceOp) and src/accel/IrisXeAccel.cpp (makeTask). Its own PPGTT mapping/unmapping counts and task ranges are separate from physical residency. It explicitly retains page tables when a timed-out job might still access them; it also permits mapping without waiting on the job lock subject to assumptions specific to that driver. Neither policy is portable without independently proving the native Apple donor lifetime, lock and retirement contracts. No upstream code copied. The Apple private counter writer is not present as a binary in the tracked tree; the donor declarations alone cannot prove its implementation. No allocator, kernel, scheduler or EFI changes, no new physical test and no shutdown work.

Local isolated RED: missing new module; GREEN: four focused tests in normal and optimized Python, with exact existing counter constants/uint helper extracted into isolated fixture. Full repository tests, CLI integration (including existing safe plist parser), macOS build and independent GitLab validation still required. Source compatibility with the actual device remains unverified.
