# Roadmap

## Implemented components

- Pinned upstream source/notice inventory, including real iHD probability code.
- Bounded codec inspection and explicit separation from full decoding.
- Fixed-width client ABI, quotas, isolated inspection sessions, handle/flush lifecycle.
- Non-PCI DriverKit project, macOS authorized transport and activation/removal host.
- Native NV12/P010 surface pool and exact frame comparison tools.
- Scoped x86_64 DEBUG/RELEASE CI with software tests, analysis, manifests and hashes.

These deliverables do not complete the hardware-acceleration objective.

## Gate 1: establish an actual cooperative GPU-owner backend — blocked

Identify a legitimate owner-integrated interface for contexts/VM, resource
imports, validated submission, fences, coherency, recovery and power. If a
WhateverXe complement is required, implement and review it on a separate branch
with explicit ownership/lifetime contracts. Do not add a second PCI owner or
an unrestricted kernel/GPU access service. Preserve the stable graphics stack.

## Gate 2: first verified VP9 hardware frame — not implemented

Complete raw-bitstream-to-picture/slice/tile parameters, reference surfaces,
iHD MHW/MOS adaptation and owner-mediated submit/wait/output. First qualify
P0/NV12, then P2/P010, using engine/fence/output evidence and a disabled-backend
negative control. Header inspection and probability initialization are only
subcomponents of this path.

## Gate 3: AV1 Main 8/10-bit — not implemented

Resolve Gen12 Full-Feature dependencies and film-grain behavior/licensing,
implement frame/tile/reference pipeline and validate output against an
independent decoder. Do not advertise VP8 based on inherited SKU flags.

## Gate 4: sustained throughput and integration — not implemented

Implement bounded asynchronous queues only after reliable completions exist.
Measure surface reuse/copies, memory pressure, recovery and power. Qualify
ten-minute 4K60 sessions and graphics/H.264/HEVC regressions. Then adapt the
existing player and other clients to the actual backend. Validate MediaExtension
entitlements, sandbox and opt-in separately. VEBox/SFC, scaling, color and HDR
follow verified decode paths; Metal/Vulkan remain outside this effort.

## Release gate

Obtain legitimate Apple provisioning/signing, perform controlled installation
and removal, and retain physical qualification artifacts for the Acer. SDK_ONLY
packages remain development artifacts until these gates are satisfied.
