# Architecture and the GPU owner boundary

## Observed contract

Intel iHD is a VA-API user-mode media driver. Its codec HAL invokes MOS for GPU
contexts, resources, synchronization and submission. The Linux implementation
provides that contract through DRM/i915 or the appropriate Linux kernel GPU
driver. GmmLib describes GPU resource layouts; it does not replace ownership,
page-table binding, scheduling, power or completion. See the exact source
paths and revisions in [INTEL-SOURCE-MAP.md](INTEL-SOURCE-MAP.md).

Apple documents that [`IOPCIDevice::Open`](https://developer.apple.com/documentation/pcidriverkit/iopcidevice/open)
grants **exclusive** access. The official
[WWDC20 PCI presentation](https://developer.apple.com/videos/play/wwdc2020/10210/)
requires a single resource manager for shared PCI resources. DriverKit memory
descriptors, interrupt sources and PCI apertures are not documented interfaces
for importing an Apple Intel graphics context or submitting a VDBOX batch to
the existing Apple scheduler.

The examined public APIs and repository implementations did not provide such
a cooperative owner contract. This is an observed missing interface, not a
claim that no proprietary or future implementation could ever exist.

## Implemented data path

The signed client connects to a non-PCI `IOUserResources` DriverKit service.
DriverKit performs its entitlement checks. Each connection receives a distinct
`Service`, namespace and bounded session table. Exact ABI record sizes, version,
reserved fields, profiles and geometry are validated before work. Requests are
serialized on the user client's default queue. Stop invalidates sessions;
close/reset never reuses a handle. Failure to allocate a response invalidates
sessions so an invisible successful open cannot leak resources.

The service actually computes iHD VP9 probability contexts and performs Core
inspection. These are CPU operations with explicit names and counters.
An inspection session produces no decoded surface. `hardware-required` session
creation returns `backend_unavailable`, with no session handle and no fallback.

The interface carries no kernel pointers, GPU addresses, BAR offsets, arbitrary
register operations or executable GPU command buffers. In-band packets are
limited to 2048 bytes. This bound supports header inspection; it is **not** the
eventual 4K bitstream transport. The portable IVF tool permits bounded packets
up to 32 MiB without routing them through the dext.

## Contracts still needed from the existing GPU owner

| Contract | Required behavior before a first hardware frame |
| --- | --- |
| Physical identity and engine admission | Observe device/fuses and actual VDBOX availability; preserve the owner's graphics and media clients |
| Context/VM lifecycle | Create media contexts and mappings through the same owning driver; isolate address spaces and balance references |
| Resource allocation/import | Allocate/import codec surfaces with the owner's tiling, compression, offsets and coherency rules; IOSurface ownership alone is insufficient |
| Validated submission | Bind resources and construct codec-specific batches internally; submit through the owner's scheduler, with no raw user command interface |
| Completion and fences | Produce unambiguous operation IDs, terminal statuses and owner-issued fences; wait or cancel without recycling live resources |
| Cache/domain transitions | Make outputs coherent for CPU/renderer consumers after completion, not merely after enqueue |
| Fault and power lifecycle | Recover within the owner's reset domain and suspend/resume rules; no independent forcewake/reset controls |
| Independent evidence | Correlate real engine observations, submissions, fence retirement and independently validated output frames |

Existing WhateverXe IRQ, recovery, native context and IOSurface adaptations do
not collectively export this interface. Extending the kext requires a separate,
narrow owner-integrated implementation and validation of the actual producer/
consumer ABI and lifetime. No such implementation was added speculatively.

## Framework separation

IntelMediaCore and the bounded HAL dispatcher compile for both macOS and
DriverKit. IntelMediaSurface and DarwinClient compile for macOS, where
CoreVideo, IOSurface and IOKit are available. They are not linked into the
DriverKit binary as macOS frameworks. The host uses SystemExtensions solely
for lifecycle requests.

MediaExtension requires application opt-in and runs its decoders in a sandbox.
Its supplied pixel buffer manager and access restrictions must be respected.
No decoder registration or browser compatibility is claimed. See
[MEVideoDecoder](https://developer.apple.com/documentation/mediaextension/mevideodecoder)
and [custom formats and decoders](https://developer.apple.com/documentation/mediaextension/supporting-custom-media-formats-and-decoders).
