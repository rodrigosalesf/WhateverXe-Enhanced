# Roadmap

## Phase II delivered in source

- Continue from production `ae26bc1aee3c`, with all existing components retained.
- Complete VP9 P0/P2 uncompressed picture preparation, persistent syntax
  references/segmentation/filter state, tile envelopes and transactional lifecycle.
- Port iHD probability-update decisions and normative 8/10-bit dequantization tables.
- Transfer full frames to the dext with explicit memory quotas and epoch/transaction checks.
- Add a macOS NativeVideoToolbox backend using the existing GPU owner's public
  decoder path, requiring hardware and target registry binding with real callbacks.
- Keep the dext functional in the product path: signed client preparation must
  succeed before the native decoder is called. The decoder also validates its
  immutable input snapshot independently.
- Retain/export native completed NV12 surfaces with layout and lifetime validation.
- Prepare AV1 Main reduced-still 8/10-bit picture headers and tile groups, with
  complete signaled film-grain parameters; no synthesis or video decoder claim.
- Ship a reproducible independent VP9 reference and truthful SDK_ONLY manifests.

## SDK/software qualification — completed

Implementation `c0dbc2c33b1691694d008208da68bfc5a503d57c` passed
[CI48719104317](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48719104317):
portable sanitizers/analysis, Debug/Release macOS Intel builds, 7 portable and
8 native/software suites, 21 gated Xcode analyzer invocations, standalone
production analysis and license audit. Packages remain unsigned SDK_ONLY.
No physical milestone is marked complete by these checks.

## Gate 1: qualify the conditional native VP9 route

Obtain Apple-issued provisioning and signing. Activation and physical execution require the target machine; do not
install automatically. Verify whether its existing native stack actually exposes
VP9 P0 hardware decoding. A refusal leaves this route unavailable and must not
select a software decoder or another GPU.

Correlate a real native operation/callback/target binding and its exported NV12
content with the independent decoder. Record engine evidence separately. A
hardware-selection property alone does not meet physical qualification.

## Gate 2: complete continuous native VP9 operation

After a correct physical first frame, validate visible inter frames and
show-existing references, then implement/qualify hidden-frame and superframe
semantics, resolution reconfiguration, bounded asynchronous scheduling and
owner-mediated error recovery. Progress through continuous 1080p, 4K30 and
4K60, then native P2/P010. Current dimensions are bounds, not throughput proof.

## Gate 3: custom iHD/MOS owner integration — still blocked

NativeVideoToolbox does not accept our iHD HCP/MHW commands or probability
buffers. A WhateverXe complement requires an actual reviewed owner interface
for contexts, allocation/import, VM, validated codec submit, fences, coherency,
reset and power. VDEnc/IRQ/surface compatibility hooks do not export that ABI.
Do not add placeholders, generic privileged endpoints or a second PCI owner.

## Gate 4: AV1 video and physical execution

Extend the completed reduced-still header path to inter frame headers,
reference IDs/order hints, CDF state and film-grain reuse. Resolve the pinned
Gen12 Full-Feature/Free-Kernel dependencies before importing any kernel code.
Physical AV1 follows a qualified VP9 owner route; parameter parsing is not decode.

## Release gate

Retain DEBUG/RELEASE, native/portable tests, sanitizers, static analysis,
license audit, manifests and hashes for each exact source. Qualify authorized
installation/removal, engine/output correctness, ten-minute stability and
existing graphics/H.264/HEVC behavior on the Acer. Until then packages remain
unsigned SDK_ONLY, and no production accelerator release is claimed.
