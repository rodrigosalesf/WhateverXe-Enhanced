# Changelog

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
