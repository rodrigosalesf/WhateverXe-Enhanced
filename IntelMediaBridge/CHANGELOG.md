# Changelog

## 0.3.1

Correct native reference target discovery when WhateverXe publishes a donor
policy device ID. Validate its existing PCI identity report on the same nearest
PCI ancestor and recheck the complete observation before and after native
decoding. Export policy/report provenance separately without claiming physical
attestation or enabling any iHD owner capability.

Fix all three bundles' stale 0.1.0/build-1 Info.plists. Use the configured
0.3.1/build-4 values, verify expanded versions, and record complete bundle file
hashes. Add local provisioning preflight and signing of the existing products
using real Apple certificates/profiles; preserve manual host activation/removal
and separate notarization. Include the signing tool in generated packages.

Keep existing software gates and add focused identity/signing regressions.
Record the WTLIntelGfx/IrisXe ownership and per-component license boundaries in
the existing cooperative documentation. The iHD GPU executor remains blocked
on an AppleIntel media context/import/bind/submit/retire contract. No physical
frame, new GPU-owner service, AV1 expansion or stable-kext/EFI change is included.

## 0.3.0

Add DarwinMediaKPI as a production dependency of HAL frame storage and Surface
validation: owned CPU resources, client/process quota accounting, failure
rollback, checked arithmetic and explicit user-space/DriverKit/memory contracts.
Port selected Gen12 iHD VP9 and AV1 scratch sizing; expose transaction-bound
resource plans and concrete missing GPU-owner capabilities.

Extend VP9 P0/P2 preparation through compressed probability headers and apply
updates to known key contexts before tile decoding. Extend AV1 Main 8/10-bit
reduced-still into bounded video preparation with temporal metadata, reference
IDs/order hints, inherited parameters/film grain, tiles, sequence changes,
CDF dependency plans and lifecycle. Add ABI-1 selectors and signed-client AV1
preparation/KPI diagnostics while preserving existing interfaces and the separate
NativeVideoToolbox reference backend.

Add independent probability/resource oracles and focused regressions. Preserve
all earlier suites, strict sanitizer/analysis gates, notices and SDK_ONLY
packaging. Document AMD VCN/Intel differences, selective Linux/FreeBSD/Darwin
compatibility, MOS/Gmm boundaries, public MediaExtension and legitimate signing.
The architecture draws on FreeBSD DRM/LinuxKPI and the studied AMD projects
without importing their private integration or protection-changing mechanisms.

No authorized custom iHD GPU-owner backend, decoded pixels, physical Acer
validation or new system codec registration is included. AV1 global-motion
extensions, CDF contents/adaptation and pixel/grain execution remain incomplete;
VP9 inter entropy contexts are not exported.

Implementation `b75946e88f9a4656c7ec600090b886a40cc44e03` passed
[CI 48724390097](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097):
11/11 portable suites with ASan/UBSan; 12/12 native/software suites per macOS
configuration; DEBUG/RELEASE x86_64 dext, host and client builds/packages;
27 gated Xcode analyzer invocations; 10 portable and 13 standalone Darwin
production units analyzed with zero findings; source/license audit with
21 pinned references, six imported destination files and seven hashed notices.
The initial analyzer failure, its explicit refill-invariant correction and
artifact verification remain recorded in
[QUALITY.md](Documentation/QUALITY.md). Packages remain unsigned SDK_ONLY;
software qualification does not qualify activated runtime or physical decoding.

## 0.2.0

Complete bounded VP9 uncompressed-picture preparation and transactional syntax
state; port iHD probability-update decisions and WebM quantization tables. Add
full-frame DriverKit transfer with per-connection/process quotas, a conditional
public NativeVideoToolbox P0 backend, completed native NV12 retention/export,
and a first-frame authorized client path. Prepare AV1 Main reduced-still 8/10-bit
headers, tiles and film-grain parameters. Ship independent software reference
provenance and preserve unsigned SDK_ONLY classification.

No physical VP9/AV1 or sustained 4K result is qualified. Native support is
conditional on the installed OS decoder; custom iHD submission remains blocked.


## 0.1.0

Initial implemented media components on the isolated production-development
branch. Port Intel iHD VP9 probability initialization/reset with pinned source
and notices. Add bounded VP9/AV1 inspectors, ABI/session management, a non-PCI
DriverKit project and entitled client/activation host, NV12/P010 native surface
management, comparison tools and scoped DEBUG/RELEASE CI.

**No hardware decode backend, physical VP9/AV1 result, 4K60 measurement or
system-wide decoder integration is included.** Hardware-required requests fail
explicitly. Existing WhateverXe/EFI/native media paths are unchanged.
