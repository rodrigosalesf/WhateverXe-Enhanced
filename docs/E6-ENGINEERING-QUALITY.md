# E6 independent quality checks

The engineering-quality workflow supplements the existing macOS CI; neither host analysis nor timing is proof of hardware behavior. CodeQL uses build-free C++/Python extraction; native kernel builds and donor replays remain separate. Clang-Tidy and Cppcheck report a focused host baseline (review diagnostics; no blanket warning suppression). Actionlint checks all workflows, Zizmor audits offline, Scorecard retains a local report without publishing to its service. Google Benchmark reports repeated CPU-only classifier/recorder timings, not GPU FPS. TSan exercises independent classification plus externally serialized recorder access; it cannot establish native IRQ locking. Do not weaken the sanitizer gate to conceal runtime or code failures.

PVS-Studio is intentionally opt-in. Obtain an eligible license from https://pvs-studio.com/en/order/open-source-license/ and add repository Actions secrets PVS_STUDIO_USER and PVS_STUDIO_KEY plus the repository variable WEX_ENABLE_PVS=true. Do not commit credentials. Manually dispatch on the trusted E6 branch after the workflow is available to dispatch; no secret use on PRs. The vendor package follows its signed package repository; record version before comparing baselines. Existing GitHub Apps are not silently reconfigured; verify their check runs separately.

GitLab #4 found 234 passes and 16 failures with 78 native-input omissions. Eleven Darwin-only host scripts now explicitly require macOS; they remain selected and executed on macOS, and required missing tests still fail. Three mutation tests recognize SIGABRT and assertion diagnostics across platforms; DBUF fixture includes its own standard headers; backlight fixture frees quarantined mock allocations after checking logical reference ownership. No production kernel changes in this QA batch. No release or merge until existing E6 gates pass.

## Engineering follow-up — 30 Nov 2026

Initial engineering run 46481105373 passed CodeQL C++/Python, CPU benchmark, TSan and Actionlint. Clang-Tidy reported widening of the retry-delay multiplication and a side-effectful posting-read assertion in the CSB fixture. Both were corrected without changing the production scheduler. Every selected translation unit is now analyzed even if an earlier one fails; Cppcheck executes independently and retains XML results. Zizmor reported ten unpinned action references in the original CI; the existing action major versions and Lilu release are now pinned to their resolved commits. Scorecard v2.4.3 explicitly rejects non-default branches, so the job runs only on the default branch; E6 remains unmerged and no Scorecard pass is claimed for it. GitLab #5 passed all 239 executed host tests, with 89 explicit prerequisite skips. Additional queue-memory negative cases check high address words and transactional failure with matching aliases. These are host regression checks, not a fix for native CSB rejection or proof of allocator ownership. Code scanning alert details and Codacy findings require separate access; no claim of zero findings.

Engineering run 46482586868 confirmed Zizmor and Actionlint pass after pinning, along with CodeQL, CPU benchmark and TSan. Cppcheck ran independently. The remaining Clang-Tidy diagnostics were two pointer-offset widening warnings in queue-memory tests, two side-effectful RPS test assertions and one intentional out-of-range enum cast in a recorder negative test. Offsets now use size_t before multiplication; RPS calls execute before assertions. The recorder retains both invalid fixed-underlying-type enum test inputs, with a narrowly scoped NOLINT only on each intentional cast. No analyzer rule is globally disabled and no production code is changed. Final verification requires the new runs.


### Ubuntu 24.04 / Clang 18 qualification
GitLab 3134312664: 13/15 jobs passed, mandatory host tests 11/11; full host 222 passed, 17 failed. Fourteen scripts used Darwin -arch x86_64; select -m64 on Linux, preserve Darwin flags. Explicit initializer_list include for bootstrap AUX. Native patch fixtures leave readable prefix bytes for UBSan indirect-call checks, preserve patch bytes and assertions, use RW then RX in GT URB fixtures. Existing ASan failure in xelp_combo_clock_guard exposes opaque controller read before identity validation; move the already-required controller identity check before recursion and field reads, add invalid-pointer cases. No new admitted controller or hardware claim. CI pending. Linux header CVEs are a separate infrastructure blocker, not waived.


### Packaged artifact audit
CI280/281 and engineering quality 13/14 passed on e7dbe3a. New independent read-only Linux audit downloads the exact macOS DEBUG/RELEASE archive artifact after successful build, verifies SHA256SUMS and bounded safe ZIP extraction, and retains Trivy findings, CycloneDX SBOM and package inventory. No artifacts are executed. Trivy recognizes supported dependency/configuration formats, not all Mach-O/kernel code or donor blobs; an empty report is not a general product security guarantee. Existing macOS build and release conditions remain unchanged; the E6 draft PR remains open. GitLab runner VEX reconciliation is separate from this product scan.

## v1.0.12 quality coverage

Explicit owner-only licensed PVS push refs now include v1/frame-pacing and v1/scheduler-memory-integrity in addition to v1/code-assurance. Retain repository, actor, triggering actor, opt-in variable and event restrictions; no license in pull_request jobs. The focused analysis includes the existing four units plus submit capture, submit history and startup GGTT mapping tests. The existing strict PVS baseline is unchanged: new findings must be investigated, not suppressed. Verify actual push job conclusion separately from PR quality checks. CodeRabbit configuration lists the staged base branches. Confirm the review service has actually executed for the relevant revision. Scorecard v2.4.3 remains default-branch-only, not a candidate check. GitLab must independently pin the exact source SHA. No claimed pass until each job actually runs.

## Supplemental browser qualification and review method

Grimoire's Tome is a prompt/skill reference, not a native driver analyzer.
Apply its review-oriented concepts through AGENTS.md alongside CodeFarm,
without treating an assistant role as an independently executed external model.
No external prompt installation, third-party code submission or agent credential access.

Playwright smoke runs independently in the engineering-quality matrix
(Chromium, Firefox, WebKit). The fixture is offline and synthetic: checks canvas
readback colors, eight requestAnimationFrame callbacks with a known final
transform, scroll position and page errors. It does not measure FPS, GPU
submission, hardware decoding or Safari compatibility. Browser version, headed
mode and executable override are reported. No homepage source is present in
this branch or main; this is not homepage coverage. No change to kernel,
required host tests, EFI or the i915 experimental roadmap.

Local installation in an isolated Python environment:

```sh
python3 -m venv .browser-venv
.browser-venv/bin/python -m pip install --only-binary=:all: --no-deps -r requirements-browser.txt
.browser-venv/bin/python -m pip check
.browser-venv/bin/python -m playwright install chromium
.browser-venv/bin/python tools/ci/browser_smoke.py --browser chromium
```

For future explicitly authorized physical qualification, use --headed and
record the actual OS, browser, GPU, kext identity and matched workload.
The smoke test is not a performance comparison. Use existing native diagnostics
for GPU-specific evidence. Browser dependencies are pinned by version, not
hash-locked; update and review independently of kernel dependencies.

Local verification: Playwright 1.57.0, system Chromium 144.0.7559.96 with
explicit executable override, Python 3.13.5. Changing red to green in the
fixture was rejected with Canvas pixel mismatch (exit 1). Unmodified fixture
passed normal and -O invocations. Tested source blob
ef7264e4aa734790bab2594f994738cf8239a4b4. Bundled browser download unavailable
locally (DNS); Firefox/WebKit and bundled Chromium require actual CI results.
GitLab independently validates the exact source through existing host/security
jobs; browser matrix initially GitHub-only, no new unaudited GitLab image.
References: https://playwright.dev/python/docs/ci and
https://github.com/MindGoblinStudios/grim-tome.
