# CPU test contracts

Host diagnostics and tests that import `plist_safe` require the pinned Python
reader. From the repository root, use a virtual environment (no kernel or
Graphics package dependency):

```sh
python3 -m venv .venv
.venv/bin/python -m pip install --only-binary=:all: --no-deps -r requirements-diagnostics.txt
.venv/bin/python tools/test.py --require checked_exec --require plist_safe
```

Use the same interpreter for standalone `tools/e6_qualification.py`,
`tools/e6_display_probe.py`, `tools/e51_qualification.py` and
`tools/gpu_telemetry_probe.py`. A missing dependency is an error, not a silent
fallback to an unprotected parser. The qualified executor uses a fixed system
PATH and locale, not inherited compiler/loader environment variables. Custom
Xcode/SDK selections require separate qualification; use the system-selected
Xcode for the standard tests.

The `e51_qualification` worker must complete at least one verified workload
cycle before returning success. Host tests cover expiry before any submission
and a completed cycle; neither establishes GPU execution or stability.

These tests check bounded CPU behavior, dependency metadata and selected driver
instructions. Passing them does not establish GPU execution, physical display,
firmware behavior or arbitrary kernel scheduling.
The same contracts apply to WhateverXe, AppleIntelTGLCompat and their connection;
separate source/bundle locations do not create a weaker quality boundary.

Run `python3 tests/xe_data_access.py <expanded-graphics-pkg>` against a
standard Graphics package expanded with `pkgutil --expand-full`. This follows
the mandatory local dependencies of each OS's actual VA driver and verifies
that packages whose Metal driver requires `@loader_path/CS` contain the file.
The host check exercises the production WebKit GPU decision for those paths,
including the native mapping result, private X/RX protection, read denial,
path lookalikes and kernel signing-query outcomes for `CS`. Actual code
signature enforcement, WebGL 2 and Safari playback require macOS validation.

