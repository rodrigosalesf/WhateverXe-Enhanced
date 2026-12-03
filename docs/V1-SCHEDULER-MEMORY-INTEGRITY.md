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

## CI211 incident evidence and native ownership gate — 2026-12-03

Baseline CI500 / source `8fd3d8f3e7b57f18ee8b33b041343e42db4e3646`. Historical source: [CI211 incident audit](E6-CODACY-CSB-AUDIT.md).

| Question | Evidence | Remaining requirement |
|---|---|---|
| Immediate rejection | Historical head 10, tail 11, HWSP and indexed MMIO agree; previous raw 0x0004000500040001, rejected raw 0x0004000000040000. Existing classification and extracted handler dispatch reject the second event. | Do not conflate classifier rejection with hardware root cause. |
| Active/pending banks | The wrapper checks the active bank and second item for ElementSwitch; its original native validators still run. | Obtain exact incident bank ownership and generation, both context identities and retirement state; non-null is not proof of lifetime. |
| Cross-CPU serialization | State guards stop serialized reentry and preserve the first error. | Prove the native lock/ownership contract over interrupt, submit and reset callers independently. |
| Memory and recovery | Existing bounded diagnostic reads and native reset/resume contract have host regressions. | Establish retained-object lifetime and native quiescence before changing reset or replay. |

The integration fixture now extracts the actual native handler selection and admission fragments, checks the historical pair at all twelve ring positions, and requires a sticky rejection without a second dispatch, poisoning of the rejected entry or additional tail reads. A changed default handler is intentionally rejected by the test. Compile checks remain active under NDEBUG. These are host tests, not native hardware execution. No new kernel policy, reset, completion or queue retirement; the original incident root cause is unresolved. CI must verify the new fixture.

## Remaining sequence

v1.0.12 scheduler/memory; v1.0.13 display and color continuity; v1.0.14 Reverse Display Handoff (last functional package); v1.0.15 integrated qualification; final stable release. Shutdown color restoration requires native ownership, valid power state, selective restoration and measured timing. No stale scanout references, blanket register snapshots or writes after loss of access.

## Quality gates

Use licensed PVS host analysis on explicitly authorized owner-push refs, with exact reviewed baseline and credential restrictions. Confirm actual analyzer and review execution. OpenSSF Scorecard audits the repository default branch. GitLab validates the exact GitHub source revision.
