# v1.0.15 — Integrated Qualification

Development baseline: PR55 source `ffc59c69ada3dab414f8b4d5e3e70aee62ee6f45`. GitHub comparison against original stacked base cac1d967: 116 commits ahead, zero behind, 78 changed files. PR50 -> PR51 -> PR52 -> PR54 -> PR55 exact base/head chain, all open. Keep stack unmerged until final gates. No kernel change in this stage's initial batch.

## Current closure status — 2026-12-04

Block 1 exact-source gates passed; Block 2 initial physical qualification accepted with ST1 on CI591. See [the current candidate and release handoff](E6-CI591-QUALIFICATION.md) for the exact identity, configuration, remaining limits and release decision. Earlier candidate settings, numbered lots and qualification commands below are historical, not new requirements.

## Owner-approved completion plan — 2026-12-04

This two-block plan supersedes the former numbered development lots as the
active work sequence. Earlier sections and version roadmaps remain historical
evidence and technical contracts, not fresh tasks or repeated exit gates.
Preserve the established E1–E6 improvements. The goal is a usable, efficient
graphics release for the reference hardware, not unlimited research.

### Block 1 — Integrated graphics development (completed for CI591)

Consolidate the existing stacked changes and review the actual source delta
against the bootable reference. Work together on connected functional areas:

- Performance: scheduler, RPS, frame pacing, GPU latency and presentation.
- Memory/stability: mapping efficiency, allocation lifecycle, cache reuse,
  task completion and recovery. Native ownership, generation, fences and
  quiescence must be established before changing reclamation or reset behavior.
- Visual/display: preserve validated dithering, colors, composition, internal
  panel and HDMI image; the ineffective shutdown-black experiment remains closed.
- Integration: reconcile branches, remove proven redundancy without weakening
  contracts, retain one candidate and documented rollback.

Use existing tools and evidence first. Do not reopen a completed audit solely
to expand coverage, introduce new numbered lots, or treat test counts and
subjective percentages as progress. Group related verified functional changes
into coherent commits and one candidate. Add focused regression tests only
for identified defects, changed behavior or required safety boundaries.
Keep existing required CI/security checks; no blanket formatting, new
infrastructure project, or speculative GPU register/allocator policy.
If a functional correction depends on missing physical evidence, carry the
specific question to Block 2 instead of spinning another audit cycle.

Block 1 exit: reconciled candidate, completed implementable evidence-backed
changes, explicit known limitations and unresolved physical questions,
successful required exact-source build/test/security gates, rollback retained.
Do not require a speculative performance gain or an unsupported native fix
merely to finish this block.

### Block 2 — E6 closure

Use a single consolidated candidate for short matched physical qualification.
Verify the loaded identity and known-good rollback first. Reuse existing
early/late ordinary-use observations if comparable; capture missing evidence
only where it can change a decision. One practical initial session checks
desktop responsiveness, visual quality, video playback and HDMI image.
The known shutdown artifact is not a new qualification gate. Ordinary use thereafter can provide the late observation if the
reported degradation recurs. Do not force a prolonged GPU stress workload
while unresolved scheduler risk remains. Stop on hang, panic, corruption
or display loss.

Only fix demonstrated release-blocking regressions; recheck affected physical
behavior and rerun required automated gates on the exact final source.
Preserve optional or unproved improvements as clearly stated limitations,
not new mandatory research stages. If a severe unresolved problem makes
normal use unsafe, do not label the candidate stable; document the blocker
and offer the qualified fallback. Publish after the final release decision,
with version, SHA, package integrity, setup, known limitations and rollback.
No claim of Linux/Windows parity or leak elimination without measurements.

CodeFarm/Grimoire are review methods, not separate agents or roadmap stages.
GitHub, GitLab, static analysis, sanitizers, Playwright and benchmarks support
both blocks; verify actual results and disclose skips. The experimental i915
track, E7/Metal 3 and HDMI audio stay paused/out of scope. Do not reopen
resolved sleep or unrelated energy work. No new physical installation until
the consolidated candidate and owner qualification request.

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

## Closed native clean shutdown experiment (historical)

