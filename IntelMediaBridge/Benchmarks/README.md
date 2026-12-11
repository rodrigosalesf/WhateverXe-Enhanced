# Physical qualification protocol

**Not executed on the Acer. No performance numbers are supplied.**
The old `require-hardware` negative control still rejects the missing custom
iHD/MOS backend. The explicit `decode-vp9` path now implements a conditional
NativeVideoToolbox consumer. Its success depends on native VP9 hardware support
and an authorized active dext; installation alone supplies neither physical
evidence nor new native codec capability.

Phase III adds real CPU KPI resource ownership, selected Intel scratch-size
planning, VP9 compressed-header updates and AV1 temporal syntax preparation.
These are software results. `kpi-status`, `RESOURCE_PLAN`, `VP9_HEADER_CONTEXT`
and `prepare-av1` do not provide accelerator completion or pixel output. The
native comparison route remains separate from a future iHD owner backend.

## Required evidence by execution route

For each VP9 P0 8-bit, VP9 P2 10-bit, AV1 Main 8-bit and AV1 Main 10-bit stream,
record source URI/license, immutable bitstream SHA-256, codec/profile, bit depth,
coded geometry, frame rate, bitrate, duration, source revision, OS build and
actual physical GPU identity. Public, redistributable streams are required for
reproducible physical qualification. The supplied complete 1080p test-pattern
fixture and independent reference are suitable for a bounded first-frame
correctness experiment; they do not replace a varied sustained-playback corpus.
Qualify the first P0 frame before sequences/continuous 1080p, then 4K30, ten
minutes of 4K60 and finally P2/P010. AV1 execution follows a qualified VP9 route.

For the implemented **NativeVideoToolbox** route, correlate:

1. The real dext transaction/preparation and the client's local operation ID,
   immutable packet hash, selected native accelerator and timestamps.
2. The corresponding actual VideoToolbox callback, successful status, hardware
   selection properties and retained completed IOSurface. The local operation ID
   is not an owner-issued fence or private scheduler submission ID. Public
   VideoToolbox does not expose those private identifiers to this consumer.
3. Independent media-engine observations attributable to that same execution,
   with enough isolation to exclude unrelated native playback. An aggregate
   IRQ count alone does not establish that the submitted VP9 operation executed.
4. Ordered native output compared against an independent reference decoder,
   with exact geometry/format, active-plane checksums and byte comparison.

For a future **custom iHD/MOS owner backend**, additionally require actual
owner-issued context/submission identity, engine selection and retired fences
correlated with operation IDs. None of those private contracts is implemented
by the current native consumer.

Neither application flags, codec tables, successful open, software counters,
replayed native instructions nor a VideoToolbox property suffice. If a trusted
engine observation cannot be obtained, report physical acceleration **unproven**.

## Existing tools

`intelmedia-bench inspect` checks bounded IVF/codec structures; `prepare`
constructs VP9 compressed-header state or AV1 still/video syntax, references
and tile envelopes through the corresponding frontend. It neither
decodes nor establishes complete bitstream validity. `compare` checks all raw
frame bytes, CRC32C and order, excluding no active pixel. Use tightly packed
NV12 or P010, converting the reference to the same pixel format. P010's low
six bits must be zero. Do not compare different color conversions or assume
CRC equality alone is sufficient; the comparator also performs exact byte
comparison. For film grain, use a documented common grain mode/seed and a
validated reference strategy before claiming equality.

`require-hardware` attempts the DriverKit service on macOS and fails explicitly
when its custom backend is absent/unavailable. It is not a probe of the
separate NativeVideoToolbox executor. Unit/CLI tests confirm that a missing backend cannot
produce a successful hardware result and that altered, reordered, truncated or
invalid P010 outputs are detected. Those are software negative controls.

## Metrics and regressions to collect on hardware

Use real timestamps for submission, engine completion and presentation. Keep
decode FPS separate from display FPS and stream-declared frame rate. Record
frames submitted/completed/displayed/dropped, latency p50/p95/p99, bitrate,
CPU time/utilization, memory/RSS trajectory, observed engine activity, watts
and temperature when the platform exposes reliable measurements. Mark unavailable
sensors `null` with a reason; never infer watts or temperature from utilization.
Count actual surface copies and imports. An IOSurface-backed buffer alone does
not establish zero-copy.

Compare with a separately identified software-decoder baseline using the same
bitstream and output policy. Exercise EOS/drain, flush, seek, reference changes,
resolution changes, client exit, timeouts and decoder failure. Prove resources
are not recycled before the owner's terminal completion/cancellation.

On the same system, retain before/after results for the existing H.264/HEVC,
graphics, WindowServer, internal panel, power and suspend/resume behavior. No
HDMI/audio, Metal, Vulkan or DRM feature development is included in Phase II. A source-isolated change is not evidence that
all these physical regressions have been tested.

The same exclusions apply in Phase III. Its eleven passing local portable
ASan/UBSan suites (`detect_leaks=0`) validate software contracts. Phase III macOS
build, native-test and analysis outcomes are recorded for exact commits and CI
runs in [QUALITY.md](../Documentation/QUALITY.md). Activated-dext/client runtime
and Acer execution remain unqualified. Retain the
signed activation/removal records described in
[SIGNING-DISTRIBUTION.md](../Documentation/SIGNING-DISTRIBUTION.md) when those
legitimate prerequisites become available. Do not install SDK_ONLY artifacts
as part of this protocol.
