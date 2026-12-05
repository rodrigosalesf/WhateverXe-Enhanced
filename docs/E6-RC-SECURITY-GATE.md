# E6 RC security and stability gate

Owner requirement (2026-12-04): Block 2 is blocked until the outstanding security
and independent review gates are resolved. Do not count a skipped or unavailable
check as an approval. A green Actions workflow is not all external check runs.

At integrated revision 2fb6a5e5fe9049bccde362396a287013eca0edbe, CI587, Engineering Quality412 and
GitLab 3156059883 succeeded; Codacy check 145472819528 requires action, reporting
21 new issues: 5 critical, 2 high, 13 medium, 1 minor. CodeRabbit skipped draft
review; PVS-Studio did not admit this branch; Scorecard did not run on the
candidate. Treat these as open gates, not automatic vulnerabilities or approvals.

Before requesting physical qualification:
- Verify exact final source SHA, all required build/test/package/security gates
  in GitHub and GitLab, including actual tool results, omissions and artifacts.
- PVS-Studio: owner-only trusted push or explicit dispatch, enabled repository
  variable and valid encrypted license secrets. No pull_request secret exposure,
  no credential disclosure, no blanket baseline additions. Cover the existing
  focused host fixtures plus the new RPS, GGTT, panel and scanout fixtures.
  Host fixtures do not represent full kernel binary analysis.
- Codacy: inspect each current finding, fix demonstrated defects, and document
  specific independently justified false positives or accepted use with evidence.
  Do not lower the zero-new-issues gate, suppress categories, or mark all alerts
  ignored. Require a successful current check after adjudication.
- CodeRabbit: allow draft reviews on staged bases. Request a review and address
  actionable findings; record the review commit and disposition. Never accept
  an AI suggestion without checking the actual driver contract.
- OpenSSF Scorecard: repository-level default-branch assessment, separate from
  exact candidate analysis. Obtain current report, review actionable risks;
  do not force main changes or misrepresent a skipped candidate job as success.
- Maintain existing rollback, no new installation, no publication until
  the required evidence has been obtained and the owner can qualify the RC.

No security-tool finding is a license for speculative GPU changes. No secrets
or private reports are to be published. If a provider or credential is
unavailable, record the blocker and keep Block 2 closed.

## First remediation after licensed PVS execution

Engineering Quality 413, trusted push, job 145479169228: 32 findings, 8 already-reviewed CSB marks and 24 new (4 errors and 20 warnings). The eight existing marks and baseline remain unchanged. Do not add blanket suppressions.

- V522 x2: the existing Type-C branch had an earlier null guard, but the final predicate dereferenced the optional TC object conditionally. Copy the already-qualified ownership/clock fields in the guarded branch; preserve Combo and TC buffer/clock tests exactly.
- V595: capture TC pointer presence before the optional linear-plan call; retain the defensive check and the original failure-status precedence.
- V1071: reject unavailable transcoder word before any write, despite prior snapshot admission.
- V730: initialize all clock table Entry fields without changing the constant table.
- V560 x2: remove duplicate nonzero dimensions after the earlier immutable snapshot dimension check; do not remove that first gate.
- V560 x16: table-driven scanout fixture, identical twelve coordinates, independent return and output checks, fresh dirty output per case. Isolated copy of the exact helper passed clang++ ASan/UBSan both normal and NDEBUG; a mutant leaving output dirty was rejected (exit 134). This is not a full checkout test.
- V569: make the UINT64_MAX callback return type explicit; preserve the exact sentinel.
- Add a no-TC certificate fixture checking rejection and no writes, including malformed snapshot status precedence. Existing full CPU suite remains mandatory. Full local checkout blocked by DNS.

The PVS warning dispositions above are proposed source fixes pending a new licensed report, not verified resolution. The Codacy check is still action_required: a read-only exact-head check-annotation job uses only the GitHub job token and never executes PR content. It fails if the external report is unavailable, incomplete or non-successful. No external Codacy credential or changes to its rules. CodeRabbit review remains pending. A separate owner-only Scorecard CLI job assesses the default branch (v5.2.1, matching the existing pinned action's analyzer generation), records the exact default-branch SHA, does not push to main, and requires review of the resulting checks. Execution is pending; a Scorecard report is not a certification or a candidate binary scan.
