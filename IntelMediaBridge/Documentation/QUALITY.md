# Software quality and build qualification

## Phase II — qualification in progress

The source adds VP9 picture preparation, AV1 reduced-still preparation, complete
frame transport and a conditional NativeVideoToolbox executor. Seven portable
CTest suites passed locally with GCC 14 ASan/UBSan (`detect_leaks=0` because this
executor uses ptrace). The native code, DriverKit targets and analyzer-setting
corrections still require a CI result for the new commit. No native decoder
output, installation or physical acceleration is claimed.

The added suites cover production VP9/AV1 state and the real bounded HAL
dispatcher. Native decoder tests only probe actual registry state and exercise
invalid input/lifecycle; they do not fabricate a successful decoder callback.
A real 1080p VP9 fixture has an independently decoded FFmpeg software reference,
which is expressly not IntelMediaBridge hardware output.

The first Phase II CI,
[48713915309](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48713915309),
failed qualification: Clang required an explicit nonzero tile-width guard in
AV1, and Xcode already forwarded analyzer-specific flags, so a nested
`-Xanalyzer` was invalid. Both were corrected in source; the findings gate was
retained. Native library and DriverKit/host/client compilation had succeeded in
that attempt. A follow-up also enforces increasing rational presentation times
for the serial native decoder. The follow-up [48714452481](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48714452481)
approved portable analysis and Release, and the Xcode Host/Driver analyzer
completed without findings. Its additional invocation gate failed because Xcode
placed flags in response files, not on the printed command line. The gate now
expands those actual response files, checks every invocation and records the
expanded arguments plus response SHA-256. Replaying the ten real commands with
their two response files passes; removing the findings option makes that replay
fail. The next [run 48714981421](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48714981421)
again passed portable and Release jobs, but its Debug SDK/analyzer step remained
in progress beyond the configured 30-minute job window; no terminal diagnosis
was available. This is not an approved Debug result. The build now limits Xcode
to two concurrent operations, prints analyzer progress and enforces a local
600-second deadline per Xcode command, killing only that command's owned process
group on expiry and failing with status 124. Production-source analysis similarly
has a failing 300-second deadline per translation unit. A step deadline leaves
time to upload failure logs. No analyzer checker or findings gate was disabled;
the cause of the stalled run must be diagnosed from its eventual log.
The bounded launcher was verified with normal completion and a timed-out parent
plus child process. A subsequent full CI is still required.

## Historical Phase I qualification (unchanged evidence)

**The software components compile and their recorded CI checks pass. The
hardware-acceleration product remains incomplete: no cooperative GPU backend,
physical VP9/AV1 decode, installed extension or end-to-end client-to-dext
execution has been demonstrated.**

This report records the results for exactly
[`9131df091f7b7fa1529b9d3840683e988faf1e43`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/9131df091f7b7fa1529b9d3840683e988faf1e43),
on `codex/intel-media-bridge-production`. The source baseline remains
`835547e1ed352aefc2eb24a508c1a39a77d8d8ea`. Results were recorded on 2026-12-11.
The evidence is [IntelMediaBridge CI run 48710157995](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48710157995).
All three jobs completed successfully. A later commit, including a documentation
update, has its own workflow identity; this report does not assign this run's
status to an untested branch head.

## Executed build and validation matrix

