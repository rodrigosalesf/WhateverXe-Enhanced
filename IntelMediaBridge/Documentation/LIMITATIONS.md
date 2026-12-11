# Technical limitations

## Hardware and owner integration

The implemented **NativeVideoToolbox** backend calls public OS decoding APIs
with hardware required and target accelerator binding. It does not add VP9
support to a native decoder which lacks it. The first-frame product path needs
an activated, authorized dext, the target GPU identity and native VP9 support.
None of those runtime conditions has been observed on the Acer in this work.
No physical frame, engine execution, throughput or power result is claimed.

Custom iHD/MOS submission remains blocked. No compatible owner API was found
for private media contexts, GPU VM/import, HCP batches, protected resource
lifecycle, fences, coherency and reset/power. The public native backend does not
consume the ported iHD probability buffers or accept arbitrary commands. See
[alternatives and concrete source audit](COOPERATIVE-BACKEND.md).

NativeVideoToolbox currently admits visible VP9 P0 8-bit frames, requires a key
frame on first use, rejects hidden frames/configuration changes and uses one
synchronous operation. It has no hard timeout or asynchronous recovery scheduler.
Output leases are bounded; internal native decoder allocations and independent
third-party CVPixelBuffer retains are outside that accounting. Full-range NV12
is validated separately from video-range. No generic GPU import or zero-copy
claim follows from retaining an IOSurface returned by the decoder.

## Codec preparation

VP9 prepares complete uncompressed headers, persistent syntax references,
segmentation/filter/quantization state and tile envelopes for P0/P2. Compressed
header probabilities and tile entropy are left to a real decoder. Parsed syntax
and `commitSyntax` do not prove that a frame is decodable or that references
contain pixels. The native backend maintains its own state and commits only
after real successful callback/output validation.

AV1 prepares Main reduced-still 8/10-bit headers and tile groups. General temporal
video/inter references, CDF lifecycle, entropy decoding and film-grain synthesis
remain unimplemented. The pinned iHD TGLx Full/Free build matrix and Gen12 grain
kernel stages still prevent treating this as an all-open-source drop-in AV1
GPU decoder. No closed kernel, shader or firmware payload is redistributed.

## Signing and runtime qualification

Unsigned SDK_ONLY packages cannot activate. Required Apple-authorized Team/App
IDs, provisioning profiles and signing certificates are not available in this
workspace. Entitlement source files do not grant permissions. The existing host
uses normal SystemExtensions activation/deactivation; no protection changes or
automatic installation are performed. See [installation](INSTALLATION.md).

Local Linux software tests cannot establish macOS framework behavior. Native CI
allocation tests establish only the runner's allocations/lifetimes, not GPU
submission. Native backend tests intentionally do not execute an automatic decode.
The target's reported OS build `25G342`, installed kext revision, engine progress,
WindowServer behavior, H.264/HEVC regressions, sleep/wake, energy and thermals are
not observed. No 1080p continuity, 4K30, 4K60 or ten-minute stability is qualified.

Changes remain confined to IntelMediaBridge and its dedicated CI workflow.
No existing WhateverXe/Compat/EFI source or native graphics/media path is modified.
