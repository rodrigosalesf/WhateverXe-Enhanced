# Software quality and build qualification

## 0.3.1 changed contracts and validation scope

The continuation from `fd15841929b1c58ce0e355a778531ea2f4e81b3f` preserves the
existing portable/native suites, sanitizers, Debug/Release build and analyzer
gates. It adds `signing_contracts` and strengthens `native_vp9_contracts`.

- Identity checks exercise the production CF snapshot parser with actual
  CFData/CFNumber values. Valid 46A3 and WhateverXe-reported 46A3 under policy
  9A49 pass; conflicting/incorrectly typed/out-of-range evidence rejects. The
  comparison used before and after the native call detects every identity field
  change. Registry ancestry and actual decode remain separate OS/hardware gates.
- Signing checks invoke production preflight/signing orchestration with modeled
  Apple CLI responses. They cover profiles, exact entitlement narrowing,
  corruption of executable/Info.plist/resources, inside-out order, failure
  without a success manifest and preservation of original SDK products. They
  do not validate a real CMS profile, certificate trust, codesign or activation.
- Build output must propagate 0.3.1/build 4 to all three Info.plists. Manifest
  inventories include every bundle file; the signer rejects altered or extra
  files before signing.

Observed locally: GCC 14.2/C++17 strict build and 12/12 portable CTests pass with
ASan/UBSan and `ASAN_OPTIONS=detect_leaks=0`. Source/license audit passes with 23
reference records, the same six imported destinations and seven hashed notices.
The Linux executor has no Apple SDK or clang; native compilation and analysis
are performed by the retained CI, with exact source identities in its logs and
package manifests. Earlier CI results below must not be reused for changed code.

No signed/activated runtime, new iHD operation or physical frame is qualified.
The source changes and their exact CI outcomes are published on the isolated
branch's pull request. Existing historical qualification remains below.

## Historical Phase III — 0.3.0 SDK/software qualification completed

Implementation **`b75946e88f9a4656c7ec600090b886a40cc44e03`** on
`codex/intel-media-bridge-darwin-kpi` passed
[CI 48724390097](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097)
on 2026-12-11. Its recorded `head_sha` matches that implementation and all three
jobs completed successfully. It derives from verified Phase II head
`e979495e7f0eefa0e46faab20f51b49d68e349b0`. The baseline's successful
[CI 48720067578](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48720067578)
is continuity evidence, not a result for the changed Phase III source. Each
published build, including a later documentation-only commit, retains its own
source SHA and workflow identity.

**This is SDK/software qualification. Activated DriverKit transport, native
decoded output, custom iHD execution and physical Acer results remain unqualified.**

| Job | Executed validation | Observed result |
| --- | --- | --- |
| [Portable, 149778251638](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097/job/149778251638) | Portable production build; ASan/UBSan; 11 contract suites; production-source analysis; pinned import/license audit | Success; 11/11 CTests, no skips; all 10 analyzed production units completed with zero findings |
| [Darwin Debug, 149778251175](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097/job/149778251175) | x86_64 CMake/native products; Xcode dext, host and client; native/software suites; Xcode and standalone Darwin analysis; unsigned package | Success; 12/12 CTests, no skips; 27 gated Xcode analyzer invocations (13 Host + 14 Client); all 13 standalone Darwin units completed with zero findings |
| [Darwin Release, 149778251643](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097/job/149778251643) | x86_64 CMake/native products; Xcode dext, host and client; native/software suites; license audit; unsigned package | Success; 12/12 CTests, no skips; no separate Release analyzer run |

The five downloaded workflow artifacts were inspected. JUnit evidence confirms
the 11/12/12 test totals without skips; analyzer result files confirm the 10/13
production-unit totals and zero findings; the Xcode gate JSON verifies all 27
actual analyzer invocations. Package manifests identify three Mach-O products
(dext, host and client) per configuration as x86_64, a clean source tree and
disabled code signing. All 84 internal SHA-256 entries in each package were
verified. These observations qualify the recorded files, not activation or
hardware execution.

