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
