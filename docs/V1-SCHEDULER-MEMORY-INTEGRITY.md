# v1.0.12 — Scheduler and memory integrity

## Baseline and limits

Base: PR #51, source `4c030384eca27280a9d578270c8a8cc67bee64c5`, CI #486 RELEASE. Binary identity matched the loaded artifact. Short ordinary desktop observation (120 seconds) on the reference 46A3/Tahoe configuration showed CSB progress without new active-engine errors, retries, MMIO fallbacks, reset increments or recovery calls. Manual video, HDMI reconnect, brightness and ordinary desktop checks were reported normal. Red shutdown logo persists. These observations do not establish controlled performance improvement, sustained stability, other-machine compatibility or the CI211 root cause. No raw machine logs or personal identifiers are included.

Keep PR #50 and #51 stacked and reviewable; no merge, stable tag or release here. Preserve the qualified visual and boot configuration. E7 is isolated. No EFI changes or sustained GPU workloads.

## First work package: contracts before behavior

- Historical incident: see [paired-event audit](E6-CODACY-CSB-AUDIT.md). The previous accepted event and rejected same-identity/no-new-queue event are already represented by a reduced CPU regression in tests/tgl_csb.cpp. That regression demonstrates the software rejection, not the native cause. Retain the rejection and sticky error until retirement semantics are proven.
- Intake: kern_tgl_csb.hpp classifies immutable raw identities including submission counters. Existing State flags rely on native serialization; they are not cross-CPU locks. Establish owner, generation, active/pending bank and handler effects before changing admission or resetting any state.
- Submission: requireSubmitOwnership in kern_xe.cpp is checked at multiple native callback boundaries. Do not remove checks, infer ownership from IDs alone or cache an unretained native pointer. Revalidate after a callback that may invalidate the generation.
- History: kern_tgl_submit_history.hpp provides bounded nonblocking receipts with per-slot acquire/release gates; missing/busy slots and partial reads are unknown. The record is not atomic hardware or ownership proof. Freeze/publication and caller serialization need explicit review before any new consumer.
- Memory: kern_tgl_submit_capture.hpp follows retained native work only via bounded no-fault read/copy callbacks and compares selected pointers/descriptor after capture. Stable is a limited identity observation, not a guarantee that every copied page was resident or that arbitrary future access is safe. Inspect ownership/lifetime, partial page masks, wrap, overflow, aliasing and PPGTT/GGTT qualification independently. kern_xelp_queue_memory.hpp accepts one specific probe shape, not a general command decoder or allocator.
- Recovery: preserve native recovery and first-error policy; do not fabricate completions or discard unexplained events. Require evidence of the native state transition before proposing reset/replay.
- Tests: reproduce each concrete defect with the existing focused host test harness first; use deterministic fixtures for callback invalidation and read/copy failures, independent memory-range oracles where applicable, ASan/UBSan and relevant TSan tests. Exact-source GitHub DEBUG/RELEASE and GitLab gates must pass. CI cannot prove GPU hardware behavior or native cross-CPU ownership.

## Exit gates

1. Document evidence and remaining unknowns for native active/pending/retirement ownership.
2. Add reproducible regression coverage for each identified defect; change only verified behavior.
3. Qualify memory lifetimes, range/partial-copy handling, and recovery contracts without claiming allocator changes or leak elimination from counters alone.
4. Pass exact-source automated gates and perform safe physical qualification only after the unresolved incident is addressed. Preserve rollback. Do not declare prolonged stability from short ordinary-use evidence.

## Remaining sequence

v1.0.12 scheduler/memory; v1.0.13 display and color continuity (exclude shutdown logo); v1.0.14 Reverse Display Handoff as the last functional work package; v1.0.15 integrated qualification; final stable release. The proposed shutdown package first maps the actual notification/native framebuffer ownership timeline and compares qualified pre-login and pre-shutdown color state, then considers selective restoration through the native driver before power loss. Never restore stale scanout addresses, blanket register snapshots, or write after loss of access. Measure timing rather than promise a one-frame transition. No shutdown implementation in this package.

This initial commit is a source audit and plan, not a runtime fix. Remaining work requires actual reproduction and native evidence.

## Tool coverage follow-up

Expand licensed host analysis to submit capture, submit history and host mapping on explicitly approved owner-push refs. Keep all existing analyzer gates and baseline unchanged. Add the staged CodeRabbit base configuration and request review; confirm actual execution. OpenSSF remains a repository-default-branch audit. Run exact-source independent GitLab QA. No runtime changes in this infrastructure batch.