The observed toolchain is **Xcode 26.3, build 17C529; macOS SDK 26.2;
DriverKit SDK 25.2**. SDK versions do not identify the Acer's installed OS or
validate its user-reported build `25G342`. Both packages remain version 0.3.0,
unsigned **SDK_ONLY**.

The same implementation also passed the pull-request
[IntelMediaBridge run 48724396215](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724396215)
and repository-wide
[CI #822, run 48724396263](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724396263).
The latter's Test and build job completed successfully; Create draft release
was skipped by its normal condition. This adds repository build evidence and
does not establish any physical codec result.

**Observed locally:** all 11 portable CTest suites passed under GCC 14.2,
C++17 strict warnings, ASan and UBSan. LeakSanitizer was disabled with
`ASAN_OPTIONS=detect_leaks=0` because of the executor's ptrace limitation. No
successful leak-detection or sustained-memory result is inferred. The aggregate
log is produced by CTest at `build/imb-phase3/Testing/Temporary/LastTest.log`.
The full suite was rerun after the integration corrections and again passed
11/11. The actual portable CLI also prepared four-frame streams for VP9 P0,
VP9 P2, AV1 8-bit and AV1 10-bit, retaining `decoded_frames=0` and false hardware
qualification in its reports. This exercises software preparation, not decoding.

The license/source audit also passed: 21 pinned references, six distinct
compiled imported destination files and seven hashed notices. Multiple selected
upstream algorithms can contribute to one destination; the destination count is
not a count of complete linked libraries. Exact revisions, original/destination
hashes and modifications are in `Dependencies/lock.json`. The exact upstream
libvpx patent/authors notices are now retained separately from iHD's older
bundled notices. This audit is mechanical provenance validation, not patent or
Apple distribution certification.

| Gate | Phase III state at this record | Evidence boundary |
| --- | --- | --- |
| Portable production build and 11 CTests | Passed locally and in the exact-SHA CI with ASan/UBSan | Linux CPU implementation only; no Apple runtime or GPU |
| Pinned import/notice audit | Passed, 21 references / 6 destinations / 7 notices | Source identity and retained license notices |
| macOS Intel DEBUG/RELEASE CMake products | Both configurations built successfully | SDK compatibility and runner software execution, not installed service qualification |
| Native/software CTests | Passed 12/12 in each configuration, no skips | Actual runner surface/admission and CPU contract tests; no native decode or activated dext test |
| Xcode dext/host/client build | Both configurations built successfully, including the three new production C++ units | Unsigned x86_64 products compiled; entitlements and activation are not granted by compilation |
| Gated Xcode and independent Darwin analysis | Passed 27 verified Xcode invocations and 13 standalone Darwin units | Counts come from executed logs/results; portable analysis separately passed 10 units |
| SDK_ONLY package, manifests and SHA-256 | Both packages built; manifests and all 84 internal hash entries per package verified | No signing/activation permission is created by packaging |
| Activated dext/native decoder/Acer execution | Not performed | No physical acceleration or runtime compatibility claim |

### New and strengthened software contracts

The seven earlier suites remain enabled. Four added suites and strengthened
HAL/CLI consumers validate the new production behavior:

| Suite / path | Verified contract | Boundary |
| --- | --- | --- |
| `kpi_contracts` | Real allocation and two-budget rollback; move/destruction; eight concurrent clients; checked arithmetic/linear geometry; selected Gen12 resource sizes against an independently compiled original iHD oracle | CPU capacity accounting is not DMA coherency; scratch sizes do not allocate resources |
| `vp9_compressed_contracts` | Actual `prepareCompressed`, transactional update application and before/after context bytes from independent pinned libvpx; nine real frames, all reference modes, MV updates and exhaustive remapping | Post-tile entropy, motion compensation and pixels are not decoded by Core |
| `av1_video_contracts` | Actual video frontend, key/inter reference history, IDs/order hints, short references, grain reuse, CDF source plan, tiles, reconfiguration and failure rollback | CDF tables/feedback and pixel references remain absent; unsupported syntax rejects |
| `hal_av1_contracts` | Existing bounded transport through production `Service::dispatch`, AV1 preparation, source-based scratch plan, commit/cancel, EOS and flush | In-process dispatcher execution does not replace DriverKit authorization/IPC |
| `hal_stream_contracts` and CLI preparation | Real complete VP9 fixture reaches compressed preparation and transaction-bound key probability/resource work; old quotas, isolation and negative owner admission preserved | CPU key context is labeled before tiles; NativeVideoToolbox remains a separate conditional backend |

The original iHD `GetVp9BufferSize` arithmetic was separately compiled unchanged
with minimal host wrappers for independent sizing expectations. VP9 probability
oracles preserve the original libvpx decoder operations and observe named fields
before/after its compressed-header processing. A temporary MV-layout mutation
compiled but failed the real inter-frame comparison. AV1 fixtures were generated
by libaom, independently traced by FFmpeg and decoded by libdav1d, including the
film-grain reuse regression. These reference decodes establish fixture validity;
they are not product fallback decoders or evidence of Intel execution. Detailed
provenance is in [MOS-GMMLIB-INTEGRATION.md](MOS-GMMLIB-INTEGRATION.md),
[VP9-COMPRESSED-HEADERS.md](VP9-COMPRESSED-HEADERS.md) and
[AV1-VIDEO.md](AV1-VIDEO.md).

### First Phase III CI attempt and correction

Implementation `b8e3fe7b7893afed97571f04caf5b2437586cd0d` ran in
[CI 48723942362](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48723942362).
All 11 portable tests and all 12 native/software tests in both macOS
configurations passed. Both Xcode configurations compiled the driver, host and
client; Release completed packaging. The run nevertheless **failed**: Clang's
portable analyzer and Xcode Debug analyzer reported a potentially negative
left-shift operand in the VP9 Boolean-reader refill, at line 93 of that revision.
Passing unit tests or a Release package do not override the analyzer failure.

The corrected refill enforces its input count/range explicitly and uses a
bounded unsigned byte cursor. Truncation tests now allocate each prefix at its
exact length so ASan checks the real allocation boundary. The correction passed
the same independent context oracles locally, then passed the unchanged portable
and Xcode analyzer gates at `b75946e88f9a4656c7ec600090b886a40cc44e03` in
[CI 48724390097](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097).
Failed-run diagnostics remain preserved. No warning suppression or deadline
relaxation was used to resolve this finding.

### Retained gates and unavailable conclusions

The dedicated workflow retains DEBUG/RELEASE x86_64 builds, ASan/UBSan, native
surface/admission tests, strict analyzer finding gates, source/license audit,
manifest/hash generation and always-uploaded failure logs. CTests retain their
60-second limits. Portable and Darwin jobs retain 15/30-minute limits; bounded
Xcode and standalone analyzer command deadlines remain failing gates, not
successful skips. No criterion is weakened to qualify new code.

The successful build, analyzer and software-test results do not establish dext
activation, successful authorized IPC, a new hardware codec, decoded output,
zero-copy, target CPU/energy reduction or H.264/HEVC/display/sleep regression
results.
`NativeVideoToolbox` is preserved for future comparison; its properties and
callbacks cannot qualify the custom iHD path. The absent owner service and
AV1 CDF/kernel dependencies remain explicit in [LIMITATIONS.md](LIMITATIONS.md).

## Historical qualification records

The following Phase II and Phase I results belong only to their named revisions.
They are retained so that source/build failures, corrections and capability
boundaries remain auditable. They do not establish Phase III macOS success.

## Historical Phase II — implementation qualified in CI

Implementation commit **`c0dbc2c33b1691694d008208da68bfc5a503d57c`** passed
[CI 48719104317](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48719104317)
on 2026-12-11. All three jobs completed successfully. Later documentation-only
commits have their own run identities; artifact manifests identify the exact
source from which each package was built.

**This is SDK/software qualification. No Acer installation, authorized live
client-to-dext exchange, native VP9 output or physical acceleration is qualified.**

| Job | Executed validation | Observed result |
| --- | --- | --- |
| [Portable, 149761457809](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48719104317/job/149761457809) | Ubuntu C++17; ASan/UBSan; seven production contract suites; seven production translation units analyzed; pinned imports/notices | Success; 7/7 CTests |
| [Darwin Debug, 149761458277](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48719104317/job/149761458277) | macOS Intel/Xcode 26.3; native libraries, dext, host/client; native/software suites; Xcode and standalone source analysis; package | Success; 8/8 CTests; 21 gated Xcode analyzer invocations (10 Host/Driver + 11 Client); all 10 standalone production units passed |
| [Darwin Release, 149761458326](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48719104317/job/149761458326) | Same x86_64 SDK build, native/software suites, license audit and unsigned packaging | Success; 8/8 CTests; no separate Release analyzer run |

The toolchain is Xcode 26.3 build 17C529, macOS SDK 26.2 and DriverKit SDK 25.2.
Those versions do not establish the user-reported target OS build 25G342.
Packages remain version 0.2.0 **unsigned SDK_ONLY**, with no installed extension,
measured throughput, latency, power, observed decoded-frame count or qualified
native backend. The capability is a conditional NativeVideoToolbox consumer;
custom iHD/MOS submission is still unavailable.

### What the new tests establish

`vp9_decode_contracts` validates full uncompressed picture syntax, transactional
reference/segment state and tile envelopes against independent compressed
fixtures and iHD decisions. `av1_decode_contracts` validates the supported Main
reduced-still headers/groups against six real independently inspected fixtures.
`hal_stream_contracts` invokes the production dispatcher with a complete 76 KiB
VP9 frame, isolation/replay/epoch controls, quotas and lifecycle transitions.
Existing suites remain enabled. `native_vp9_contracts` checks admission/lifecycle
and actual read-only registry discovery; it deliberately does not fabricate a
successful decode or submit work automatically. Surface tests use real native
CoreVideo/IOSurface allocation/retention on the runner.

The independent 1080p NV12 reference was produced by the FFmpeg software VP9
decoder and is labeled accordingly. There is no hardware output to compare yet.
Local GCC 14.2 ASan/UBSan also passed all seven portable suites, with
`detect_leaks=0` because that executor uses ptrace. That limitation is separate
from the CI sanitizer run. Neither result measures sustained target memory use.

### Failed attempts and corrected build diagnostics

- [48713915309](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48713915309)
  failed on the AV1 tile-width division invariant and incorrectly nested Xcode
  analyzer forwarding. The explicit zero-width rejection and cc1-specific flag
  were corrected; no finding was suppressed.
- [48714452481](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48714452481)
  passed portable/Release and Xcode Host/Driver analysis, but the additional gate
  failed to see flags located in response files. The gate now expands the actual
  files, verifies every invocation and records expanded arguments and response
  SHA-256. A replay of ten actual commands passed; removing the finding gate
  made the replay fail.
- [48714981421](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48714981421)
  passed portable/Release, while Debug remained in progress beyond its configured
  job window and was subsequently cancelled. Its complete Debug log was not
  available at the time of this record; no specific compiler defect is inferred.
  Xcode now uses two concurrent operations, analyzer progress and a local failing
  600-second command deadline; standalone analysis has a failing 300-second
  deadline per unit. All checks completed within those limits in the successful
  run. A timeout remains failure, not qualification.

The duplicate Core link, legacy header-map configuration and unused analyzer
flags were corrected. Those diagnostics were absent from the inspected passing
Debug build log. GitHub Actions may still emit runner/action deprecation notices;
the project does not describe the entire infrastructure log as warning-free.

### Outstanding runtime gates

Apple-issued signing/profiles and authorized activation remain unavailable in
this environment. Native VP9 availability on the Acer, first correct hardware
frame, frame/engine correlation, continuous playback, hidden frames, native
format changes, asynchronous deadlines/recovery, P2/P010, physical AV1, 4K60,
energy/stability and existing H.264/HEVC regressions remain unqualified. See
[PROGRESS.md](PROGRESS.md), [LIMITATIONS.md](LIMITATIONS.md) and the
[physical protocol](../Benchmarks/README.md).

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
