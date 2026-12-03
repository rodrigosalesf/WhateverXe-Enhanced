# v1.0.12 — Scheduler and memory integrity

## Scope and requirements

Binding baseline: PR #51 source `4c030384eca27280a9d578270c8a8cc67bee64c5`, CI #486. Preserve the existing visual and boot configuration. E7 remains separate. No EFI changes, sustained GPU workloads or stable release until the qualification gates are met.

- Require evidence of native ownership, generation, active/pending bank and retirement semantics before changing CSB admission or reset policy. Existing serialization is not evidence of a cross-CPU lock.
- Preserve first-error handling, ownership revalidation across native callbacks, and retained-object lifetime requirements. Do not infer ownership from context IDs alone or cache unretained native pointers.
- Treat missing, partial or busy diagnostic receipts as unknown, not proof of atomic state or valid hardware ownership.
- Validate memory ranges, partial copies, wrap, overflow, aliasing, GGTT/PPGTT and native lifetime contracts independently. Do not infer allocation ownership or leak elimination from diagnostics alone.
- Preserve native recovery behavior; no fabricated completion, unsupported reset/replay or discard of unexplained events.
- Require focused regression coverage for verified defects, applicable ASan/UBSan and TSan checks, exact-source GitHub DEBUG/RELEASE and independent GitLab QA. Host analysis does not establish physical GPU correctness.

## Exit gates

1. Establish evidence and remaining unknowns for native active/pending/retirement ownership.
2. Add reproducible regressions for identified defects; change only verified behavior.
3. Qualify memory and recovery contracts.
4. Pass exact-source automated gates and safe physical qualification after the unresolved scheduler incident is addressed. Preserve rollback; short observation does not certify sustained stability.

## Remaining sequence

v1.0.12 scheduler/memory; v1.0.13 display and color continuity; v1.0.14 Reverse Display Handoff (last functional package); v1.0.15 integrated qualification; final stable release. Shutdown color restoration requires native ownership, valid power state, selective restoration and measured timing. No stale scanout references, blanket register snapshots or writes after loss of access.

## Quality gates

Use licensed PVS host analysis on explicitly authorized owner-push refs, with exact reviewed baseline and credential restrictions. Confirm actual analyzer and review execution. OpenSSF Scorecard audits the repository default branch. GitLab validates the exact GitHub source revision.