`tgl_retained_depth` exercises the Display12 partial-mode callback for RGB
eDP, fixed external DP and DP Alt Mode. It checks 6/8/10 bpc and a 12-bpc stream
with the donor’s reserved dither target corrected or with dithering off, independent port ownership, full modesets, VSC signaling, and
fallback for unreadable DDI, pipe or MSA registers and failed write readback. With the
original framebuffer, `tgl_retained_depth_native` also executes its
`paramsFbCompare` against stale MSA depth and requested transport changes.
The host supplies register readback and the parent mode decision. Panel
output and link training require hardware observation. The 6-to-8 bpc input
comes from the [TL156MDMP01 register captures](https://github.com/WilliamAlexanda/macOS-for-RedmiBook-Pro-15-2021/blob/main/docs/igpu-whateverxe-native.md).

The optional original-framebuffer mode of `tgl_boot_depth` runs the
`hwRegsNeedUpdate` decision on the initial 6-to-8 bpc request from the
TL156MDMP01 record and on the alternative plan for the retained link with
`-wex-tgl-edp-keep`. Without that argument, an 8 bpc boot mode must allow
the native initial and repeated 10 bpc request without changing its plan.
Timing, PLL, M/N and AUX values supplied by the fixture are synthetic.
Checks cover source changes, receiver lane loss, native forced modesets,
HDR, DSC, VSC, refresh changes and retirement at the next mode or stop.
The physical takeover and subsequent scanout require a separate hardware run.

## Enhanced experimental checks

The Metal probe's `--suite readback` checks a generated 67×35 image in private
and shared RGBA8 and BGRA8 textures, plus BGRA8 backed by IOSurface. It checks
every active pixel in the staged copy and reports shared-texture `getBytes`
independently. The IOSurface case also checks its CPU read lock, stride and
unlock. A direct texture mismatch is observational; staged or IOSurface pixel
mismatches fail the case. The host self-test checks the byte order and padded
stride with fixed byte literals. The sample covers offscreen storage; physical
scanout requires display evidence.

The image integrity probe checks generated grayscale stripes after Core Image
color inversion, an exact PNG roundtrip in canonical RGBA and sampled HEIC
decoding at 1080p and 4K. Its self-test exercises a software Core Image context,
a PNG roundtrip, a damaged sample and truncated encoded input. The HEIC
tolerance applies to stripe interiors in this fixture.

The WKWebView probe runs local Canvas 2D, WebGL 1 and WebGL 2 clear and
readback operations. `node tests/webgl_probe.js` exercises context loss,
graphics errors, reported exceptions, pixel failures and known readback
coordinates using scripted fixtures. CI compiles the WKWebView runner.
Live WKWebView and Safari behavior require separate observations.

`e6_ui_probe` checks the offline analyzer against historical schema 1 capture
rows. Long gaps retain their confirmed submission endpoints and the count of
unconfirmed submissions between them, using the same strict rational threshold
as `frame_pacing_probe`. Leading and trailing unconfirmed rows are counted
separately. These counts do not establish a missed display deadline or explain
why a callback or timestamp was unavailable. Pair and repeat admission still
requires complete presentation receipts.

The same analyzer accepts the exact Core Video nominal period at nanosecond
scale and separately checks agreement with the Core Graphics mode. It rejects
reversed commit times and noninteger receipt counters. Its submission coverage reports attempted draws without a
submission, distinguishing known admission skips where queue counters exist.
The live `gpu_memory_probe` publishes the scheduled slot, actual start and
duration of each read alongside the existing finish-relative time. The
collector fixtures cover missing slots and budget overruns without inferring
memory use during the missing intervals.

### CI486 / 0.8.7 accelerator qualification

Run `python3 tools/test.py --require tgl_heap_depth` with Clang and Python
assertions enabled to exercise the production installer and admission
publication on synthetic render and compute instruction windows. The fixture
checks refusal before writes, partial write and restore failures, and clearing
the atomic blit replay target after rejected admission. The patch writer and
IORegistry are modeled. The fixture does not execute donor instructions or
establish kernel write-protection behavior.

Run the default `tgl_blit_copy` and `tgl_push_wait` CPU fixtures without a
donor. The fixtures build host code with Clang and exercise recorded or modeled
queue behavior. Use Python with assertions enabled for these replay fixtures.
The texture-copy wrapper retains its token, header and both resource checks,
then mirrors the qualified replay's first load of the deferred-command pointer.
An empty queue skips that replay call; pending work still replays before the
unchanged native decoder. The installer qualifies the exact load, null branch
target and complete return epilogue. The host fixture checks empty/pending
transitions on one queue, inaccessible queue storage behind rejected inputs or
closed readiness, and detection of a mutant restoring the redundant call.
The native mode mutates every added guard byte and executes the original empty
replay with sentinel queue storage. It establishes the donor's no-op branch,
not concurrent kernel queue ownership or GPU resource visibility.

For the pinned Tahoe accelerator, use an Intel macOS host or an x86_64 Python
process on macOS with the matching compiler and the exact donor file qualified
by CI:

```sh
python3 tools/test.py --accelerator /path/to/Tahoe/AppleIntelTGLGraphics \
  --only tgl_heap_depth_native --only tgl_blit_copy_native --only tgl_push_wait_native \
  --require tgl_heap_depth_native --require tgl_blit_copy_native --require tgl_push_wait_native
```

For each pinned Monterey and Ventura accelerator, run the heap replay
independently with the corresponding donor file:

```sh
python3 tools/test.py --accelerator /path/to/AppleIntelTGLGraphics \
  --only tgl_heap_depth_native --require tgl_heap_depth_native
```

The heap mode executes render and compute donor blocks. Blit and scheduler
native modes first audit donor bytes and then execute selected original
instructions in an x86_64 Python process. An ARM macOS process still runs the
Blit and scheduler byte audits. Its results record the x86_64 replay as
skipped, and `--require` rejects that omission. Hardware scheduling, GPU
execution and kernel patching remain separate evidence requirements.

`sleepable_delay` extracts the three real thread-context delay methods from
`kern_xe.cpp`. Modeled IOSleep and IODelay must account for the complete
requested interval, including zero, sub-millisecond and remainder values.
No IRQ context, actual elapsed wall time or scheduler behavior is verified.
`display13_clock_set` additionally tests odd polling budgets and an existing
PCODE command completing at the deadline: no new command may be submitted
when that wait has spent the entire budget. Existing clock state transitions
remain covered. `display13_panel_runtime` checks that off/inaccessible PPS
status cannot authorize AUX brightness writes and releases temporary refs.
Its actual donor binary replay is separately optional. These checks preserve
hardware, donor and native ownership admission and are not qualification.

## Enhanced E2 regression checks

`device_selection` checks diagnostic categories independently of admission: a
physical backend, a known or unknown explicit override, rejected overrides,
unsupported identities and invalid PCI inputs. The selection policy and ABI3
layouts remain unchanged; this is not hardware qualification.
`xelp_memory_layout` checks complete aligned MMIO windows and a modeled DSM
high/low/high read, including inaccessible words, changed high words and no
register access after failed admission. A failed reservation refresh must revoke
allocator/recycle admission rather than retain a stale certificate; valid
reservation and pool cases remain covered. `alderlake_n` checks that an optional
EDRAM output is invalidated on early refusal and that an unmapped requested
EDRAM register prevents forcewake acquisition. Callers not requesting EDRAM
retain the existing path. Hardware MMIO, IOKit property publication and actual
GPU execution remain unverified.

The E2 follow-up extends `adlp_resources` and `alderlake_n` with explicit
mobile fuse rejection reasons and ownership-failure diagnostics. The decoder
retains its existing capacity admission and the GT readout layout is unchanged.
`framebuffer_common` checks the new diagnostic property on entry mismatch,
route failure, common/backend failure and hook installation, independently of
native startup success. These are CPU fixtures; neither successful sampling nor
hook installation demonstrates working acceleration or hardware qualification.

### RC2.7 HDMI hook-reference audit

Run `python3 tools/test.py --only hdmi_audio_abi --require hdmi_audio_abi`.
Synthetic thin x86_64 Mach-O kext fixtures check exact symbol resolution and upstream hook prefixes, duplicate symbols, executable section bounds, malformed tables and file-read failure. No Apple binary is committed; the separate reference audit inspects a pinned donor without loading it. A prefix match is not a verified live ABI, vtable layout, codec identity, MMIO contract or authorization to install a hook. The offline tool accepts local AppleHDAController, AppleHDA and donor framebuffer binaries and emits only hashes and symbol statuses; unsupported or stripped images must not be treated as a match.

## Enhanced E5 HDMI audio preflight

Run `python3 tools/test.py --only hdmi_audio_probe --require hdmi_audio_probe`.
The CPU fixture calls the actual user-space collector with synthetic ioreg
plists and system_profiler JSON. CTA-861 audio evidence is independent of the
HDMI vendor block: basic audio and short audio descriptors are reported only
after complete EDID length, block checksums and CTA data-block bounds pass.
Fixtures cover multiple extensions, truncation, malformed lengths, checksum
failure after a positive block, missing commands and output redaction.
These are parser/collector checks, not an AppleHDA, ELD, HDA verb, MMIO or
hardware playback test.

On macOS run `python3 tools/hdmi_audio_probe.py` for a read-only JSON snapshot.
For controlled HDMI evidence, run
`python3 tools/hdmi_audio_probe.py --hotplug-pair > hdmi-hotplug-pair.json`.
Follow the prompts on stderr: disconnect HDMI, then reconnect to a powered
TV with its HDMI input selected and wait for stable video before confirming.
The two redacted snapshots retain per-query monotonic windows and operator
confirmation times. Comparisons are aggregate class observations only, not
unique devices; failed queries remain null and receive no delta. A zero
classified HDMI/DP output count does not rule out an unclassified output.
The captures are sequential, not atomic, and labels are not hardware hotplug
events. Live ELD/pin-sense, provider identity and playback are not established.
No kernel/EFI settings are changed. Three host-only regression cases cover
timing/order and redaction, unavailable observations and cancellation.
It reports selected properties and counts rather than raw EDID, device names,
serials or machine identifiers. The snapshot counts PCI audio-class candidates
with class codes 0401 and 0403 separately, including only their PCI vendor/device
IDs and class codes. A class code alone does not prove driver binding or a
specific controller function. The snapshot also
compares `hda-gfx` values on `AppleIntelFramebuffer`,
`AppleHDAController` and `AppleGFXHDA` services. The values themselves are
never emitted. A separate comparison checks the GPU framebuffer against
`hda-gfx` properties on PCI class 0401/0403 candidates; it does not assume that
a class 0401 candidate is an HDMI codec or prove provider ownership. Another
comparison checks the property directly between PCI display-class and
PCI audio-class candidates. The HDA `status-mask` is also reported with its set
bit positions, beside observed codec addresses and vendor IDs; these registry
properties alone do not prove that a codec answered a verb. A shared value is
only evidence that candidate properties match;
it does not establish IORegistry provider ownership, HDA codec response,
AppleGFXHDA attachment, or playback. This collector does not read live ELD,
inspect HDA verbs or interrupts, or change device state. Invalid class responses
report only a redacted reason (`empty-response`, `malformed-plist`,
`unexpected-root-type` or `unexpected-node-type`) and make the association
result incomplete rather than implying that a property is absent. These
categories describe response shape,
not the reason the service produced it. Present but unreadable `hda-gfx`
properties also make the comparison incomplete; candidate counts include
property-bearing nodes even when their values cannot be compared. PCI candidate
summaries include counts of redacted `hda-gfx` value categories (printable
string, ASCII data, empty, oversized, non-printable, non-ASCII data or other
type) to explain why a value could not be compared without recording it. Bounded
binary values are compared in memory for equality; only the shared/different
result is reported, and the bytes are never serialized. A zero PCI
audio-class count is qualified by whether PCI class codes were readable.
The snapshot also reduces `kmutil showloaded` to loaded/not-listed states for
AppleALC and AppleGFXHDA, and controller registry names to the roles HDEF, HDAU,
HDAS, other or unavailable. It does not emit extension identifiers, versions,
paths or controller names; these states do not prove service attachment.
Missing properties or classes are not proof that
audio is unsupported. The investigation is informed by
[jkbuha's contribution](https://github.com/b00t0x/WhateverXe/issues/150)
and [initial findings](https://github.com/b00t0x/WhateverXe/issues/124).
No codec wake, donor hooks or kernel changes are included.

### E5.2 offline ELD validation

The same registered `hdmi_audio_probe` test now also checks ELD v2 baseline
lengths, monitor-name and descriptor bounds, maximum descriptor counts,
connection type, and explicit stereo 16-bit LPCM rates. Layout reference:
[Linux v6.12 drm_eld.h](https://github.com/torvalds/linux/blob/v6.12/include/drm/drm_eld.h).
The collector does not combine channels, rates or bit depth from different
descriptors; a basic-audio flag is not treated as an explicit SAD. It rejects
truncated/malformed baseline structures and reports unsupported versions or
connection types separately. Optional vendor bytes are not interpreted.
Synthetic fixtures and a subprocess CLI check exercise the actual parser
and report consumer, including redaction and bounded input. This is not
a live ELD read, ELD generator, audio route selection, or codec programming test.

Offline binary fixtures can be analyzed on CI hosts with
`python3 tools/hdmi_audio_probe.py --eld-file eld.bin --edid-file edid.bin`.
The EDID is optional. Comparisons report intersection/differences in explicit
PCM rate evidence, not an association between physical displays or proof of
playback. No kernel changes or new boot arguments are included.

### E5.3 offline HDMI lifecycle replay

Run `python3 tools/test.py --only hdmi_hotplug_replay --require hdmi_hotplug_replay`.
The user-space replay consumes a bounded JSON event list for one modeled
connector. Each connect, disconnect, suspend or resume invalidates prior ELD
evidence and advances its epoch. ELD results must carry their acquisition
epoch; stale results do not overwrite current evidence, and current invalid
samples revoke it. Resume requires a fresh connection event. These are
conservative replay rules, not assertions about native Apple framebuffer or
HDA event delivery. Fixtures cover duplicate connect, different sink,
late completion, malformed current and stale samples, suspend/resume,
inactive samples, invalid input and CLI redaction. This uses the actual ELD
parser and report consumer. It does not implement kernel callbacks, real
multi-display ownership, locking, audio stream teardown or hardware recovery.

Replay an offline file with `python3 tools/hdmi_hotplug_replay.py events.json`.
Events are objects such as `{"event":"connect"}`, `{"event":"disconnect"}`,
`{"event":"suspend"}`, `{"event":"resume"}` or
`{"event":"eld","epoch":1,"hex":"..."}` (hex must be actual bytes).
Epochs begin at zero and advance on accepted lifecycle events. No raw ELD
or arbitrary input text is included in reports. Input is limited to 1 MiB,
1024 events and 4096 ELD bytes per sample.

### E5.4 accelerator telemetry snapshot

Run `python3 tools/test.py --only gpu_telemetry_probe --require gpu_telemetry_probe`.
The host-only test exercises the actual snapshot parser and offline CLI with
synthetic XML/binary IORegistry plists, including observed Intel counter names.
It distinguishes missing, observed zero, invalid unsigned/percentage values,
all-ones and suspicious high-bit texture byte values. A high-bit observation
does not prove signed underflow. GART used/size comparisons are reported only
within the same record and are not proof of memory corruption or physical VRAM.
Fixtures cover bounds, multiple accelerators, privacy, malformed input and
bounded offline files. No counter is rewritten or synthesized.

`python3 tools/gpu_telemetry_probe.py --snapshot snapshot.plist` parses offline
fixtures. Without that argument it performs a read-only IOAccelerator registry
query on macOS. The tool does not measure frequency or activity independently;
zero, missing and opaque values cannot establish GPU inactivity. No live
GPU execution, MMIO, RPS, RC6 or power changes are tested by CI.

### E5.5 Xe-LP frequency snapshot decoder

Run `python3 tools/test.py --only gpu_frequency_probe --require gpu_frequency_probe`.
The offline tool `python3 tools/gpu_frequency_probe.py snapshot.json` decodes
caller-supplied unsigned 32-bit register words with explicit layout
`intel-xe-lp-gen12`. Optional JSON fields are rp_state_cap (0x145998),
freq_info_rec (0x145ef0), rpstat1 (0x1381b4), and rpnswreq (0xa008).
The first two provide nominal RP0/RP1/RPn limits in 50 MHz units;
actual and request opcodes use 50/3 MHz units. RP1 comes from FREQ_INFO_REC,
not the legacy RP_STATE_CAP middle byte. Reference: Linux v6.12 i915
[intel_rps.c](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_rps.c),
[intel_gt_regs.h](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_gt_regs.h)
and [intel_mchbar_regs.h](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/intel_mchbar_regs.h).
The tests exercise the actual decoder and CLI with independent literal fixtures,
including conversion rounding, field width, invalid/missing/all-ones words,
zero, inconsistent limits and comparisons without clamping.
RP0 is a nominal non-overclocked limit; the request register is not proof of
the driver's software target or GuC policy. Input identity, actual register
mapping, access ownership, coherent sampling and physical clocks remain
unverified. This tool neither acquires forcewake nor performs MMIO or changes
frequency policy. No hardware power or performance improvement is claimed.

### E5.6 RC6 interval diagnostics

Run `python3 tools/test.py --only gpu_rc6_probe --require gpu_rc6_probe`.
The offline decoder accepts two caller-supplied observations with explicit
layout `intel-xe-lp-gen12-rc6`, unsigned monotonic time_ns, reset epoch,
and unsigned 32-bit rc6 words. The Gen12 RC6 register is 0x138108;
the 1280 ns tick and 32-bit wrap follow Linux v6.12
[intel_rc6.c](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_rc6.c)
and [intel_gt_regs.h](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_gt_regs.h).
The result is conditional on the caller's identity and counter continuity.
Reject invalid timestamps, reset epoch changes, inaccessible words and
windows that could include a full wrap (including one tick uncertainty).
Do not clamp inconsistent residency to 100%; sub-tick ambiguity is explicit.
Fixtures exercise real parser, output and bounded CLI. No register reads,
wake acquisition, RC6 enablement or power change is implemented.
The existing ForceWake IRQ protection and its tests are unchanged; the
optional native donor replay still requires the original accelerator binary.

### E5.7 display power diagnostics and shared restoration

Run `python3 tools/test.py --only display_power_probe --only display13_shared_restore --require display_power_probe --require display13_shared_restore`.
The production GGTT restore helper now rejects the ambiguous all-ones
requested word before writing and rejects all-ones posting reads explicitly.
The existing shared restoration fixture executes the production wrapper
with stopped/live consumers, invalid initial and posting values, and retry;
power-well restoration and native engine enable remain modeled leaves.
An ambiguous initial word must remain untouched, pending restoration must
remain set, and engine enable must not proceed until a valid retry.
This does not prove physical MMIO or sleep/wake behavior.

`display13_fb_sysmem` checks fixed-window GGTT retirement with an owned,
published backing descriptor and stopped display consumers. A discarded scratch
write can be retried once while the original PTE and authorization still hold.
The fixture checks the resulting mappings and backing-release decision at the
first, middle and last page. A second failure, unreadable PTE or ownership loss
retains the backing. The test models MMIO delivery and the owner lock.

The offline `python3 tools/display_power_probe.py snapshot.json` accepts
layout `intel-display12-13-dmc`, before/after objects with time_ns, epoch,
and optional unsigned dc5/dc6 words. Register layout follows Linux v6.12
[intel_dmc_regs.h](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/display/intel_dmc_regs.h)
and [intel_dmc.c](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/display/intel_dmc.c).
DC5/DC6 are DMC entry event counts, not residency or current power state.
Missing, invalid, all-ones, decreasing and discontinuous samples remain
distinct; increasing counts are conditional differences, not a proof
against unseen wrap or reset. Seven host-only test methods exercise the
actual decoder and bounded CLI. No new DC policy, DMC firmware or live
counter collection is enabled. Hardware power savings are not established.

### E5.8 advanced Metal resource validation

The existing `tools/metal_probe.swift` keeps its standard compute/render
workload by default. On a suitable physical GPU, `metal_probe --suite advanced
--iterations 10` also checks a buffer-backed R32Uint texture: CPU writes to
aligned shared backing storage are read by a compute shader and verified
after command completion. A separate private RGBA8 texture is uploaded,
mipmaps generated, and all four levels read back and checked against a
constant per-iteration color. Both stages use bounded command completion
waits and changing patterns; allocation, compilation, timeout or output
failure is reported, not silently treated as a pass. Unsupported texture
configurations may fail the opt-in suite; no support claim is inferred.
The tests cover CPU-to-GPU alias visibility and ordered blit operations,
not all resource synchronization scenarios, presentation, or Metal 3
compliance. CI compiles the Swift program and exercises host-only expected
values, timing and invalid/duplicate CLI arguments. MSL runtime compilation,
GPU execution and resource compatibility remain deferred to real hardware.

### E5.9 frame pacing diagnostics

Run `python3 tools/test.py --only frame_pacing_probe --require frame_pacing_probe`.
The offline analyzer `python3 tools/frame_pacing_probe.py trace.json` accepts
one continuous trace with explicit source (presentation, vblank, or synthetic),
a rational nominal refresh rate and strictly increasing integer nanosecond
timestamps. Example synthetic input:
`{"source":"synthetic","refresh":{"numerator":60,"denominator":1},"timestamps_ns":[0,16666667,33333334,66666668]}`.
It reports event cadence, minimum/median/nearest-rank P95/maximum intervals,
and the fraction of intervals strictly longer than 1.5 nominal periods.
Integer arithmetic preserves fractional refresh thresholds (e.g. 60000/1001 Hz).
An optional `--reference baseline.json` compares matching source and nominal
refresh; equivalent capture conditions and workloads are not established.
Duplicate JSON keys anywhere in either input cause rejection. Host-only tests
cover literal statistics, fractional thresholds, large timestamp origins,
invalid inputs, comparison and the bounded CLI.
No live capture, variable-refresh interpretation, presentation hooks, actual
dropped-frame counts or performance gains are claimed. VBlank cadence is not
application FPS; Metal command-buffer timing must not be used as presentation
timing. Raw timestamps and unrelated metadata are not exported.

`e6_ui_probe` checks submission-to-callback-entry latency using the receipt's
per-command lock wait and completion record. It preserves the existing
submission-to-recording metric and excludes incomplete callback-entry samples
from paired comparisons. The fixture models receipt-lock delay and exercises
single-capture and paired analysis. Actual fence signaling and GPU execution
require separate evidence.

The single-capture report exposes the first confirmed submission index and the
indices with a zero or absent presentation timestamp. Zero is the value
recorded by the Swift callback. An absent value means the snapshot carried no
timestamp for that submission. The offline tests check both cases before and
after confirmed samples. Neither case proves a dropped frame. Pair and series
comparison still require a valid timestamp for every submission.

### E5.10 GPU memory ownership accounting

Run `python3 tools/test.py --only gpu_memory_probe --require gpu_memory_probe`.
The offline tool `python3 tools/gpu_memory_probe.py snapshot.json` uses
the normalized diagnostic schema `wex-memory-accounting-v1`, not an Apple
driver ABI. Supply a single coherent snapshot with local integer IDs:
clients [{id}], contexts [{id, client}], queues [{id, context, client}],
and allocations [{id, bytes, queues}] (queues is a list of queue IDs).
A queue is resolved only when its declared client agrees with its context
and the client is present. Each allocation is counted once; multiple queues
of one resolved client are grouped, multi-client allocations are shared,
and any unresolved link leaves the allocation unattributed. Duplicate IDs
and links, invalid schemas, excessive input and aggregate overflow fail
closed. Invalid byte sizes are counted separately. Client IDs are replaced
by local ordinals in the report; these are not stable across captures.

Host-only tests exercise the actual accounting, registry parser,
time-series analyzer and CLI, including conflicts, missing links, shared
allocations, duplicate observations, failed captures, bounds and redaction.
These are synthetic allocation graphs and registry text, not live ownership
evidence.
Observed bytes do not establish physical residency, GART usage or complete
per-process VRAM; shared bytes are not duplicated in exclusive totals.
The optional macOS collector samples `ioreg -r -c IOAccelerator -d 1 -l -w0` without
changing system state. The live collector uses the qualified executor (Python
3.13+ on macOS). It bounds the combined stdout and stderr of each subprocess
to 4 MiB while reading. Overflow terminates the process group and leaves a gap
without parsing a partial snapshot. The host regression substitutes an output
producer at launch and checks that the next scheduled sample still runs.
For example, `python3 tools/gpu_memory_probe.py
--collect-duration 600 --interval 5 --output memory-series.json` captures
with a ten-minute monotonic capture budget (no new capture starts at or after
its deadline; each subprocess timeout is capped by the remaining budget and 15 s).
Slots that pass during an earlier capture are skipped and counted in
`skipped_schedule_slots`. The next reading follows the original schedule, and
deltas use the actual elapsed times of adjacent observations.
Late results become gaps. OS process creation/cleanup, scheduling and final JSON
serialization may exceed the nominal duration; this is not a hard real-time
process deadline. It discards the raw registry dump and writes only UTC/elapsed
capture times and matching counter values. A delta is calculated only between
adjacent successful samples with exactly one valid occurrence per capture;
duplicate matches, high-bit values, missing properties and failed captures
remain explicit and do not become zeroes. The collector does not establish
accelerator identity, allocation ownership or causation, and it cannot be run
by the host-only test suite. No memory allocation policy, eviction or kernel
changes are included. Existing queue-trace and memory-layout guards remain
unchanged; native ownership/lifetime validation is still pending.

### E5.11 bounded flight recorder core

Run `python3 tools/test.py --require xelp_flight_recorder --require xelp_flight_recorder_mutants`.
The standalone C++ header uses compile-time fixed capacity (1–1024 entries),
value-only event kinds and caller-supplied monotonic timestamps. Disabled by
default; explicit reset enables and clears history. A full buffer overwrites
the oldest event and reports the number lost; indexed reads are chronological.
Freeze preserves the recent history until reset. Invalid event kinds and
backward timestamps cannot change the buffer. No dynamic allocation, I/O,
pointers or process identifiers are stored as event payloads.

The CPU test automatically discovered by the runner exercises the actual
header under address and undefined-behavior sanitizers, including disabled
state, reset, wrap, single-slot capacity, freeze and rejected input. The
registered semantic-mutant test requires real assertion failures when
chronological ordering or freeze protection is deliberately broken.
Conceptual references: [Linux tracing ring-buffer design](https://docs.kernel.org/trace/ring-buffer-design.html)
and [Mesa hang debugging](https://docs.mesa3d.org/graphics-debugging/debugging-misrenderings-crashes.html).
No third-party recorder implementation is copied.

This core is not installed or called by the kernel yet. It requires a
single owner or external serialization, a verified timestamp source and
an approved export contract before wiring any runtime producer/consumer.
No IRQ safety, concurrent writers, kernel dump persistence, live collection,
or performance overhead measurement is demonstrated. No additional boot
arguments or default driver behavior changes are introduced.

### E5.12 read-only installation preflight

Run `python3 tools/test.py --require install_preflight`.
The offline tool `python3 tools/install_preflight.py config.plist --darwin 24.6.0`
checks the standard post-install OpenCore configuration documented in the
README and [AMFIAnchor OpenCore instructions](https://github.com/b00t0x/AMFIAnchor#install-with-opencore).
The caller explicitly supplies the target Darwin version, within 20–25.
Enabled canonical top-level kext names are filtered by architecture and
inclusive kernel bounds. Report missing or duplicated required entries,
Lilu/anchor/injector ordering, incompatible WhateverGreen coexistence,
AMFIPass ordering and departures from the documented boot arguments and
SIP setting. These are configuration findings, not proof of boot failure.
Custom injectors, renamed bundles, installer profiles, NVRAM overrides and
actual bundle versions/identities are not validated. No personal config
fields, serial numbers, filenames or raw arguments are printed.

An optional `--backup-config backup.plist` checks a separate readable
configuration with the same policy; it rejects the same file (including
aliases). It does not create or validate a full EFI backup or restore it.
Exit 0 means no known findings in the supplied configuration(s), 1 means
findings, 2 means invalid or unavailable input. Eight host-only tests
exercise the actual parser and CLI. Input is bounded and no configuration
or EFI files are written. Before installation, separately verify the full
backup, matching OpenCore ocvalidate, bundle files, Lilu version, Graphics
payload, hardware identity and DVMT. Existing build-time Compat ABI/export
checks, x86_64 packaging and dSYM UUID checks remain mandatory and unchanged.
No new native ABI support or hardware bootability is established.

### Enhanced quality gate (initial scoped baseline)

The mandatory `Test and build` job runs Ruff 0.11.13 (F63/F7/F82: selected
Pyflakes correctness rules) on E5 Python probes and tests, actionlint 1.7.11
on ci.yml (workflow validation only; external shellcheck/pyflakes integrations
disabled), and the runner's Homebrew LLVM 18 Clang-Tidy on
tests/xelp_flight_recorder.cpp, including the recorder header. Clang-Tidy
uses the checked-in analyzer/bugprone subset with warnings as errors;
the same host fixture is compiled with strict warnings. Configuration files
provide formatting defaults; whole-tree formatting is not enforced or
applied automatically. Extend the scoped checks as new code is introduced.
The runner image is not a pinned compiler build; log actual tool versions.

The `kext_build_symbols` host test checks the builder's lifecycle symbols
and forbidden imports against recorded `nm` output. The `kext_package` host
test checks archive validation and publication with a synthetic bundle. It
checks that changed executable or plist copies preserve an existing archive,
and that a concurrent publication does not change the reported archive digest.
CI repeats both with Python optimization enabled.

The CPU test runner still executes its full default suite and explicitly
requires every E5 registered CPU contract (including shared restoration,
flight-recorder semantic mutants and installation preflight). Existing
ASan/UBSan host fixtures, Metal Swift compilation and self-test, DEBUG/RELEASE
builds, Compat ABI/export checks and packaging checks are retained.
Optional native donor modes still require exact inputs and report omissions.
The initial quality gate neither statically analyzes the complete kernel nor
validates Swift style, hardware behavior, native ABI execution or Metal 3.
Do not claim CodeQL, SwiftLint, Cppcheck, or other tooling is enabled until
its own configured workflow actually executes.

## Maintaining test contracts

`tgl_iosurface_abi_install` exercises the production IOSurface ABI installer
with modeled Lilu writes in normal and `NDEBUG` builds. The accelerator's
plane-count and pixel-format loads must be installed before the YCbCr matrix
route. Both accelerator and framebuffer admission require joint readback. The
test injects silent and reported partial writes, foreign bytes, failed
restoration, stale readback, wrong donor windows and unsupported host layouts.
Clean rollback permits a fresh attempt. The Sonoma and Tahoe bridge execution
tests independently retain the native matrix and branch coverage.

`xelp_video_irq_native` exercises a fresh VCS or VECS timeout while a peer
has reached 100 ms backoff. Both retry backends must schedule the new
obligation at 1 ms, including when a late peer completion is consumed by
the same hard IRQ or leaves a stale timer from an earlier pass. The test
also covers a new timeout discovered during a retry and an IRQ while the
callback is acquiring ForceWake. The existing per-selector time, poll and
identity bounds remain active. The measured interval is the modeled
schedule request and says nothing about kernel timer latency.

`tgl_h264_pitch_install` exercises the production opt-in SurfacePitch installer,
candidate admission and Graphics receipt with 224 failure/retry scenarios in
normal and `NDEBUG` builds. An owned partial jump may be restored with at most
two checked attempts; a failed restore or foreign bytes keep admission closed.
The fixture covers all 196 partial-prefix/restoration combinations, observes
bounded retries, preserves foreign changes, and requires four semantic mutants
to fail for their intended reasons. A compiler or sanitizer failure does not
count as mutant detection. Lilu writes are modeled. The separately required
`tgl_h264_surface_pitch` replay still qualifies the exact Tahoe accelerator/VA
producer and executes the installed decoder; this recovery change adds no
codec or per-frame acceleration capability.

`display13_surface_owner` extracts the production `Display13SurfaceIO` adapter
and runs the real surface inspector. A descriptor, mapper policy, manager or
task change during the GGTT walk must invalidate the result; final readiness
cannot replace the backing identity against which the PTEs were checked.
Stable backing and a fresh inspection of a valid replacement remain admitted.
The same native adapter verifies all 8,160 PTEs of a 3840×2160 tiled BGRA
fixture with one BAR address lookup and rejects corruption in the last PTE.
The fixture retains six mid-walk changes and four entry refusal classes with
active normal/`NDEBUG` checks and ASan/UBSan. Native object storage and MMIO
are modeled; this does not establish allocator lifetime or physical scanout.
The same mode executes the complete memory inspector and the real hard-IRQ
association consumer. Failed requalification withdraws the retained framebuffer's
published scanout identity even when failure precedes the PTE walk or successful
proof publication is disabled. Thirteen failure classes and invalid/peer pipe cases
verify that an obsolete proof is unavailable to IRQ consumers, peers retain
their proofs, and successful fresh validation can publish again. Withdrawal
does not free backing or replace the native retirement/fence protocol.
The final native-base check and complete VBL/IRQ wrappers are also composed:
48 cases exercise failed final setup or backing requalification, VBL enable
and disable, both native lock modes, three pipes and shared GT/no-GT dispatch.
An unpublished surface on a structurally valid, retained, admitted active
path can only have its own VBL masked; a requested enable remains unavailable.
The real handler scope and DE consumer must still deliver pending peer VBL,
flip and DSB events. Exact writes preserve all peer masks and pending status,
the shared master, and the selected pipe's flip/DSB events. Sixty negative
ownership, topology and mismatched-publication cases retain rejection, and
eight power/readback failures preserve the original fault semantics. Native
dispatch and lock ownership are modeled, not kernel scheduling or IRQ timing.
The complete scanout-allocation producer and native FB/path/plane/port binding
are composed with those consumers as well. Forty-eight initial-activation
cases publish retained ownership and IRQ admission through allocation before
the target bank is armed: both initially powered/configured and initially
unpowered/unconfigured targets preserve the active peer after final setup
rejects their proof. Peer VBL disable/enable and repeated global enable still
work without indirectly arming the rejected target, before a new peer edge
reaches native dispatch. Twenty-four further cases reach the same refusal through
the real `parkStoppedPipe` operation, and 24 valid controls still reach
`extendActivePipes` after a matching proof. An unarmed bank is refused without
writes or pending-status acknowledgements; live IER/IMR must show no enabled
source when powered. Seventy-two boundary cases preserve rejection of active
or foreign sources, inaccessible reads, sticky faults, quiescence and blocked
pipes, and prohibit target-bank reads while its power well is unavailable.
The original negative with a cleared software active bit and still-enabled
hardware IRQ sources remains a failure; software inactivity alone is no proof.
Twenty-four global rearm cases recover a qualified running peer while leaving
the refused, never-armed target physically masked. These replace the blanket
unavailable expectation for that valid partial-recovery contract. The direct
IRQ fixture still refuses an already-armed withheld target, an unsafe bank,
or power-loss recovery without a valid running peer. Fresh enable and
power-loss/pending restore preserve target masks and pending status; a real
peer VBL request acknowledges only the VBL event permitted by its existing
contract before other pending events reach native delivery. Event injection
preserves the DSB enable bits, which ordinary rearm must independently verify.
Forty-eight further cases admit a third framebuffer through the real path,
backing and allocation producer, then arm its bank through VBL. The native
disable/enable wrappers create `rearmPending` while all transcoders are stopped;
only one peer subsequently resumes. A retry without power loss must retain
the other stopped-but-armed bank, its VBL choice and pending flip/DSB delivery,
both with and without a withheld backing. It must not reset armed bookkeeping
as though display power had been lost or reprogram the unrelated masked target.
Thirty-two DSI-first controls cover pipe A resuming before a qualified B/C path,
both native VBL lock modes, shared GT, ordinary/cold restoration and a pending
retry on an already enabled owner. Extracted IRQ blocks from `quiesceDSIPath`
capture the enabled owner, validate and mask the master, park the stopped bank
with the real handler/E08 inputs, then restore the captured master and enabled
state through readback. Warm resume retains this owner. Cold controls use the
real disable/deferred-enable wrappers before the modeled power-restoration
boundary. The actual `resumeDSIPath` IRQ admission guards run before any modeled
panel restore, followed by its real master restoration, IRQ decision and cleanup.
Four separate warm-disabled controls require rejection without writes or ACKs;
a semantic mutant that bypasses both warm ownership guards must fail in normal
and `NDEBUG`. Cold runs first so a regression failure identifies its real
deferred-rearm producer before the defensive pending-retry controls.
A real VBL request then activates B/C without masking the shared master or
touching A's IRQ masks and pending IIR/DSB status, and the production IRQ collector
forwards A's events to the native-dispatch boundary. Completion status stays
owned by the native completion handler. Panel/clock/cursor operations and the
outer lifecycle qualification remain modeled boundaries; these controls do not
execute complete quiesce/resume functions or validate physical DSI hardware.
The publication interleaving check observes both proof and refusal-mask state at
the arm write; a semantic mutation of only the refusal-mask ordering must fail
in normal and `NDEBUG`. Cold VBL controls remove the hardware enables while
retaining cached ownership, so ordinary retained rearm cannot pass as cold restore.
Twelve replacement controls
require a complete stolen-pool proof on the same retained framebuffer before
clearing its prior native refusal, and two no-native GOP controls preserve
existing admission. IRQ rearm consumes only per-pipe producer state under its
native lock; it never dereferences peer framebuffers.
The full Setup wrapper, including preflight, modeled native callback, nested
allocation and final proof, executes as well. Thirty initial/retry intervals
keep implicit peer activation withheld through native and pool base rejection.
Twenty-four synchronous controls exercise native backing, a proved stolen
pool, a different allocation published by the real routed producer and two
simultaneous setup holds. They observe the target VBL enable and disable
before the native callback returns, repeat disable afterwards and preserve
the peer. Twelve late-rejection cases first accept that synchronous request,
then reject the final native or pool base and retire only the target VBL.
Sixty negative cases retain refusal for an invalid/stale framebuffer, record,
base or slot tuple, old publication without explicit validity, a zero pool
tuple without proof, a missing setup thread, a genuinely different host thread
and a real failed backing inspection. Twelve recursive native/pool setups
preserve the outer transaction token and thread while honoring both inner and
outer synchronous VBL requests. A local valid request can exclude only its
own temporary hold; it never clears the global hold or a failed-proof mask.
Six two-thread cases compose the real inspector with a peer arm operation:
publication/withdrawal and IRQ programming must share one exclusion domain.
The distinct `display13_surface_owner_tsan` registry mode runs this host
synchronization boundary with GCC ThreadSanitizer. It requires Linux and the
explicit `--thread-sanitizer` opt-in; select and require it with
`python3 tools/test.py --only display13_surface_owner_tsan --require display13_surface_owner_tsan --thread-sanitizer`.
Missing either prerequisite is a visible skip and a failed required mode.
Engineering Quality uses that command and retains its separate `results.json`
and fixture log; it is not an additional execution in the main CI report.
The original `display13_surface_owner` mode keeps ASan/UBSan by default.
Both modes run normal and `NDEBUG` configurations with every check active.
These tests do not claim detection of arbitrary native-field changes outside
those hooks, absence of a wait in an unavailable native Setup donor, kernel
scheduling, or full DSI-resume execution. The synchronous controls require the
observed request to be serviced before the modeled callback returns. DSI publication/retirement adapters
and their rollback tests cover the corresponding refusal-mask producers.

`display13_retirement` composes the real stopped-free, path and controller
retirement adapters with the memory inspector's extracted production finalizer.
An injected failed GGTT result must withdraw the retained proof even when the
caller suppresses successful proof publication with `publish=false`; backing and path
remain retained, and neither the native allocator nor path disposal may run.
The separate allocator no-progress case must reach that callback once after
withdrawal and retain the backing. A semantic mutant makes failed withdrawal
incorrectly depend on `publish` and must be detected in normal and `NDEBUG`
configurations, alongside the existing publication/retirement mutants. MMIO,
the GGTT result, DBUF and native callback bodies remain modeled boundaries.
The optional exact donor replay retains its original qualification requirements.

`display13_dbuf_efficiency` checks the real DBUF power and credit-capture
helpers with active normal/`NDEBUG` expectations. Its 1,296 independent
predecessor/owned/demand cases retain the complete four-slice preflight,
per-slice ownership check, final Request/On readback and every changed
request's posting read followed by the full 10us delay. Unchanged slices
omit only the posting read for a write that did not occur: 18 becomes 14
total reads when all four requests stay unchanged. Actual primary
preparation, completion and frame-qualified retirement retain their old
allocation obligations; a subsequent call must observe power loss.
Rejected writes, final read failures and transition timeouts still refuse.
The 64 credit selection/restore combinations skip the otherwise unused
power observation only when no bank can be captured. Existing sticky
faults and unbegun state still refuse, retained pre-sleep credits and
deselected-bank trimming remain, and a newly eligible bank requires a
fresh power observation. An empty snapshot is not a power-admission proof;
discovery of unreadable wells is deferred to a consumer that needs them.
IO, serialization and hardware transitions are modeled; operation counts
do not establish physical latency or energy savings.

`display13_power_efficiency` compares the production composite output-power
predicate with the existing pipe and DDI predicates using independently modeled
register fields. Every selected port and pipe, missing logical lease, individual
request/state/fuse bit, inaccessible register, suspension and subsequent power
loss is covered. A successful composite proof reads Driver, DDI and Fuses once
each, instead of repeating Driver and Fuses. Both normal and `NDEBUG` checks
remain active. The caller still owns serialization and lease lifetime; this
stable-register fixture does not simulate physical transitions between reads or
establish measured energy savings.

`display13_power_release` executes the production PG credit-capture block with
the real native bridge release and DBUF restoration consumers. Nested PG puts
and PG0 must perform no credit MMIO; the final put still captures before any
owned well is released. Existing DBUF fault refusal, unavailable final snapshots,
borrowed power and saved sleep allocations retain their failure/ownership
behavior. The fixture counts the eliminated 2/3/4 reads for one/two/three powered
banks and runs with active normal/`NDEBUG` checks and ASan/UBSan. Object binding,
native owner/IRQ quiescence and register IO remain modeled boundaries.

`xelp_video_irq_host` checks both the acquired event and mask accesses during
VECS delivery while a VCS source is quarantined. The native IRQ fixture also
models delayed identity delivery by a peer before the scheduled retry, and
requires that the stale callback skip ForceWake and allow future retry arming.
The host fixture also requires a single mask read for a newly quarantined
source, no mask access when a peer resolves it before quarantine, and exact
mask restoration after repeated retry. An unresolved retry reads each old
source's mask once and reuses only that call's snapshot; a new obligation
and changed upper mask bits between calls still require a fresh read. The
native IRQ fixture also requires no media lock for an empty or bank0-only
master snapshot, including bank0 traffic while media waits for its timer.
Media and mixed snapshots retain the serialized latch path. These are modeled MMIO counts, not
physical latency or power measurements.

The same native fixture qualifies the four bank0 readers' complete inactive
entry predicates and return epilogues before filtering native calls by bits
0/4/15/25. It executes the original inactive branches with a null bridge and
unchanged event storage, and the original active branches against a RAM-backed
BAR. All 16 owned-bit subsets, four foreign-bit patterns and mixed media
snapshots retain the full bank argument, events, reader order and bank W1C.
A spurious master bit with an empty bank still performs no W1C. Each guarded
entry/return byte is independently mutated and must reject routing. Semantic
mutants detect lost work and redundant calls. A render-only bank invokes one
reader instead of four; absent-bit readers already avoided MMIO, so this is
a native callback-count reduction, not an additional MMIO saving. The fixture
uses qualified Clang with ASan/UBSan by default; an explicit `--compiler` and
`--sanitizer` invocation provides supplemental compiler coverage.

`tgl_iosurface_install` and `adlp_video_route_install` execute the production
installation blocks with modeled Lilu writes and independent native byte
expectations. Failed, ignored or partial writes must leave admission false
and restore all attempted owned sites in reverse order. Restoration uses a
checked byte snapshot, is bounded to two attempts per site and preserves
foreign bytes. Final readback must cover every coupled site; incomplete
restoration is reported separately from readiness. Both fixtures run with
active checks under normal compilation and `NDEBUG`, with Clang ASan/UBSan
by default and the compiler resolved through `checked_exec.find_compiler`.
The IOSurface fixture passes real installation outcomes through the production
candidate gate and native `probe`/`start` wrappers: failed installation must
reach neither native callback, while successful installation and retry retain
valid entry. It also requires its missing-rollback, foreign-byte-overwrite,
missing-joint-readback and missing-admission-gate mutants to compile and
fail with their specific semantic diagnostic in both modes; compilation
or sanitizer failures do not qualify as detection. The VCS2 fixture observes
the production rollback-property publication and a foreign change to an earlier
restored site after the last restore, requiring the final joint readback to
report incomplete restoration. Their optional GCC/UBSan invocation is
supplemental and does not replace the required CI runs.

These installation checks complement `tgl_iosurface_compression_native`,
which executes the native and replacement flag writers, and
`adlp_video_route_native`, which follows physical fuses through the native
startup/context/ring/scheduler consumers. The latter also admits the exact
Tahoe Graphics 0.4.6 SHA-256 after matching the guarded sites and replaying
all existing TGL/ADL-P engine cases. CI requires both native checks with its
pinned Tahoe donor. Accelerator admission remains covered by
`accelerator_resources`. None of these fixtures establishes concurrent
kernel patcher serialization, native page protection, IOSurface allocator
lifetime or physical media execution.

`video_decode_probe --mode software` requires VideoToolbox to report software
decoding throughout the observed session.
All modes require exactly the requested frame count: an early end of stream
or a short decode cannot qualify a longer sample, even with no decode errors. The optional `--output-format nv12`
or `--output-format p010` qualifies the requested video-range buffer type, both
plane dimensions and minimum row stride, including padded and odd sizes in
the host fixture. Run the same clip with `--mode required` to compare qualified
hardware output. Requested output layout alone leaves coded depth, decoded
pixel values and physical throughput to separate tests.

`host_console_framebuffer` runs the production IOGraphics init wrapper with
a padded console image. Native init replaces the mapping in the model.
A full span retains the exact copy or zero-fill, while a short, unmapped
or wrapping destination receives no write. Invalid source addresses and
undersized source rows receive no copy. The fixture does not establish
the format or lifetime of real firmware memory, or shutdown behavior.

`display13_dbuf` verifies that a partial allocation retains its full active
MBUS slice pair in 2×2 hashing mode, and that joined mode needs all four
slices. The power mask expands independently of the consumer and retirement
records. Peer-stop and last-consumer-stop checks protect shared-bank lifetime,
including a failed readback and preservation of inherited requests.
`display13_dbuf_setup` also runs the production pipe setup with current and
pending timings and a dual-pipe dotclock. The Display13 memory and binding
fixtures exercise the scaled logical surface at runtime and during slot 0
handoff. `display13_fb_memory` and `display13_fb_surface` model native GPU
scaling clearing during the GGTT walk while the old logical pointer is
still present. Both production inspectors must report a changed state.
Stable GPU scaling and an explicit DSI association still pass. The fixtures
model state changes between PTE reads and do not exercise actual GPU DMA.
`display13_fb_surface` additionally compares native contiguous segment lengths
with an independent page-at-a-time view of the same backing. Apple's
[`IOMemoryDescriptor::getPhysicalSegment`](https://developer.apple.com/documentation/kernel/iomemorydescriptor/1812807-getphysicalsegment)
returns the contiguous length from the queried offset; the existing caller
stabilizes the descriptor and record under the native framebuffer and display
locks. Reuse is restricted to a single inspection, with every PTE read and the
final owner, geometry and descriptor checks retained. A 22,500-page contiguous
fixture requires one descriptor query and all 22,500 PTE reads; fragmented and
partial extents, physical-address limits and 512 seeded layout/PTE variations
must match the page-wise readout and PTE order. Repeated inspections query anew.
Checks remain active under `NDEBUG`. This reduces descriptor traversal during
scanout allocation/setup/retirement checks; it does not reuse an IOSurface,
remove a transfer or establish physical latency/power improvements.
Header assertions preserve the version 1 binary layouts published as
`N97FBMemory`/`N97FBBacking` and `N97FBAcceleratorBacking`: their status fields
remain 32 and 64 bits. The enum-size analysis exceptions apply only to those
serialized fields. Four parameter-order exceptions preserve the established
project helper interfaces; their separate geometry, object-size, owner and
address-bound checks remain active. Other analysis checks remain enabled.
The `display13_wm` cursor-trigger cases verify pre-flush intent and the cursor
state inherited by subsequent updates. A valid, same-pipe CURBASE packet
supersedes earlier direct cursor intent. An ordinary update may omit the
CPU cursor snapshot, power-well and CURBASE observations in this case.
A peer-pipe packet cannot supersede it. Full observation remains mandatory for WM ownership or trace,
and rejecting a malformed packet still forbids publishing its intent. A
discarded packet list also skips the snapshot and observation when there is no receipt
consumer, even if a valid primary packet preceded the error.
The fixture models the register read and runs the packet decoder used under
the native framebuffer and bridge locks. It does not run native scanout.

`display13_wm_arm` runs the production transaction through flush dispatch,
latch-result handling and the DBUF retirement helper. Withdrawal, replacement
or migration at either lock boundary must leave peer work intact. The fixture
also checks native fallback, wake invalidation, undrained or malformed packets,
unavailable latch proof, DBUF readback failure and the cursor intent inherited
by the next update. The callback, latch outcome, lifecycle transitions and
registers are modeled. Registry diagnostics, donor execution, concurrent kernel
scheduling and physical latch/scanout require separate evidence.

`display13_wm` tests the physical line-time readback and VBlank
deadline separately from the scaler-adjusted CDCLK budget.

`tgl_h264_surface_pitch` requires both exact Tahoe Graphics 0.4.6 binaries
(`--accelerator` and `--h264-va`) and x86_64 Python. It verifies their SHA-256,
audits the VA PatchList producer, then executes the actual native kernel
decoder and installed bridge in process memory with modeled resource lookup.
The unmodified decoder reproduces double pitch. The patched decoder preserves
the sideband input, other opcodes/directions/shifts and already-clear bases,
including the expected MFX DW3 from decode and VCS PAK. It also exercises
length, symbol, installed bytes, opt-in, PCI identity and partial-write/restore
guards. It also checks the v1 receipt from the production admission branch for
compatible and incompatible requests, successful installation, failed
installation and failed restoration. This replay does not execute the VA encoder, measure VideoToolbox
output or exercise macOS kernel write protection.

`wxge_surface_pitch_receipt` verifies the fixed little-endian IORegistry
format, boot request state and build provenance fields using the production
encoder. `compat_exports` also runs the accepted plugin callback and receipt publisher against a modeled IORegistry, checks inactive and
requested states, and verifies that the ABI1 consumer still activates.
Actual IOKit publication and accelerator execution require macOS.

`tgl_csb_integration` executes the production CSB recording and selection
across the 32-bit legacy counter boundary. It also runs the production wake
and GPU-reset entries with modeled ring I/O. A stale or unbound streamer
cannot write either pointer, touch HWSP, replace the registered owner or call
native reset replay. The registered streamer can reset and replay normally.
Failed ring initialization on that path still stops replay. This fixture
does not establish native serialization or reproduce a physical stale wake.
Its LOAD and submission scans use modeled publishers advancing the counters
while readers select already published entries. `tgl_submit_history` checks
that partial no-fault copies leave the receipt invalid, with no incomplete scalar or pointer traversal,
and that render ACK cannot authorize a capture when MMIO returns all ones.
These checks model memory and callback leaves and do not reproduce a GPU hang.
`display13_scanout_observer` runs the production read-only sampler with modeled
MMIO and no-fault copying. Only complete samples whose GGTT translation still
matches publish pixels. The fixture checks a partial copy, a PTE change during
copying, stable samples and mappings that cannot contain a full 64-bit PTE.
It also rejects a pitch that cannot hold the configured plane row and clears all
pixel payloads if the plane geometry changes during the capture.
It does not run on a physical framebuffer or prove that an admitted BAR can
change length.

`tgl_rps_notify` runs the production callback through sentinel fallback,
preserving the native status and outputs, with valid idle and RP0 controls.
It also checks the encoded result and whether the V3 policy flag was read for
ordinary demand, explicit boost and capped demand in each policy mode. The
fixture does not measure GPU frequency, power or latency.

`tgl_recovery` runs the production wrapper and helper against ABI-matched
reset, scheduler, event-machine, submit and wait callees. The exact TGL donor's
successful non-render branch provides the increment/submit/one-second wait
sequence; only Blit uses it here. For other engines and failed resets the ICL
single-pass ordering and accounting remain mandatory. The fixture checks the
real affected channel, two reload points, raw timeout polarity, no stamp on an
absent affected channel, bounded call counts and published outcomes. Semantic
mutants exercise lost or duplicated work, erroneous gating and failure effects.
This CPU check does not execute the donor's callback bodies, Lilu installation,
IOAccel locking, GPU execution or stamp retirement. The exact donor guards and
an observed live recovery are required at those boundaries.

`tgl_reset_poll_native` executes the production installer, naked bridge and
bounded full-width GDRST helper inside the fixed TGL reset body. It preserves
native scratch writes, forcewake release and context-replay/false exits, checks
the VECS bit above bit 7 and detects timeout, truncation and cleanup mutants.
MMIO acknowledgement, time/forcewake and the scheduler replay leaf are models;
this does not establish electrical reset or GPU progress.

`tgl_ccs0_forcewake_native` uses the SHA-256-pinned Tahoe Graphics 0.4.6
accelerator and x86_64 Python. The original donor reaches the shared diagnostic
tail with zero CSB base and releases ForceWake without acquiring it for CCS0.
The candidate redirects only the CCS0 dispatch slot to the native unavailable
return. It executes `doHangAnalysis` through the per-engine decision, including
the RCS and VCS2 consumers and the final signature callback. It also executes
`encodeDebugInfo` through the `Triage` property write. The original encoder
serializes eight freshly collected GuC words and a fixed RCS section, even
after unsuccessful collection. The candidate retains the common words and
publishes the RCS section only after successful RCS collection in that call.
The controls seed old data, vary engine presence and use an unavailable RCS
return after a successful report. VCS2 success cannot validate RCS data.
Changing either native formatting loop bound must refuse installation before
writing. The eight GuC words and 66 RCS words must agree with the advertised
byte counts in the Triage header.

The replay checks the full dispatch table, donor signatures, no MMIO for
CCS0, balanced native calls, ignored/partial writes at every site and verified
restoration. The production admission block uses the real CPU profile
selector with modeled loader prerequisites. A failed restore publishes
`TGLCCS0DiagnosticWakeRollbackFailed`, rejects accelerator admission and clears
the blit replay target. The replay models ForceWake, BAR memory, formatting
and IORegistry. Native writer serialization, kernel write protection, live
report handling, RC6 and physical recovery remain separate evidence. Credit
to coolchenK for the finding and dispatch approach, and 91270 for the shared
tail analysis. [Upstream #298](https://github.com/b00t0x/WhateverXe/issues/298)

`tgl_recovery_native` takes `--accelerator` and `--ioaccel`.
The accepted Big Sur through Tahoe originals execute eventTimeout, FIFO restart,
diagnosis selection, native stamp resubmission, stamp comparison/deduplication,
fence notifier/list retirement, the real BlockFence client payload callback and
the synchronous finish_fence_event caller. Native IOAccel owns the synchronous wait, its shared
cache writeback, interrupt deregistration and wait-time accounting. The replay
checks both an already-reached target (zero wait time) and a normal arrival
inside the wait (the same duration reaches both reporter channels). It also
checks late fence retirement once and a subsequent normal submission. For Compute, the native watchdog
progress check cancels a stale restart before the engine halt and admits a still-stalled channel.
The exact timeout routine returns the affected channel to FIFO while RESET_CTRL
indicates readiness. The device model clears that hold on an acknowledged
domain reset and retains it on an unacknowledged one. Neither readiness nor
the scheduler returning to the running state delivers a pending client fence.
Compute and media run the donor's beginReset, ring rebuild, updateRingTail,
endReset, descriptor selection and SQ/LOAD stores into RAM. The output records
both the command producer's tail and the context image tail after restart.
Dropping LOAD or clearing the force-restore flag must fail before any stamp
is supplied. CPU submission does not establish GPU execution.
The notification cases take hardware stamp arrival as an independent input,
using the address and value decoded from Compute PIPE_CONTROL or media
MI_FLUSH_DW. Kernel scheduling/locks, VM mappings, forcewake, interrupt
delivery, diagnostic report publication, idle accounting, DMA and normal
scheduler enqueue capacity remain modeled. An observer bounds the native
pending-wait case in a child. A permanently missing stamp can leave callers
waiting. The retained state does not establish recovery, safe teardown or idle.

Apply these rules to implementation changes and test additions, corrections,
merges and removals. An existing passing test is not an approved specification.
The [check inventory](#independent-expectations-and-boundaries) describes selected
checks; it is not certification of every assertion or of the entire suite.

Before a change, identify the intended behavior and retained behavior, then
choose the production paths and tests needed to protect them. Keep a short
description near the test, in this document or in the change description:

| Record | What to identify |
| --- | --- |
| Contract and basis | Accepted capabilities, required effects, owner/order/failure rules; specification, reference implementation, exact donor caller/consumer or immutable positive history |
| Tested path | Production entry, input producer, state propagation and consumer; explicitly modeled prerequisites and hardware/OS boundaries |
| Counterexamples | Invalid rejection, missing work, wrong delegation, duplicate effects or another plausible error that must fail; valid inputs and meaning-preserving variations that must still pass |
| Execution and limits | Required modes/inputs, tested source and result locations, omitted paths and conclusions the check cannot support |

Reuse an existing description when it still applies. Do not create a separate
form for every assertion or copy implementation conditions into an oracle.
Synthetic cases need a contractual basis; retained readouts need provenance.
Capacity, bit position, OS metadata and layout should vary independently where
the consumer contract allows it. Previous positive inputs remain independent
protections; previous negative inputs must not freeze an admission limit.

WEX owns the required adaptation for target Xe-LP devices, including reused
native paths. A branch declining work must reach another correct WEX handler
or a native path expected to work for a stated reason. Preserve shared handling
for the same contract and split confirmed differences. Test both responsibility
gaps and wrong backend selection. Mismatch with an observed configuration,
resource tuple, build metadata or fixture size alone is not a rejection reason.
Preserve actual ownership, input-safety, ABI and fixed-donor identity guards.
If a required operation or ABI cannot be established, keep the corresponding
consumer unready and record the missing capability. Refusal is not completed
support for that capability.

Use real production code for the dependency decisions and state propagation
being tested. A direct helper check does not prove its caller reaches it.
An explicit `true` prerequisite is still a model assumption: identify how the
real producer establishes it and test the connection where required. Do not
auto-enable fields or dependencies discovered in production source. Check the
effect at the consumer, including failure, retry, reentry and missing events
where relevant. A successful return or internal ready flag need not mean that
the requested work occurred. For shared notifications, model native ownership
and delivery as well as WEX calls.

On failure, compare both the test model and production against the independent
contract. Fix the incorrect side, which can be both. Distinguish fixture API
updates from changes to expected behavior; record the basis for the latter.
Do not delete a valid input, add a success stub or skip a mode to make a known
defect pass. Do not restore an obsolete candidate policy merely for an old test;
establish whether its original requirement was valid and where it is protected.
If the contract remains unresolved, keep that uncertainty visible.

Before deleting or merging tests, identify each useful contract, boundary and
counterexample and where its protection remains. Move unique protection first.
Keep useful structural lint labeled as such; neither test counts nor source
spelling can substitute for behavior checks.
For important contract changes, demonstrate a relevant semantic fault failing
at the intended behavior assertion. Reuse suitable existing counterexamples;
extraction/compile failures are not evidence of detecting the intended defect.
Do not require a global mutation score or a new framework.

Register new scripts and modes in `tools/test.py`, with distinct job names,
required inputs and correct kinds. Shared helpers need registered callers.
Run the modes required by the affected contract with `--require`; the default
CI command does not supply optional original inputs. Registration completeness
does not prove requirement coverage. Keep per-run failures and omissions,
including when a later run resolves them. Combine complementary runs only when
their source, fixtures and input contracts correspond; do not select passing
fragments to hide unresolved failures. Update the relevant descriptions when
contracts, boundaries or modes change. Report those boundaries, required-mode
results and limits before aggregate counts, and keep build and hardware claims
separate from CPU assertions.

## Selecting and requiring checks

```sh
python3 tools/test.py --list
python3 tools/test.py --only profile_admission --only display13_power_dispatch
python3 tools/test.py --accelerator /path/to/AppleIntelTGLGraphics --only tgl_gt2_urb_native --require tgl_gt2_urb_native
```

`--list` includes modes whose inputs are absent. `--only` is repeatable and
accepts shell-style patterns; quote patterns to keep the shell from expanding
them. `--require` also selects its matches and makes missing inputs a failure.
Default CPU checks can succeed with optional binary checks skipped. The result
records those omissions; that success must not be described as binary replay.
The `binary-check` kind means an original input was supplied. Individual
checks may validate bytes, execute selected instructions, or both; it does not
mean that the complete original driver executed.

Each invocation creates a new directory under `build/tests/run-*`, or uses the
new directory supplied with `--output`. Each job has its own `test.log`.
`results.json` records passed, failed, skipped and not-selected jobs. Core C++
jobs with the same stem as a Python adapter have an explicit `_cpp` suffix;
both run and neither result overwrites the other. `fully_executed` refers only
to this job inventory, never to hardware/function coverage.

Compile and execute stages are distinct for direct C++ jobs. Python replay jobs
report a script stage; their inner extraction/compiler/runtime diagnostics are
in the log, rather than being classified from a return code alone.

The original Apple inputs are optional, local and untracked. Use the exact
inputs accepted by each replay. Kernel and host modes also need Lilu HDE via
`--hde-source`. Do not put Apple driver files in this repository or public CI.
Additional modes declare their inputs explicitly: `--linux-tables` accepts
`intel_ddi_buf_trans.c` for the DKL coefficient oracle; `--ccs-records` accepts
retained JSON `records` with `after.aux` and sixteen `after.words` for an aux-state
reproduction; `--pcode-donor` supplies the distinct original required by the
eDRAM diagnostic. Its audit copy stays in that job's output and is not deployable.
The outer-ring check uses current production source unless `--outer-source` is
explicitly supplied. These input identities do not restrict runtime OS updates.

Every standalone Python script has an enumerated mode. `production_source.py`,
`pmap_kernel_contract.py` and `compat_test_support.py` are shared helpers exercised by registered callers.
The registry contract checks that newly added scripts are not silently omitted.

## Independent expectations and boundaries

| Check | Expectation and source | Boundary and exclusions |
| --- | --- | --- |
| `compat_exports.py` | Fixed `c004fc1a` donor imports, native DSB caller/field producers, mapped-memory extent, contiguous Gen12 PTE address encoding, DSB manager dispatch and zero-success return | Compiles the complete Compat translation unit with kernel/IOKit boundary mocks, retaining export asm names. Executes MMIO, DSB allocation/zeroing/PTE installation/publication, failure/retry, clock and lifecycle. Hardware DMA, the system mapper and actual DSB queue execution are outside this check |
| Graphics activation (`compat_exports.py`, `host_publication.py`) | Either component alone must preserve firmware graphics; native drivers may start only with an active, compatible WEX plugin. Activation ABI 1 is a runtime registry token, independent of EFI/AuxKC linking | Executes the actual accepted pluginStart body, token publisher and complete Compat start consumer. Missing, malformed and incompatible tokens reject start. The early callback may copy read-only firmware facts after PCI publication; it must not initialize/configure the GPU. Actual host dispatch ignores unrelated notifications until a Graphics image arrives, then initializes once. Lilu's shouldLoad decision, OSKext dependency failure propagation, AuxKC construction and GOP scanout require separate loader/hardware validation |
| `firmware_readout.py`, `firmware_panel_identity.cpp` | Intel OpRegion mailbox 5 and Linux v6.12 `intel_bios.c` BDB 41/42 PNP identity: exact-date match precedes an undated match; no blind profile-zero fallback. Identical child records have the same ownership; conflicting records do not | Actual early acquisition, inline/external VBT, owner cache, wiring, PPS delay and PWM consumers. Explicit indices and LFP2 are retained. Equivalent consumed facts remain usable without claiming an index; divergent candidates, malformed pointers/EDID and conflicting children cannot supply panel routing. Mapping and MMIO are modeled. Snapshot loss, foreign ownership and disconnected EDID mutations fail. Physical mailbox availability and output remain hardware boundaries |
| ADL-S initial panel mode (`adls_panel_pwm.py`) | Fixed donor reset starts Combo mode0 before mode1 publication. The bound internal panel, controller/access association and PG1 witness independently establish PWM ownership | Production LightUpEDP wrapper captures PWM in mode0/1, then delegates once. Native mode checks the reset producer and executes the PWM tail for the first mode0 cycle and subsequent mode1 cycles. Restoring mode1-only admission fails semantically. No claim of a complete ADL-S cold engine reset or physical panel training |
| Deferred Display13 clock (`display13_training_frontend.py`) | Exact donor stop caller defers clock removal until DDI buffer/transcoder stop. Reentry with the same owner/value is the same pending operation | Actual deferred request and stop consumer with the real power bridge and mocked MMIO. Identical repetition stays pending without a fault; conflicting values stay suppressed without overwriting the request; running DDI prevents clock removal. Physical disable timing remains outside the model |
| `compat_producer.py` | Immutable ABI3 binding and port modes from the exact donor/Compat contract. Legacy ABI3 rejects a nonzero Alt mask | Real WEX bind, port state, direct HAL mode and both HPD dispatchers. A mixed eDP/TC board retains its panel path when a TC hook is absent and uses the same pinned provider after the TC path becomes available. A pre-Alt provider gets the representable subset. Complete Compat is executed. Native state/HPD leaves, hook installation and hardware are boundaries |
| `display13_tiling.py` | Shared IRQ/power/clock and multi-output retirement precede native startup. The firmware transcoder identifies the boot output | Actual start prelude, provider properties and deferred boot selector. A missing TC hook permits eDP boot and blocks fixed TC boot before TC capture; restoring it reaches the existing handoff. DP-alt GOP stays unqualified. Readout, final boot-memory preparation and native start are boundary models |
| Display13 boot link depth (`display13_linear_dp.cpp`, `display13_fb_memory.cpp`, `display13_boot.cpp`) | Linux v6.12 `i915_reg.h` TRANS_DDI_BPC encodes 8/10/6/12 bpc as 0/1/2/3; lane width is a different field. The four-byte RGB plane does not require an 8-bpc output link | Actual source readout, plane conversion, GGTT backing inspector and multi-output parking retain the firmware depth. Reserved depths fail before writes/PTE reads; drift is refused. This preserves a firmware link, not HDR or native deep-color modeset support |
| `display13_boot_handoff.py`, `display13_training_frontend.py`, `display13_sst.py` | Fixed donor `resetSoftwareState` initializes Combo mode to 0 before `setPortMode`; exact physical config, access owner and TC modes remain required | Production setup-workloop -> SST selection -> boot AUX adoption -> port stop/re-enable, and training wrappers. Prequalified framebuffer memory and provider IRQ registration are boundaries. `display13_sst_native` checks producer bytes and replays existing native port operations; full native startup and physical link training are outside the model |
| `display13_boot_handoff_native`, `display13_boot_resource_native`, `dsi_aperture_adapter` | Same wired port, matching or incompatible stream. Same GPU base, initial linear or subsequent tiled owner. Partial last page must belong to the pool and BAR. | Workloop adoption, actual mode decision, donor comparator and plane setup, accelerator layout producer and destroy, exact-length descriptor and balanced references. `dsi_aperture_adapter_native` returns the actual stolen-pool slot with a peer slot active and a client still retaining the descriptor. AUX replies, allocation and register transitions are modeled. Physical panel and WindowServer output need separate evidence. |
| Display13 retained resources (`display13_shared_restore`) | A retained PW1 request can authorize using a live clock and buffers only after their actual enable and acknowledgement bits agree. | Exercises a stopped clock with PW1 still on, an active peer, a lost slice with its request dropped, retry, and healthy retained peers. PLL, PCODE, DBUF acknowledgements and the interrupt guard boundary are modeled. |
| Display13 retained RGB SST depth (`display13_boot_handoff`, original-input variant) | On a partial mode, the MSA on the wire and the next native color plan must both describe the surviving transport depth. Display13 PIPE_MISC encodes the output depth. | Exercises the firmware and subsequent native partial decisions, six through twelve bits per component, an already-correct live MSA with stale cached depth, delegated VSC signaling, and an unacknowledged write. The native variant executes the donor mode comparator and replays its PIPE_MISC write from the cached ST1 plan after simulated register loss. AUX and MMIO are modeled. |
| E6 reference color (`e6_display_quality`, `e6_display_quality_ndebug`, `display13_boot_handoff`) | CMN15F5 EDID with exact model and standard or space padding, valid checksum and 6 bpc. The CI258 ST1 plan retains its recorded PIPE_MISC precision and truncation bits. ST2 changes only the dither type on that plan. | Checks all descriptor suffix bytes, nonmatching identity, the independent CI258 register word and the full/partial modeset decision with modeled readback. Gamma integrity remains covered by `display13_color`. Optical gradients and physical Sleep/Wake require hardware. |
| `display13_boot_handoff` and `display13_boot_handoff_native` | Native DSC teardown can skip the sink or ignore a failed write. The next plain eDP link needs decompression off before training. An unreadable DSC register permits writing zero only on a direct panel, with the source stopped and an AUX ACK. | Physical Combo-panel adoption owns the next stopped plain-link DSC check independently of fastset eligibility. Source expiry, config/lock/alignment loss, AUX failure, ownership loss and a port stopped before comparison retain that duty. A stable firmware CMTG A secondary on a single internal eDP A may remain enabled when the source scanout and DSC blocks have stopped and the receiver positively advertises no DSC. Tests retain the stop requirement for an unknown or DSC-capable receiver. A fresh post-stop capability read prevents optional DSC access on non-supporting sinks; unknown identity refuses training without writing. Native DSC training retains its own consumer and the plain-link duty. The full-mode decision reaches the production training wrapper. Native mode also replays the final connector dispatch in `hwSetMode`, patched `LightUpEDP`, `disableDisplay`, sink DSC writes, and the native port and Combo clock bodies through their production adapters. It checks failure before scanout, ordered shutdown, restored power reference counts and clock allocation, a live peer PLL, and retry through the scanout and brightness calls. The fixture models MMIO completion, power callback environment, AUX replies and electrical training. |
| `display13_clock_runtime.py` | Cold CDCLK has no live consumers; all powered planes/cursors/DSB/transcoders must be stopped under the display owner lock and IRQ guard. A caller-owned FB mutex must not wait for a potentially dependent workloop gate | Actual dual-clock dispatcher, IRQ guard and clock state machine with MMIO/mailbox/locks modeled. Gate contention, clock publication, no-write refusals and partial-write IRQ containment are checked. Active-clock success certificates and real scheduler races are outside this fixture |
| `display13_panel_runtime.py` | Fixed donor `LightUpEDP` powers the panel before clock setup/training. Linux `intel_pps.c` and CNP PWM use PCH rawclk, independent of CDCLK | Actual panel power/brightness wrappers run with CDCLK stopped or running, retain PG1 and owner/fault guards. Native mode replays patched `LightUpEDP` into the real power wrapper; clock/training leaves are mocked there. Physical PPS timing, brightness and panel link remain unqualified |
| `provider_binding.py` | Physical owner/ABI identity, immutable binding lifetime, port record ownership and semantic transport classification | Complete Compat translation unit; preserves physical ID/spoof and ABI1 history, pinning/idempotence and foreign/stale rejection. Replaces a mirrored capability truth table and tuple-bit rejection loop with consumer capability checks and named semantic violations/positive flag variation. Does not model arbitrary kernel scheduling |
| `profile_admission.py` | Physical PCI family classifications from Linux `i915_pciids.h`, supported Darwin families and documented opt-outs; fixed mobile identities also preserve prior selections | Executes the complete production selector using real `Profile` values; checks selected backend/driver and noaccel behavior. Does not qualify physical fuses or native start |
| `tgl_display_retention` | Native Display12 HWDC6 transitions on TGL and ADL-S/RPL-S | Compares the loaded donor clock table with nine reference-clock settings. Runs the production entry and exit wrappers with modeled PLL and buffer loss, the 200 µs lock timeout, PCODE ownership, prepare and final vote failures, retained state, a released power reference, nested and negative native reference counts, and an unasserted hardware permission. Physical wake and visible scanout require hardware. |
| `dp_training_interval_native` | DP receiver capability byte 0x0e, bits 6:0 (8b/10b training) | Executes the production patch installer and the donor's base/extended selection, stack spill/reload, interval store and setupPort delay arithmetic. Covers conflicting blocks, failed extended and later base reads, neighboring capability bits and rejection of an unexpected instruction site. AUX transactions are modeled. |
| `xelp_video_irq_native` | Gen11+ shared bank1 DATA_VALID/W1C and locked bank snapshot (Linux v6.12 `intel_gt_irq.c`); fixed TGL donor event tables and class-enable mask writes | Installs the production parent bank owner, executes the exact native `processInterrupts` and `serviceInterrupts`, and runs the production timer/lifecycle wrappers on boundary models. Checks VCS masks 1/4/5, VECS and bank0 peers, delayed/stalled/foreign identities, late peer dispatch, native fuse-driven enumeration rejecting an absent foreign consumer, bounded quarantine/retry, mask restoration, delivery across disable/re-enable on both the permanently attached private timer and the thread call used if attachment fails, a retry crossing stop during forcewake, late bank0/bank1 IRQs during disable, and native class enable when neither retry source can be prepared. Semantic mutants detect lost obligations, wrong or absent consumers, missing ACK, an unmasked storm, lost retry delivery, lost fallback scheduling, retry/IRQ admission after stop, and acquisition of the native accelerator gate during lifecycle. The latter is forbidden by the native stop/GART-collector lock order; retry uses a private WEX loop or a serialized kernel thread call. Lilu byte routing, electrical IRQ/mask behavior, workloop scheduling and GPU waiter/recovery results require hardware qualification; no completion is inferred from a timeout. |
| `adlp_video_route_native` | TGL GT2 (48 EU) and ADL-P/U (64 EU), both 6 L3 banks, with VCS masks 1, 4 and 5; invalid fuse words and mismatched donor bytes | Uses the production GT readout, admission and patch installer with a bounded Lilu stand-in. Runs original x86 blocks from the media fuse load through enumeration, system/media selection, ring preparation, scheduler binding and EL descriptor stores into RAM. Allocation, interrupts, stamp retirement and hardware execution are outside this replay. |
| `gen12_resource_cases.hpp`, `adlp_resources.cpp`, `tgl_gt2_urb.py` | Positive resource capacities and Gen12 SSEU bit meanings; Intel TGL PRM Vol. 4 and Linux `intel_sseu.c` | Separate EU/DSS/L3 populations and position permutations; native URB stores use independent expected capacities, including eight native subslices. Unlisted encodings are not automatically negative specifications |
| `accelerator_resources.py` | Explicit capacities, forcewake ownership/readout prerequisites, resource failure visibility and refusal of native probe | Complete production profile selection, qualification, reporting and probe on the same object. Readout acquisition and other installers are explicit fixture prerequisites; their producers and the remainder of native start are outside this check |
| `host_publication.py` | Loader callback deadline, actual consumer dependency roles, IOSurface getter fields and consumer-specific use | Production host dispatch plus real surface ABI setter. Includes missing notifications, long valid lists, caller read windows and independent getter corruption. Other installers and symbol lookup are modeled boundaries |
| `display13_power_dispatch.py` | Fixed framebuffer donor `c004fc1a`: Sleep exit owns DidWake, Wake entry owns DidPowerOn, Doze exit has no DidWake | Production native power wrapper, ownership check and common notifier together; every subscriber state/order without DSI. Hardware restore and donor leaves are modeled, not a kernel scheduler |
| Display13 GPU-scaled logical surface (`display13_fb_memory.cpp`, `tgl_fb_binding.cpp`) | Fixed donor `AppleIntelFramebuffer::isGPUScaled` tests `(fb+0x4338) & 0x30` and allocates the logical buffer at `fb+0x4340` alongside the physical scanout record at `fb+0x4348` | Admits `fb+0x4340` via `nativeLogicalSurface()`/`resolvedLogicalSurface()` only when GPU scaling bits are set under an expected accelerator owner and full class size; unscaled nonzero `fb+0x4340`, zero owner and DSI precedence remain strictly enforced |
| Display13 pipe-scaler WM & 2-PPC CDCLK (`display13_wm.cpp`) | Linux v6.12 `skl_compute_plane_wm`, `intel_pixel_rate_to_cdclk` and `glk_plane_min_cdclk`: pipe-scaler downscaling can have `width > htotal` and `height > vtotal`, and Display 10+/13 processes two pixels per CDCLK (`nativeHz == 2 * CDCLK`) | Exercises `linearLevel()`, `yTiledLevel()`, `clockFits()` and `latch()` on HiDPI (`4608x2592 -> 3840x2160@60Hz`, 855.36 MHz adjusted plane clock) and mirrored (`3840x1080 -> 3200x2000`) downscaling while preserving zero/upper-bound and clock-limit rejections |
| `display13_wake_notifications.py` | The same donor notification ownership, subscriber paging activation, retry and reference balance | Direct notifier behavior. Its no-DSI case alone is not proof of production reachability |
| `dsi_update_dispatch.py` | DSI wrapper serialization, real notification completion, delivered paging state and retry without a second panel restart | Executes the real wrapper and notifier together. Panel stop/resume and shared restore generation are boundary models; notification success without delivery remains incomplete |
| DSI framebuffer depth (`dsi_presentation.py`, `dsi_native_mode.py`, `dsi_apple_adapter.py`) | Fixed donor `validateModeDepth` maps indices 0/1 to four-byte RGB8/RGB10; `getPixelInformation` supplies independent component masks and native `configurePlane` selects the corresponding plane format | Production mode request through presentation, current-mode/pixel callbacks during allocation, depth-only changes, transformed source reallocation and failed-change rollback. Detailed validation and mode enumeration expose maximum depth index 1; panel timing stays RGB8. Native mode requires `--donor` to replay real pixel descriptors and plane configuration; memory/string, scaler/color and packet-submission leaves are mocked. Actual CoreDisplay selection, GPU conversion, MMIO latch and dithering require hardware validation |
| `framebuffer_common.py` | Common installation precedes backend/native start; incomplete installation prevents native start; repeated entry does not add trampolines | Executes installers/start gate, including partial failure. Source spelling or symbol occurrence counts are not used as behavior expectations |
| `display_contract_adapter.py` | Explicit fixture capabilities and route-specific missing operations | Dependency bookkeeping, not proof that every capability producer is connected. A new production field cannot be silently auto-enabled |
| `released_physical_admission.py`, `released_topology.py` | Immutable earlier release inputs and assertions | Retains earlier positive selections/caller behavior independently of the current table. Does not make earlier negative inputs permanently unsupported |
| `test_runner_contract.py` | Missing required work fails, all modes are visible, failure stops execution, results cannot be overwritten | Exercises the actual runner's registration, omissions and stage handling |
| AUX parent/observer replays | Reference ownership, inaccessible MMIO and memory-only telemetry retention, including quiet training | Old fixture declarations and qualification have been updated without changing the reference-balance expectation. Added PG telemetry is not required to occupy old record indices |
| DKL and outer-ring replays | Linux coefficient tables and Gen12 PIPE_CONTROL bit meanings, respectively | Actual donor code runs with boundary leaves. Outer-ring comparison uses original bytes as baseline, not a candidate with one bit cleared |

Compat's fixed donor identity is
`c004fc1ac9ee4157e2e12736f40fa6639bde025a279326beeb9dd48c9b445731`.
Its `FBMemMgr_Init` at `0x42e18` produces the 18-page DSB size, independently
of observed machines. Native start at `0x3f903..0x3f938` produces a 1/8 MiB
PTE window at BAR0+8 MiB and records its extent at controller+CEC. The DSB
caller at `0x4050f..0x40534` requires zero success and then maps the requested
GGTT subrange. Tests check every PTE and neighboring word, zeroed backing,
publication after validation, failure release and retry. The final complete
word belongs to a mapping; the donor's own off-by-one comparisons are not an
oracle overriding that memory extent contract.

Probe binding's 2/16/32 MiB variations test an honest map/manager pair, not new
native hardware support. Per-register read bounds determine probe readiness;
the observed 16 MiB map size is not a probe ABI requirement. The donor's nine
records and fixed class-layout offsets remain ABI guards. Generic Display12
register/DSB access remains separate from Display13 binding. Explicit-base
64-bit access preserves native manager dispatch for MMIO and direct stores for
other bases; the caller still owns the external allocation's actual extent.
The builder checks defined global symbols against the donor's eight retained
imports and the current/ABI1 WEX binding exports, as well as the existing bundle compatibility floor. Synthetic plist
unit cases alone do not establish loadability or full ABI correctness.

The resource fixture distinguishes a retained raw readout from a synthetic
encoding of a capacity. A patched driver field is not a physical fuse value.
Resource count formulas copied from the decoder are not acceptance oracles.
Sanitizers, explicit invalid-input checks and positive history remain separate
protections; removing a mirrored acceptance formula does not remove them.
The obsolete L3 data-bypass candidate check was removed: it required a policy
that is absent from current production. Unreferenced transmitter fixture copies
were also removed; current transmitter, mode, PHY-gating and AUX-lifetime replays
retain those active contracts. Neither deletion changes a runtime admission rule.

Useful primary references include
[Linux v6.12 SSEU](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_sseu.c)
and [PCI classifications](https://github.com/torvalds/linux/blob/v6.12/include/drm/i915_pciids.h).
These sources specify hardware facts, not Apple private ABI compatibility.

### Display13 deferred IRQ, GGTT resume and AUX backlight

`display13_irq_rearm` executes the production enable/disable/VBL wrappers and
real IRQ bank logic and producer-mask reader, with active normal/`NDEBUG`
checks and ASan/UBSan. The donor calls VBL after PIPECONF (0x49193/0x491ad).
Disabled pipes defer without permanent fault, then rearm on actual activation;
quiescing, blocked pipes and foreign owners cannot arm interrupts. Association
validation and kernel lock primitives are modeled leaves, not GPU IRQ timing.
Its legacy rearm cases initialize no Setup transaction; the composed
`display13_surface_owner` mode supplies that separate synchronous contract.
Combo DP/HDMI, TC DP-alt, eDP plus external, and DSI plus external also resume
in two stages across pipes A/B/C. A later peer must preserve pending pipe/DSB
completions and peer masks; both native lock conventions execute. Replacing
incremental activation with a global rearm must fail at that external effect.
`display13_shared_restore` executes the actual shared restore wrapper and stopped
consumer checks. Power-well restore/publication are modeled leaves. Linux v6.12
`intel_dpt_configure` specifies GGTT selection. No engine enable may occur after
unreadable/failed GGTT readback or with active consumers; pending state survives.
Retry keeps the lost-power generation for normal and DSI transcoder bindings.
A retained, running engine accepts peer wake without reprogramming GGTT or
re-enabling the engine, even when a new GGTT transaction would fail.

`display13_panel_runtime` now covers VBT-selected VESA AUX, the PPS wrapper,
brightness/enable/disable callbacks and real PG/AUX leases. Native AUX replies
and serialization are modeled; `display13_aux` separately tests the transport.
The native mode executes `processDisplay13Panel` against the exact donor and
replays its generated period-call bridge in LightUpEDP, with the real outer
LightUpEDP wrapper and health result. It retains original-donor counterexamples,
checks partial installation/mismatched bytes, and restores a lost period on the
existing PWM path as well as exercising AUX. Common native panel installers
remain explicit prerequisites; patcher memory writes/routes and OS locks are
modeled. The test must not assemble a substitute period bridge.
Linux DRM eDP capability, byte ordering and PWMGEN bit count define the level
oracle. 8/16-bit sinks, AUX/pin enable, zero PWM availability, transaction failure,
foreign owner, power-off and restoration preserve normalized brightness without
writing absent PWM registers. `display13_panel` retains PWM-only callers and
adds AUX panel wiring for Combo A/B across Display13 families. Its former
PWM-absent rejection becomes a positive AUX-probe case; unknown VBT backlight
facts remain rejected. OLED-specific nits calibration and physical panel
brightness are not demonstrated by any CPU mode. Require these modes and the
native panel/AUX modes when changing this path.

Shared firmware identity checks also run inline/external capture and cached facts
for TGL, ADL/RPL-S, ADL/RPL-P and ADL-N. Consumers follow their physical mapping:
TGL internal eDP stays on the native panel route, and ADL-S HDMI-B is TC1 rather
than Combo-B. Optional panel damage must preserve external HDMI wiring. The
ADL/RPL-S PWM replay preserves level/polarity and native non-panel delegation;
entering a Display13 helper in that fixture fails. These are CPU routing and
lifecycle protections, not new Display12 AUX support or hardware qualification.

For non-eDP regression isolation, `display13_panel_runtime_native` additionally
calls the real eDP installer with DP-only, HDMI-only and DSI-plus-external wiring
while stale panel firmware facts remain present. Neither donor bytes nor common
panel hook setup may change. Removing the non-eDP guard must fail at this no-write
boundary. The existing Display13 PWM branch also makes no AUX calls and preserves
the modeled sink. `profile_admission` and `framebuffer_common[_native]` separately
protect Display12 backend selection and installation dispatch; their combination
is not a full kernel startup replay.
