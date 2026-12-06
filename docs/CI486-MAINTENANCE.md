# CI486 consolidation and maintenance policy

Adopted 2026-12-06 by the project owner. The goal is a useful, reliable release for the reference Acer, not zero stylistic diagnostics or continuous feature development.

## Scope and source identity

- Immutable reference: `base/ci486` at `4c030384eca27280a9d578270c8a8cc67bee64c5`.
- Integrated candidate: `dev/ci486-integrated`, [draft PR #63](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/63).
- Test-only review: `review/ci486-cxx-quality`, [PR #67](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/67).
- PR #66 is a historical analysis reference only; never merge it. Keep the reference and a known-working EFI/artifact as rollback.
- Freeze features and experimental branches (including Metal 3). Do not merge unrelated historical development, rewrite history, change the default branch, or publish unqualified builds.

## Acceptance policy

Correct demonstrated functional defects, security issues, regression-test failures, and materially justified reliability problems. A finding is not a defect solely because a linter labels it major or critical. Record evidence, scope, reachability, and a regression test where practicable. Do not mechanically replace fixed-array reference contracts, kernel headers, donor ABI symbols, MMIO access patterns, or synchronization. Retain existing analyzers and gates; no blanket suppressions, fabricated coverage, or security/credential changes. Review inherited findings and record justified exceptions; do not require a zero raw DeepSource count as a substitute for engineering evidence. An unresolved actionable finding blocks qualification; an unavailable required check remains unverified, not passed.

## Consolidation checklist

- [ ] PR #67: complete CPU suite, macOS builds and packaged audit on exact head, review its complete diff and investigate material findings. Prior CI #690 reported 262 passes and one test_runner_contract failure; the new shared Python helper must be registered without weakening inventory coverage. Revalidate.
- [ ] Integrate only reviewed changes into the development branch; do not merge to main or the immutable reference as part of review.
- [ ] Qualify the integrated candidate with CI, Engineering Quality (including licensed PVS and CodeQL), Sonar CFamily (existing gate >=80% new-code coverage), Qodana, DeepSource review, and CodeRabbit where available. Record actual skipped tests and coverage limitations. Do not treat the review branch's coverage-only Sonar run as CFamily approval.
- [ ] Synchronize the reviewed source with GitLab; run its existing pipeline and record matching source identity and results.
- [ ] Verify the candidate artifact checksum/UUID and loaded kext on the reference Acer Aspire A515-57, i5-12450H, PCI 8086:46a3, macOS Tahoe 26.7.3 (25G342). Preserve known-good EFI and rollback. A short physical smoke test (~3 min) should cover startup, internal display/brightness, UI transparency/scrolling, video and ordinary responsiveness; no new HDMI testing is required by this scope. Stop on any regression. This is a smoke test, not proof of prolonged stability.
- [ ] Publish accurate release notes, exact build/source identity, tested configuration, limitations, installation and rollback instructions. Only publish a release after the evidence above has been reviewed. Scope any stability claim to validated hardware and workload; keep a release candidate label if evidence is insufficient.
- [ ] Transition to maintenance: issue-driven defect fixes and compatibility updates, not recurring speculative refactors or feature batches.

## Known limitations and evidence boundaries

The CI486 reference was selected for its observed usability on the owner's Acer. That observation is not independent qualification of every later build. Historical Metal 2 and visual-quality results, HDMI picture and prior sleep/wake observations must not be extrapolated to this exact candidate. Metal 3 is not qualified; additional hardware/OS configurations, HDMI audio, prolonged GPU stress, full power-management behavior, and unresolved prior CSB panics are not certified by the host tests. Keep previous historical evidence and upstream compatibility separate. No new feature or hardware support claims.

## Current defect triage

- D01: fixed-array reference compile regression in `tests/display13_color.cpp` corrected by 37eba0f; full CI confirmation pending.
- D02: bounded native donor loading in two host fixtures added in b9757e8; the existing runner validates the donor hash. The loader does not authenticate arbitrary direct executable inputs; only qualified donor input is supported. Native replay coverage depends on donor availability.
- D03: shared helper registration omitted, identified in CI #690; restore explicit inventory registration and rerun.
- Conditional risks in Compat manager validity, external memory span, DSB initialization serialization and legacy donor structures: investigate caller/ABI evidence before changing production; not established defects in normal operation.

## Maintenance rule

No new functionality until a concrete user need, primary technical evidence, bounded implementation and measurable validation justify it. Avoid indefinite quality-gate chasing. Prefer a small reproducible fix and one focused review over repeated experimental releases. Revisit release or maintenance policy only when new evidence warrants it.