| Job | Actual environment and operations | Observed result | What it establishes |
| --- | --- | --- | --- |
| [Portable contracts and sanitizers, job 149731127131](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48710157995/job/149731127131) | Ubuntu 24.04; C++17 production libraries and CLI; ASan/UBSan; software contract suites; production-source analyzer; pinned import/license checks | Success | Portable behavior, tested invalid-input rejection and software negative controls under the recorded tooling. No Apple runtime or GPU execution. |
| [Darwin x86_64 Debug, job 149731126166](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48710157995/job/149731126166) | `macos-26-intel`; Xcode 26.3, build `17C529`; macOS SDK 26.2; DriverKit SDK 25.2; native C++ libraries/CLI; unsigned driver, host and authorized-client targets; native CTest; Xcode analyzer and production C++ analyzer | Build succeeded; **4/4 CTest suites passed**; both analyzers and license checks passed | Intel SDK compatibility and actual native surface allocation/lifetime behavior on the runner, plus portable contracts. Does not establish activation or dext dispatch at runtime. |
| [Darwin x86_64 Release, job 149731126639](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48710157995/job/149731126639) | Same pinned Xcode and SDKs; Release libraries/CLI; unsigned driver, host and client; native CTest; license checks and artifact packaging | Build succeeded; **4/4 CTest suites passed**; license checks passed | Release compilation and native/software contract execution. There was no separate Release analyzer run. |

The macOS runner label, SDK version and reported target OS build are different
facts. The SDK was 26.2; the intended Acer system build is the user-reported
`25G342`. CI did not observe that Acer installation.

The DriverKit, host and client Mach-O products were checked as **x86_64**.
Signing was disabled for CI. The host and client were compiled; their installation
UI, authorization decisions and a successful connection to an activated dext
were not exercised. The dext was not loaded on the runner.

## Tested contracts and evidence boundaries

The four CTest suites execute production code with explicitly limited scopes:

| Suite | Tested behavior | Excluded conclusion |
| --- | --- | --- |
| `core_contracts` | iHD-derived VP9 probability initialization and partial reset, preserved segmentation bytes, independent oracle digests, 8/10-bit prefix/sequence fixtures, VP9 superframe bounds, reference metadata, malformed/truncated inputs, AV1 OBU/sequence checks and legal trailing padding | No full VP9 or AV1 decoding, compressed-tile validation, film-grain processing, hardware command generation or physical completion |
| `hal_contracts` | Actual `Service::dispatch` entrypoint; fixed ABI record sizes/version/error replies; quotas; per-client namespaces; stale handles; flush epochs; inspection restrictions; hardware-required refusal; probability requests | The DriverKit transport and OS authorization are not replaced by this in-process test. Session state is not a GPU context. |
| `surface_contracts` | Overflow-safe linear layouts; independent geometry and CRC-32C vectors; padding exclusion and malformed views. On macOS: real IOSurface-backed NV12/P010 pools at 1080p and 4K, threshold exhaustion, external retains, read locks and surviving pool destruction | Native allocation/lifetime is not Intel tiling, a GPU address mapping, decode coherence, zero-copy, or sustained memory stability on the Acer |
| `bench_contracts` | Actual CLI failure when hardware is absent, no software fallback, byte comparison, frame-order corruption, truncation, invalid P010 low bits, malformed IVF input and content-metadata checks | Comparator fixtures are generated raw buffers. They are not decoded hardware output, and the no-backend control is not an operating decoder disabled during a hardware experiment. |

Core reference bookkeeping has an explicitly modeled prerequisite: a caller
commits metadata as if a backend had successfully completed a frame. No surface,
fence or hardware completion is synthesized by this test. Current HAL inspection
does not make that commit.

The probability-buffer oracle was obtained by separately compiling the original
iHD routines with host substitutes for their MOS wrappers, while preserving the
original loops and writes. This provides an independent byte-layout check; it
does not run iHD against a GPU. The real compressed fixtures were generated by
libvpx/libaom through FFmpeg as parser inputs. No software decoder was introduced
as an IntelMediaBridge fallback. Revisions, generation details and hashes are in
[Core contracts](CORE-CONTRACTS.md) and the [Intel source map](INTEL-SOURCE-MAP.md).

Static-analysis success means the recorded analyzers completed their configured
checks. It does not establish the absence of defects outside those paths. Linux
sanitizer results do not cover Apple frameworks or the DriverKit service runtime.
The local development executor could not run LeakSanitizer under `ptrace`;
its ASan/UBSan rerun used `detect_leaks=0`. That local limitation is retained
separately from the successful portable CI sanitizer job. No long-duration
leak or memory-growth result is claimed.

