# Physical qualification protocol

**Not executed on the Acer. No performance numbers are supplied.**
The current hardware-required negative control must fail because no GPU-owner
backend exists. Installing the dext does not advance this status.

## Required evidence for a future backend

For each VP9 P0 8-bit, VP9 P2 10-bit, AV1 Main 8-bit and AV1 Main 10-bit stream,
record source URI/license, immutable bitstream SHA-256, codec/profile, bit depth,
coded geometry, frame rate, bitrate, duration, source revision, OS build and
actual physical GPU identity. Public, redistributable streams are required for
reproducible physical qualification; generated contract fixtures do not replace
that corpus. Include 1080p, 4K30 and ten minutes of 4K60 per qualified profile.

Correlate at least these independent observations for the same execution:

1. An actual owner-issued context/submission identity and engine selection.
2. Real media-engine observations and completed fences tied to operation IDs.
3. Ordered output frames compared against an independent reference decoder,
   with exact geometry/format and active-plane checksums/byte comparison.

Neither application flags, codec tables, successful open, software counters,
replayed native instructions nor a VideoToolbox property suffice. If a trusted
engine observation cannot be obtained, report physical acceleration **unproven**.

## Existing tools

`intelmedia-bench inspect` checks bounded IVF/codec structures. It neither
decodes nor establishes complete bitstream validity. `compare` checks all raw
frame bytes, CRC32C and order, excluding no active pixel. Use tightly packed
NV12 or P010, converting the reference to the same pixel format. P010's low
six bits must be zero. Do not compare different color conversions or assume
CRC equality alone is sufficient; the comparator also performs exact byte
comparison. For film grain, use a documented common grain mode/seed and a
validated reference strategy before claiming equality.

`require-hardware` attempts the DriverKit service on macOS and fails explicitly
when absent/unavailable. Unit/CLI tests confirm that a missing backend cannot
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

On the same system, retain before/after results for H.264/HEVC, graphics,
transparencies, Mission Control, animations, WindowServer, internal panel, HDMI,
audio, power and suspend/resume. A source-isolated change is not evidence that
all these physical regressions have been tested.
