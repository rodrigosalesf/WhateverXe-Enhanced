# Changelog

## 0.1.0

Initial implemented media components on the isolated production-development
branch. Port Intel iHD VP9 probability initialization/reset with pinned source
and notices. Add bounded VP9/AV1 inspectors, ABI/session management, a non-PCI
DriverKit project and entitled client/activation host, NV12/P010 native surface
management, comparison tools and scoped DEBUG/RELEASE CI.

**No hardware decode backend, physical VP9/AV1 result, 4K60 measurement or
system-wide decoder integration is included.** Hardware-required requests fail
explicitly. Existing WhateverXe/EFI/native media paths are unchanged.