## Failed build, corrections and remaining diagnostics

The initial [run 48709898369](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48709898369)
failed native compilation because `IOSurfaceGetOffsetOfPlane` is not declared
in the selected public SDK. That failure is part of the record; it was not
reclassified as successful or removed from the acceptance criteria.

Commit `9131df091f7b7fa1529b9d3840683e988faf1e43` replaced that call with actual
locked mappings from the public IOSurface base-address and plane-address APIs.
The code checks pointer agreement with CoreVideo, address bounds, plane extents
and overlap, and balances read locks on success and failure. The succeeding
Debug and Release runs compiled and exercised the corrected native path. See
[surface contracts](SURFACES.md).

Independent review also corrected AV1's acceptance of legal trailing zero
padding and VP9 `show_existing_frame` render-dimension validation. Their focused
regressions exercise the affected production paths. These changes improve the
inspection contract and do not constitute codec completion.

The native logs retain nonfatal diagnostics for a duplicate Core archive on the
link line and legacy header-map configuration. The Xcode analysis build also
emits unused-analyzer-flag warnings during its ordinary compilation phases.
Review of the recorded commands confirmed 13 actual `clang --analyze`
invocations with the analyzer findings gate enabled; those ordinary compilation
warnings are distinct from analyzer findings. These diagnostics did not prevent
the recorded builds or analyses from succeeding. They remain visible maintenance
work; the report does not describe the build logs as warning-free.

## Artifacts and provenance

The successful run published Debug and Release `SDK_ONLY` packages associated
with the exact source SHA:

- `IntelMediaBridge-0.1.0-9131df091f7b-DEBUG-SDK_ONLY.zip`
- `IntelMediaBridge-0.1.0-9131df091f7b-RELEASE-SDK_ONLY.zip`

Each package contains the built C++ libraries, validation CLI, headers, unsigned
DriverKit/host/client products, dependency lock, licenses and documentation.
`BUILD-MANIFEST.json` records the source, configuration, architecture, unsigned
status and unavailable backend. The nested `sdk-only/build-manifest.json`
records SDK build provenance. `SHA256SUMS.txt` covers packaged files; the external
`.sha256` file identifies the ZIP. CTest XML, build logs and analyzer results are
published in the corresponding evidence/log artifacts on the run page.

Checksums establish file identity. They do not establish that an extension can
be activated, that its entitlements were granted, or that any codec executed.
The package classification is `compiled-components-no-hardware-backend`.
No measured FPS, latency, power or physical decoded-frame count is supplied.

## Outstanding qualification gates

| Gate | Status at the recorded revision |
| --- | --- |
| Cooperative GPU-owner context, resource mapping, submission and fences | **Blocked; not implemented** |
| VP9 P0/P2 and AV1 Main 8/10-bit physical decode | **Not implemented; not physically validated** |
| Apple-issued provisioning, signing, activation and removal on the Acer | **Not performed** |
| Successful authorized client-to-dext request and response | **Not executed end to end** |
| Real decoder flush/seek/EOS, cancellation, timeout and recovery | **Not implemented or validated** |
| MediaExtension sandbox/opt-in decoder integration | **Not implemented; no decoder registered** |
| Frame-reference comparison against output of an actual hardware backend | **Not performed** |
| Sustained 4K60, latency, dropped frames, CPU, engine activity, energy and temperature | **Unmeasured** |
| Ten-minute memory stability and absence of WindowServer freezes | **Unmeasured** |
| New physical H.264/HEVC, graphics, internal-panel, HDMI, audio and power regressions | **Not performed; existing source paths unchanged** |

The [progress ledger](PROGRESS.md), [capability matrix](CAPABILITIES.md) and
[physical validation protocol](../Benchmarks/README.md) retain these distinctions.
There is no stable-accelerator release claim for these artifacts.
