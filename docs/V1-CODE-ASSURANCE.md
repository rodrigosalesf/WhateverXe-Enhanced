# v1.0.10 — code assurance and evidence integrity

## Scope and findings
Audited the consolidated commit cac1d967fc63db625edeb5ffd9c8163f49d2dde6, the previous PR and workflow results, the diagnostic parser, test runner, host analysis configuration and v1 evidence notes. This is a targeted review, not an exhaustive proof of the 585-file repository. Existing driver/MMIO/EFI and hardware admission policies remain unchanged.

1. Ambiguous XML and binary plist keys were accepted by the standard decoder (later values overwrite earlier ones). The shared bounded parser now uses the documented dict_type hook to reject duplicate/non-string keys before insertion. Existing depth, size, entity and cycle guards remain. Equal keys in separate dictionaries are allowed. Known registry callers use isinstance and retain dict semantics.
2. Host test stages used unbounded subprocess.run. Add a 300-second direct-child timeout, record stage failure code 124 and never run subsequent stages. Python subprocess.run terminates the direct child on timeout; this is not a process-tree sandbox and does not guarantee termination of detached descendants. The regression uses a short real sleeping subprocess and checks no later stage runs.
3. Cppcheck default return code is zero even when findings exist. Enforce --error-exitcode=1 for the selected existing units plus the new video fixture, retain XML evidence and expose results in the CI log. No new suppressions. Clang-Tidy retains its warnings-as-errors policy. Compile all tools/tests Python sources, reject repeated dictionary literals with Ruff F601/F602, and explicitly require the runner contract and video fixture both with and without NDEBUG. Existing required tests remain.
4. Review historical evidence: replace unsupported local test/timing claims in the v1 documents with linked CI receipts and explicit limitations. PR #41 zero-cycle and #42 history correction had CI regressions, not independently retained local proof. No unverified benchmark may be used as release evidence.

## Actual local observations
Using Python 3.13.5, isolated standard-library tests demonstrated XML and binary duplicate keys overwriting the first value with the default dict type, rejected them with the strict dict insertion hook, and accepted normal nested XML/binary data. A separate isolated subprocess test confirmed the previous unbounded call completes normally after sleeping, while the new timeout path returns 124 and a normal failing subprocess preserves its exit status. These were isolated mechanism checks, not the complete repository suite; actual production integration regressions are required in both CI systems. No GPU benchmark was performed.

## Qualification
GitHub macOS native build plus sanitizer tests and packaged artifact audit; independent GitLab exact-source Linux validation; Codacy, CodeQL, Clang-Tidy, Cppcheck, Ruff, GCC analyzer, ASan/UBSan, TSan, Valgrind, fuzzers, Trivy, OSV, Gitleaks and GitLab SAST where configured. PVS-Studio and OpenSSF currently opt-in; do not claim execution when skipped. Native donor replay remains conditional on authenticated required input; physical hardware validation is a separate release gate. Direct repository-wide code scanning alert endpoint is unavailable through the connector, so no claim of zero historical repository alerts. CI success is not proof of bug-free kernel code.

## References
- https://docs.python.org/3/library/plistlib.html
- https://docs.python.org/3/library/subprocess.html
- https://cppcheck.sourceforge.io/devinfo/doxyoutput/cmdlineparser_8cpp_source.html
- Scite search (metadata/abstract level): [Thorough static analysis of device drivers](https://doi.org/10.1145/1217935.1217943), [Evaluating Fuzz Testing](https://doi.org/10.1145/3243734.3243804). These support complementary analysis and empirical validation as general methodology, not proof of the Apple donor or a defect-free driver.
