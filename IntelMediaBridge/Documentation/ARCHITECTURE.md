# Architecture and the GPU owner boundary

## Two distinct backend contracts

Phase II implements a **conditional NativeVideoToolbox consumer** and retains the
missing custom iHD/MOS backend as an explicit blocker. NativeVideoToolbox asks the
existing macOS media stack to decode a complete VP9 sample. It does not import
our iHD probability plan into Apple's decoder and cannot enable an unsupported
codec. No physical decode has been qualified. See
[the evaluated alternatives](COOPERATIVE-BACKEND.md).

The executable path is:

1. The signed client connects to the non-PCI `IOUserResources` DriverKit service.
   Each connection has its own bounded `Service` and session namespace.
2. A prepare-only VP9 session receives a complete frame through contiguous 2 KiB
   chunks: 32 MiB/frame, 64 MiB/client and 128 MiB/process in-flight quotas.
   Exact sizes, version, reserved fields, handles, epochs and transaction IDs
   are checked. No caller pointers or executable command buffers cross this ABI.
3. `Vp9Frontend` prepares candidate picture, reference, segmentation, probability
   update and tile-envelope state. Only explicit syntax commit advances metadata;
   that commit is never represented as GPU completion.
4. For the explicit `decode-vp9` command, the client calls `NativeVp9Decoder` on
   macOS. It requires the target accelerator's observed IORegistry identity,
   `RequireHardwareAcceleratedVideoDecoder` and `RequiredDecoderGPURegistryID`.
   Actual decoder properties must confirm the requested GPU and hardware mode.
5. CoreMedia owns an immutable copy; that same snapshot is parsed independently
   and passed to VideoToolbox. Synchronous callback completion validates status,
   timestamps, dimensions, range and the actual IOSurface-backed pixel buffer.
6. The completed native output is retained through `IntelMediaSurface`, read
   under the CoreVideo lock, and exported with active-row CRC32C. No global
   IOSurface-ID lookup, fake GPU mapping, fabricated callback or software decoder
   is used. Physical engine evidence and independent output comparison remain
   separate qualification gates.

The dext is functional in this path: it receives full frames and prepares their
state. It does not own the native GPU context, execute VideoToolbox, or attest
that a client actually submitted its result. The native executor's separate
parser closes the input snapshot boundary; it is not a privilege boundary around
VideoToolbox. DriverKit authorization remains enforced by the OS.

## Resource and lifecycle limits

The native decoder initially supports serial visible VP9 P0 8-bit frames at a
fixed size/range/colorspace, with `show_existing_frame` handled by the native
stack after checked reference admission. The CLI first-frame operation accepts
only one visible key frame. Hidden frames are rejected; format changes require
reopening. `flush` drains, `seek` recreates the session, and EOS drains then closes
admission. A native failure cancels the candidate and invalidates that session.
No hard timeout, asynchronous cancellation or owner reset API is implemented.

Eight exported `NativeVp9Frame` leases / 256 MiB are allowed per decoder object,
including across reopen. This is not a total GPU-memory cap: native decoder
internals and independent CVPixelBuffer/ReadLock retains are outside the count.
The CLI exports serially. Callers serialize each decoder and preserve buffer
lifetime until consumers finish. No zero-copy or sustained-memory claim is made.

## Custom iHD submission remains blocked

Intel iHD invokes MOS for GPU contexts, resources, synchronization and submission.
GmmLib describes layouts; it does not provide VM binding, scheduling, power or
completion. See exact source revisions in [INTEL-SOURCE-MAP.md](INTEL-SOURCE-MAP.md).

Apple documents that
[`IOPCIDevice::Open`](https://developer.apple.com/documentation/pcidriverkit/iopcidevice/open)
grants exclusive access. A second independent PCI owner is not compatible with
preserving the existing graphics owner. The inspected WhateverXe hooks convert
already-owned AVC work or service existing IRQ/recovery paths; they do not
export the following missing cooperative contracts:

| Contract | Required behavior for our own iHD workload |
| --- | --- |
| Context/VM and admission | Owner-issued media context, physical engine availability and isolated mappings |
| Resource import | Owner-approved tiling, compression, offsets, allocation and coherency |
| Submission | Internally validated codec-specific batches through the original scheduler |
| Completion | Per-operation terminal status and owner-issued fence, distinct from IRQ counts |
| Recovery and power | Cancellation/reset/suspend within the owner's existing lifecycle |
| Physical qualification | Correlated submission, engine observation, completion and correct output |

No speculative companion kext, privileged memory/register interface, alternate
PCI ownership or protection bypass was added. The old dext `hardware-open` and
`require-hardware` path still returns `backend_unavailable` for custom submission.

## Framework separation and application scope

Core and bounded HAL service compile for macOS and DriverKit. NativeVideoToolbox,
SurfaceDarwin and DarwinClient compile only for macOS and link public frameworks;
they are not linked into the DriverKit target. The host uses SystemExtensions
for legitimate activation/deactivation. Native output does not register a new
system decoder or integrate browsers/MediaExtension.
