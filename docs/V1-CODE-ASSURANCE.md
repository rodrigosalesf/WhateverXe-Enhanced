# v1.0.10 — code assurance requirements

- Reject ambiguous XML/binary plist dictionary keys and preserve input bounds.
- Host test stages must admit only checkout fixtures, a qualified compiler with fixed flags, and the executable created by the current successful compilation. Do not accept arbitrary command strings or shell evaluation.
- Enforce bounded stage duration and output; terminate the stage process group on failure or timeout. On timeout or cooperative cancellation, send registered scripts SIGTERM with a bounded grace interval before forced group cleanup, so an active nested checked launch can terminate its own group. Propagate SIGINT/SIGTERM from the main runner to workers. Arbitrarily detached/uncooperative sessions, forced termination of the supervisor, and deeper nesting are outside this verified contract. Record timeout as failure and do not execute subsequent stages. Test cleanup with a synchronized descendant holding an OS file lock for its lifetime; the negative control must detect a surviving descendant when group cleanup is disabled. Fixture cleanup is cooperative and bounded; it must not signal a possibly reused PID. On Darwin, a denied group signal is accepted only for an unreaped leader after successful SIGTERM or observed exit, and a process-table check showing no live group members; initial denials to an unobserved leader, live groups and failed inspections remain errors. Preserve timeout/cancellation status and show the stage log when regression assertions fail.
- Separate pipe reading, combined output accounting, bounded process waiting and launch lifecycle. Preserve binary stdout/stderr, the shared byte budget, cancellation before launch, and signal handler restoration even on exceptions. Keep these contracts under executable host regression tests.
- Keep the test inventory exact, including required Debug and NDEBUG variants. Treat analyzer findings as blocking and preserve diagnostic reports. The independent static-host job verifies intentional Clang-Tidy and Cppcheck defects produce nonzero status and named diagnostics before analyzing the real translation units; it retains reports on failure.
- Require GitHub macOS build, independent exact-source Linux validation and configured security/quality checks. Explicitly identify unavailable or skipped checks. Physical validation remains separate; CI cannot prove a defect-free driver.
- Preserve callback-boundary state checks even when a static analyzer treats state as invariant across callbacks. Require an isolated host mutation regression for these checks; never equate a successful report-generation job with zero diagnostics.
- PVS-Studio V547/V560 reviews must be limited to individual diagnosed lines, with a corresponding executable regression or explicit non-mutation invariant. Preserve a complete report including false-alarm markers and fail on unclassified diagnostics; do not disable rules or directories globally.
- Compare the complete PVS report and source annotations with a reviewed, versioned baseline using path, severity, rule, message and surrounding source context. Reject new or stale entries, duplicate baseline JSON keys, nonlocal suppression directives in audited C/C++ sources and unrecognized report formats; do not regenerate the baseline automatically. The baseline lists the eight previously reviewed scheduler diagnostics; the test refactor must independently pass licensed analysis.
- Restrict licensed PVS runs to the repository owner, explicit branches and the existing opt-in variable; never execute the licensed job on pull requests. Actor checks are defense in depth only: repository administrators must separately protect workflow modification and migrate the PVS credentials to a restricted GitHub environment. Until those controls are independently verified, credential isolation is not certified. License expiry remains a separate operational requirement.
- Stop qualification immediately on cooperative cancellation; propagate cancellation through recoverable query handlers and report signal-derived exit status at the CLI boundary. Do not publish a completed report or start later stages after cancellation.
- Require Python 3.13+ for qualified macOS diagnostics and host tests; Linux requires POSIX waitid/WNOWAIT. Keep physical qualification and licensed analysis prerequisites explicit.
- Use the bounded launcher for the fixed Darwin process-table inspection; inspection failure or malformed/empty output must not authorize a denied group signal, and inspection cleanup must not recurse. Real child exit tests must verify the unreaped status and final result through the qualified launcher.
- Keep existing driver, EFI, and hardware admission behavior unchanged.

## References
- https://docs.python.org/3/library/plistlib.html
- https://docs.python.org/3/library/subprocess.html
- https://cppcheck.sourceforge.io/devinfo/doxyoutput/cmdlineparser_8cpp_source.html
- https://pvs-studio.com/en/docs/manual/0017/
- https://pvs-studio.com/en/docs/manual/0038/


## Qualification scope

Use configuration-matched physical validation separately from host checks. Preserve the previously tested driver behavior while reviewing host-only changes. Measure repeatable frame pacing and latency before making performance claims; retain sleep/resume as regression coverage. No Metal 3 capability claims or experimental backend activation.
