# v1.0.10 — code assurance requirements

- Reject ambiguous XML/binary plist dictionary keys and preserve input bounds.
- Host test stages must admit only checkout fixtures, a qualified compiler with fixed flags, and the executable created by the current successful compilation. Do not accept arbitrary command strings or shell evaluation.
- Enforce bounded stage duration and output; terminate the stage process group on failure or timeout. On timeout or cooperative cancellation, send registered scripts SIGTERM with a bounded grace interval before forced group cleanup, so an active nested checked launch can terminate its own group. Propagate SIGINT/SIGTERM from the main runner to workers. Arbitrarily detached/uncooperative sessions, forced termination of the supervisor, and deeper nesting are outside this verified contract. Record timeout as failure and do not execute subsequent stages. Test cleanup with a synchronized descendant holding an OS file lock for its lifetime; the negative control must detect a surviving descendant when group cleanup is disabled. Fixture cleanup is cooperative and bounded; it must not signal a possibly reused PID. On Darwin, a denied final group signal is accepted only after successful SIGTERM to an unreaped group leader and a process-table check showing no live group members; initial denials, live groups and failed inspections remain errors. Preserve timeout/cancellation status and show the stage log when regression assertions fail.
- Keep the test inventory exact, including required Debug and NDEBUG variants. Treat analyzer findings as blocking and preserve diagnostic reports.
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
