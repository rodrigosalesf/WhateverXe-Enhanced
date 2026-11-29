# E5-Q — Practical hardware qualification

Status: proposed protocol, no hardware qualification claimed. Base release: v0.8.6-enhanced-e5, commit c59720b8da72503bae3a71809870cc68e8f78c37. Initial target: Acer Aspire A515-57, Intel 8086:46a3, macOS Tahoe; record exact OS and Graphics version. Qualify other configurations separately. E6 remains separate and PR #27 remains E7.

## Execution rules
Run one complete group at a time, one consolidated report per group. Automate observations wherever possible; ask the operator only for physical actions or observations that cannot be inferred. Save state across boots. Do not modify EFI, security settings, or automatically reboot; keep a working fallback. If there is a crash, output mismatch, unknown source identity or regression, stop the affected group and investigate before continuing. Repetitions are pragmatic initial acceptance targets, not statistical guarantees. Increase coverage where evidence is inconclusive. Do not report an unobserved capability as passing.

| Group | Initial protocol | Gate |
| --- | --- | --- |
| E5-Q1 | Baseline then 2 normal restarts and 2 cold starts, distinct boots, loaded RELEASE kext UUID match, 25 verified compute and render iterations each, panic-report observation and user confirmation | All 5 observations pass; no observed unexpected restart, black screen, hang or panic indicator; unavailable data inconclusive |
| E5-Q2 | Internal display, brightness, native and alternate resolutions, HDMI picture and dual displays | No regression in supported display modes; external audio and wake recovery deferred to E7 |
| E5-Q3 | 10,000 compute and 10,000 render iterations in batches respecting probe limits; advanced texture/mipmap/coherence tests | Verified outputs, no timeout or failure |
| E5-Q4 | Bounded resource allocation/release, memory pressure, CPU/GPU coherence and counter observations | No corruption or demonstrated leak; unsupported counters explicitly unknown |
| E5-Q5 | Controlled idle/load frequency, temperature, power/RC6/ForceWake evidence and display off/on | No demonstrated unsafe behavior or regression; unavailable metrics explicitly unknown; sleep/wake limitations recorded |
| E5-Q6 | 30 minutes bounded graphics workload and 60 minutes representative normal use | No observed graphics hangs or output errors; stop on faults |
| E5-Q7 | Verify release checksum, installation and bootable rollback, scoped review and compatibility documentation | Reproducible deployment and recovery; no unresolved release-blocking regression in the stated scope |

## Q1 operational procedure
Use the published RELEASE kext, matching Graphics package and a recovery EFI. Establish a baseline, restart twice, then shut down and power on twice. Wait 15 seconds powered off for each cold-start observation; the operator confirms the kind of transition. On each new login, collect read-only observations and a short verified Metal workload. Boot time prevents counting the same boot twice. Scan accessible DiagnosticReports for recent panic-named files without collecting raw contents; absence of visible reports is not proof of absence. Verify the loaded kext UUID against the published binary, not merely the version string. A single target PCI graphics device and matching Intel Metal workload are required for this initial configuration. Record exact OS build, results and errors in one redacted JSON report; never share serials or raw logs. Do not change the installed stack during a group.

## Classification
Passing all groups supports a scoped stable candidate for the exact tested configuration only. Review failures and limitations before publishing a stable classification. HDMI audio and external display wake recovery are explicitly out of the E5 stability claim; general sleep support is not claimed without separate evidence. No new Metal 3 claim.
