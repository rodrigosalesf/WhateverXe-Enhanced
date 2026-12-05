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

## Second remediation: exact Codacy and CodeRabbit reports

Licensed PVS run 415 reported nine findings (eight previously reviewed CSB marks and one V569 on the test's all-ones PTE callback). Thus 23/24 new findings disappeared. The 64-bit sentinel is now expressed as a typed numeric limit and checked at compile time and runtime; no baseline additions. Codacy annotation collector on run 416 retrieved 21/21 findings: six dynamic subprocess findings in shutdown/provenance fixtures, eleven in the merge-preview utility, two counter comparison warnings and two fixture memory-copy warnings. Use the existing bounded checked launch primitive and fixed validated Git SHA operation contract, private fixture binary with a bounded integer case, actual in-process CLI entrypoint for the provenance tests, independent numeric expected counts, and explicit source/caller capacity contract for the test copy. The Git preview still assumes a trusted checkout/configuration, not an untrusted repository sandbox.

CodeRabbit reviewed 0329701 and reported four comments: close obsolete shutdown guidance, preserve non-enable PWM bits in the fixture, check production ACK gate ordering and clear stale registration metadata. Implemented all four; isolated exact deinit body RED (stale flag, exit 134) then GREEN (normal/NDEBUG ASan/UBSan, idempotent removal). No new power-off behavior; no native test claimed. Existing CPU suite remains mandatory; full clone unavailable locally (DNS). Re-run all providers; no claim that alerts are gone until actual results.

OpenSSF CLI job 145482290741 reported 4.0/10 on main 5d17a1b76b4644ecba92ea3f9372185845db8413: vulnerabilities, dangerous workflow, token permissions, binary artifacts, license, CI tests scored 10; branch protection 4; other checks reported zero or not applicable. This is default-branch repository governance evidence, not the candidate's GPU safety. Do not fabricate contributors, reviewer approvals, release signatures or an external certification. Add a security policy to the integrated candidate and reassess repository-level checks after authorized final publication. Default branch remains untouched; branch rules, genuine independent review and signed/provenance release require corresponding owner/release configuration. The current default branch lacks the integrated tests and security workflows.

## Exact candidate gate result — CI591

Source `3b7ae306b26ca377e66b0bef752ff334728ad654`: [CI591](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/47460493311) passed host tests, DEBUG/RELEASE, Clang analysis and packaged artifact integrity/security audit; draft release skipped intentionally. [Engineering Quality 419](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/47460488718) and [420](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/47460493374) succeeded. Licensed PVS job 145484669570 reported 8 actual / 8 previously reviewed, zero new; no new baseline suppressions. Codacy check 145485229485 succeeded; exact-head annotation collector 145484661319 succeeded. CodeRabbit check 145484932346 completed successfully with zero check annotations; four earlier actionable findings were addressed as documented above (review completion is not human approval). [GitLab 3156129322](https://gitlab.com/whateverxe-enhanced/whateverxe-enhanced/-/pipelines/3156129322) succeeded, 16/16 jobs. PVS on untrusted PR and native default-branch-only Scorecard jobs were intentionally skipped; actual trusted push PVS and separate default-branch Scorecard jobs succeeded. Scorecard remains 4.0/10 on the earlier main SHA, not an exact candidate security certification. No claim of zero vulnerabilities. Block 2 initial physical evidence and release limitations: [CI591 qualification](E6-CI591-QUALIFICATION.md).
