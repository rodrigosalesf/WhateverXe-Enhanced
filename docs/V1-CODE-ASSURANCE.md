# v1.0.10 — code assurance requirements

- Reject ambiguous XML/binary plist dictionary keys and preserve input bounds.
- Host test stages must admit only checkout fixtures, a qualified compiler with fixed flags, and the executable created by the current successful compilation. Do not accept arbitrary command strings or shell evaluation.
- Enforce bounded stage duration and output; terminate the stage process group on failure or timeout. On timeout or cooperative cancellation, send registered scripts SIGTERM with a bounded grace interval before forced group cleanup, so an active nested checked launch can terminate its own group. Propagate SIGINT/SIGTERM from the main runner to workers. Arbitrarily detached/uncooperative sessions, forced termination of the supervisor, and deeper nesting are outside this verified contract. Record timeout as failure and do not execute subsequent stages. Test cleanup with a synchronized descendant holding an OS file lock for its lifetime; the negative control must detect a surviving descendant when group cleanup is disabled. Fixture cleanup is cooperative and bounded; it must not signal a possibly reused PID. On Darwin, a denied final group signal is accepted only after successful SIGTERM to an unreaped group leader and a process-table check showing no live group members; initial denials, live groups and failed inspections remain errors. Preserve timeout/cancellation status and show the stage log when regression assertions fail.
- Separate pipe reading, combined output accounting, bounded process waiting and launch lifecycle. Preserve binary stdout/stderr, the shared byte budget, cancellation before launch, and signal handler restoration even on exceptions. Keep these contracts under executable host regression tests.
- Keep the test inventory exact, including required Debug and NDEBUG variants. Treat analyzer findings as blocking and preserve diagnostic reports. The independent static-host job verifies intentional Clang-Tidy and Cppcheck defects produce nonzero status and named diagnostics before analyzing the real translation units; it retains reports on failure.
- Require GitHub macOS build, independent exact-source Linux validation and configured security/quality checks. Explicitly identify unavailable or skipped checks. Physical validation remains separate; CI cannot prove a defect-free driver.
- Preserve callback-boundary state checks even when a static analyzer treats state as invariant across callbacks. Require an isolated host mutation regression for these checks; never equate a successful report-generation job with zero diagnostics.
- PVS-Studio V547/V560 reviews must be limited to individual diagnosed lines, with a corresponding executable regression or explicit non-mutation invariant. Preserve a complete report including false-alarm markers and fail on unclassified diagnostics; do not disable rules or directories globally.
- Compare the complete PVS report and source annotations with a reviewed, versioned baseline using path, severity, rule, message and surrounding source context. Reject new or stale entries, duplicate baseline JSON keys, nonlocal suppression directives in audited C/C++ sources and unrecognized report formats; do not regenerate the baseline automatically. The baseline lists the eight previously reviewed scheduler diagnostics; the test refactor must independently pass licensed analysis.
- Restrict licensed PVS runs to the repository owner, explicit branches and the existing opt-in variable; never execute the licensed job on pull requests. Actor checks are defense in depth only: repository administrators must separately protect workflow modification and migrate the PVS credentials to a restricted GitHub environment. Until those controls are independently verified, credential isolation is not certified. License expiry remains a separate operational requirement.
- Keep existing driver, EFI, and hardware admission behavior unchanged.

## References
- https://docs.python.org/3/library/plistlib.html
- https://docs.python.org/3/library/subprocess.html
- https://cppcheck.sourceforge.io/devinfo/doxyoutput/cmdlineparser_8cpp_source.html
- https://pvs-studio.com/en/docs/manual/0017/
- https://pvs-studio.com/en/docs/manual/0038/

## Physical reference — CI #470 (2026-12-03)

Source `03e5e3160b04aaf883d904b83e6f7cc9837df487`, RELEASE UUID `DC2402C9-EEDF-3880-AABF-0B9EA29E19B8`, Acer Aspire A515-57, Intel 8086:46a3, macOS 25G342. The tester reports improved fluidity, responsiveness and system speed, and excellent visual effects, display quality and colors. Prior telemetry recorded 37,568 consumed CSB12 events across the four active engines, with no recorded retries or fallbacks in those engines during the capture. This is a qualitative physical reference and a bounded telemetry observation, not a controlled performance benchmark or endurance result. The tester reports resolving the energy problem separately from WhateverXe; the exact remediation and post-fix power data were not supplied. Do not attribute a battery-life gain to the driver.

Keep this tested driver behavior unchanged while closing host-only review findings. The next performance cycle should first establish repeatable frame-pacing and latency measurements against this reference, then investigate demonstrated bottlenecks. No Metal 3 capability claims or experimental backend activation.

## Final review follow-up

The PVS gate rejects direct single-line disabling pragmas in audited C/C++ files, including whitespace variants; the fixture baseline is independent of the collector. This is not an exhaustive C/C++ preprocessor or PVS configuration audit. Remaining review items: cancellation at child exit and process-group identity across reap; cleanup-error reporting; administrative environment/branch protection for licensed analysis. No driver changes in this follow-up.