Owner requested an explicit `-wex-shutdown-black` option for normal Apple-menu power-off, not restart or sleep. Initial implementation registers a priority IOKit power notification only on the accepted, unoverridden physical 46A3 Tahoe Display13 owner with qualified native panel hooks. `WEXShutdownBlackReady` confirms registration, not successful blanking. One attempt on `kIOMessageSystemWillPowerOff`; other events return immediately. Try-only panel and owner locks and existing workloop gate; verify native owner and active PW1 using the existing power-domain contract, captured PWM (not AUX), powered PPS and matching polarity. Clear only the existing PWM enable bit; read back once. No new power acquisition, new register, scanout mutation, polling, NVRAM, delayed task, or native result override. Release all acquired locks/gate on return. If any admission fails, preserve normal shutdown; no retry. Registration is removed on plugin deinit.

CI573 physical qualification did not fix the shutdown artifact despite registration. The owner closed this experiment as a cosmetic limitation. Remove `-wex-shutdown-black` from recommended and stable EFI settings at the next planned EFI update; do not request further physical tests or reopen the experiment without explicit owner instruction. The optional manual workaround above remains available. The registration indicator is cleared when the notifier is removed; this is metadata correctness, not a new visual mitigation.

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


## Lot 6.3 — CodeFarm review workflow and resource lifetime audit

Workflow adopted at owner request: architecture and planning, implementation, critical review, deterministic tests, external second opinion via FreeLLMAPI Bridge when requested, exact-source GitHub and GitLab qualification, and consolidated decision. CodeFarm roles are review phases of the primary agent, not independent model executions. Keep no experimental driver installation, no shutdown investigation, no new physical test during this pass, no unsupported private donor ABI claims. Do not send proprietary code or credentials to external reviewers.

Baseline bf3833291e7831100a01faf7863a1be064c8868d: GitHub CI574 and Engineering Quality399 successful; GitLab pipeline 3155735645 successful. Audit of actual source:
- TGLHangPending::collect verifies owner, retirement stamp, write index, context and stamp base before/after; candidate cache copies are not lifetime pins. A stable record cannot authorize freeing or reusing backing.
- TGLPPGTT::inspect/inspectChain inspect CPU-visible software and hardware table bytes, not cached GPU TLB translations; caller must own lifetime.
- TGLHangGGTT::page validates mappings and compares two observations; neither read proves GPU quiescence.
- Display13Retirement patches are a separate, exact donor display path, not render-resource retirement.
- Native allocation ownership, generation, all-engine completion and reset quiescence remain unproven. No inference of memory leak from GART arithmetic; no new kernel policy.

Test gap: tgl_hang_pending.cpp used assert and lacked an NDEBUG runner variant. Replace assert with the repository's always-evaluated TEST_REQUIRE and explicitly require normal and NDEBUG fixtures in CI. Local exact three baseline blobs verified by Git hash (test 1f7317ec608103af2ac550c47295a0d9e73bfcc8, header 9205c3b40d81566b3cf1dee7e19bd297bf1daa36, check macro 4800ddd105593c6e4e86645dd2cc41c6c3c80c33). A deliberate local-only final guard mutation (0 -> 99) was accepted by the old NDEBUG test, rejected by the corrected NDEBUG test (exit 134); original unchanged header passes corrected fixture with ASan/UBSan both normal and NDEBUG. Corrected test blob f5eea271bdc6415e400a33e84ec06d4e5f908eb5. This proves test sensitivity, not a native memory defect or GPU retirement correctness. Full remote suite required. GGTT fixture still uses assert; follow-up separate review. Public references: https://developer.apple.com/documentation/metal/resource-synchronization and https://docs.kernel.org/gpu/drm-mm.html establish general synchronization and ownership principles, not Apple's private ABI.

External Bridge issue 38 requested a general architecture review without private code; no result received at time of this commit. No kernel changes.

## Lot 6.3 — GGTT witness regression coverage

Baseline 627ab2d55309aed9eb5aed6ec57cdefab9fd4411 passed CI576, Engineering Quality401 and GitLab 3155806667 (16/16). Corrected prior release-variant contract mismatch; both platforms accepted the updated eight-test inventory.

GGTT failure-only capture does not own mappings or establish retirement. The history lookup selects the latest overlapping immutable receipt, even if later validation rejects it; never infer an older valid mapping or infer GPU TLB state from matching CPU-visible PTEs. Reuse/free still requires native ownership, generation, quiescence and completion evidence. No kernel policy change.

Promote tgl_hang_ggtt.cpp to always-evaluated TEST_REQUIRE; preserve the 128 x 64 existing history cases, add invalid CPU/physical coordinates with no callbacks, loss of CPU translation between samples, either single inaccessible PTE observation, and full-capacity refusal with neither callback. Register and require normal/NDEBUG variants, update independent exact inventory in the same commit (nine variants). Local four baseline blobs verified by Git hash. A local-only mutation removing the mismatch status bit (4) passed old NDEBUG test and was rejected by new NDEBUG test (exit 134); unchanged header passed both ASan/UBSan modes. Local corrected test blob 84550b35c8c3d7849610951ef7d2115d1a8e9ec5. Complete checkout unavailable due to DNS; full runner execution deferred to exact-source CI. This is host-test coverage, not native GPU execution or demonstrated memory reclamation. No production, EFI, allocator or boot-argument changes.

## Lot 6.3 — submission receipt admission and lifetime boundary

Exact baseline 3a3d9c90fb0dbf45607225b31478ffed5f64a342: CI577, Engineering Quality402 and GitLab 3155852195 (16/16) passed. Audit tglSubmitHistoryRecord/Publish and TGLSubmitHistory::contextSlots. A before/after native submit record is not a completion fence; q[7] is a sampled reset epoch, q[9] is a diagnostic guard, and slot stamp/descriptor observations do not pin a native resource. The frozen history is bounded and can omit busy slots. Do not infer atomic cross-slot ownership, all-engine retirement, quiescence or reclaim permission. The native completion emitter fixture requires the admitted donor binary, which is not available in this local environment; no native replay or physical result claimed.

Confirmed diagnostic admission gap: tglSubmitHistoryRecord checked only bit 1 of render ACK at 0xd84. UINT32_MAX also passes the old predicate and admits no-fault context reads and the subsequent MMIO register sample loop. Other existing paths explicitly reject this sentinel. Add a shared pure captureReadable(uint32_t) predicate and use it at the existing gate. Keep the raw ACK, guard=4, timestamps, bounded history and native submit unchanged; on all-ones no context or register sample loop is entered. No additional MMIO, forcewake, reset, GPU scheduling, completion, reclaim, or allocation policy. An ACK that is not all-ones and has bit 1 set still does not prove ownership, native lifetime or GPU completion.

Regression: existing tgl_submit_history host fixture checks zero/missing bit, all-ones sentinel, high-bit patterns and the low 16-bit domain. Isolated local C++ harness using exact old predicate and proposed helper reproduced the sentinel acceptance (exit 134); corrected predicate and the same cases passed ASan/UBSan normal and NDEBUG. This is isolated predicate coverage, not execution of the full checkout or macOS caller. Full exact-source CI, including the existing required tgl_submit_history test, must validate integration. Preserve the installed build and bootable EFI. No experimental i915 work initiated.

## Lot 6.3 — enclosing identity and diagnostic consumer qualification

Baseline c2d1634dbfb479a8b878407210b118a647c7f49d: CI579, Engineering Quality404 (including three browser smoke jobs), GitLab 3155921442 passed. Three CI annotation warnings are Node.js 20 deprecation for pinned checkout/upload/download actions (one annotation per completed job). Separate compiler warnings exist, including Lilu headers and local Swift/C++ code; do not equate CI success with warning-free source. Action upgrade belongs to an independently reviewed dependency task, not this lifecycle fixture.

Reviewed TGLHangPending::collect and TGLHangDetail::collect. The former records candidate-level stability separately from enclosing guard q[2]; the latter rejects nonzero enclosing guard before ownership, backing and graph reads. Stable candidate bytes do not prove native ownership, GPU fence completion, reset quiescence or all-engine retirement. Expand tests for context, stamp base, stamp index changes, missing final read, short cache record (no payload read), overreported payload count; preserve existing tests. Convert detailed fixture assertions to TEST_REQUIRE, require normal and NDEBUG variants and independently assert exact runner inventory (ten variants). Explicitly verify each nonzero pending guard 1..5 prevents dependent reads and physical walks.

Local isolated pending fixture: baseline source/header/check blobs f5eea271bdc6415e400a33e84ec06d4e5f908eb5, 9205c3b40d81566b3cf1dee7e19bd297bf1daa36, 4800ddd105593c6e4e86645dd2cc41c6c3c80c33. Updated test blob e76ad8705c7501d59bcccaaa29817b589544a6d5 passed ASan/UBSan normal and NDEBUG. Local-only independent mutations removing the context, stamp base and index final comparisons each rejected with exit 134; baseline header restored. Full local clone blocked by DNS, detailed fixture and complete runner remain remote CI gates. No production code changes; no allocator, scheduler, experimental track or EFI changes. No proof of physical leak or reclaimed resources.
