# Technical limitations

## Blocking hardware decode

1. **GPU owner interface:** no documented cooperative Apple Intel interface was
   identified for allocating GPU objects, creating contexts, submitting iHD
   codec work and receiving real completion while the Apple graphics driver
   retains ownership. PCIDriverKit's exclusive PCI open is not an alternative.
2. **Codec front-end:** iHD consumes VA picture/slice/tile parameters. The
   implemented inspectors do not supply complete VP9/AV1 picture state,
   compressed-header handling, tile submission or decoded-frame references.
3. **MOS/Gmm integration:** linear NV12/P010 layouts and an IOSurface pool do
   not implement GmmLib resource descriptors, Intel tiling/compression, GPU VM
   binding, cache-domain ownership or the Darwin equivalents of DRM operations.
4. **AV1 Gen12:** the pinned Intel feature matrix and SKU selection distinguish
   Full-Feature from Free-Kernel AV1 support. Film-grain processing has a
   separate kernel path. No closed kernel payload is imported or redistributed.
5. **Provisioning:** Apple-issued DriverKit and client profiles, signing
   identities and any distribution/notarization requirements are not present
   in this workspace. Entitlement plist files do not grant those permissions.
6. **Physical execution:** this cloud environment is not the Acer. There is no
   observed GPU engine activity, output frame, decode throughput, power,
   temperature, WindowServer stability or suspend/resume result for this product.

See [architecture sources](ARCHITECTURE.md), [Intel source map](INTEL-SOURCE-MAP.md)
and Apple's [entitlement documentation](https://developer.apple.com/documentation/driverkit/requesting-entitlements-for-driverkit-development).

## Deliberate implementation boundaries

The DriverKit service is a **partial media service**, not a completed accelerator.
Its real CPU work is separately identified. Session creation in inspection mode
does not change hardware availability. The ABI has distinct status codes for
future submission, completion and synchronization failures, but those hardware
stages are not implemented and cannot be said to have passed any test.

`commitVp9References` is a bounded metadata operation intended for use after a
validated backend completion. Production inspection never invokes it. No
surface is allocated as a fake decoded reference. AV1 frame header/ref/tile and
film-grain state are not implemented. The service does not accept oversized
packets by truncating them.

The CoreVideo pool enforces per-pool retained IOSurface bytes and allocation
thresholds. It does not count all CoreVideo bookkeeping, establish GPU residency
or prove global process RSS bounds. Native tests exercise memory lifetimes;
they do not emulate GPU completions. The pool has one serialized owner.

No asynchronous decode queue, GPU timeout/recovery mechanism or zero-copy path
is claimed. Inventing such a queue without a valid owner-issued completion
source would leave the central lifecycle contract unresolved.

## Preserved integration

Changes are scoped to `IntelMediaBridge/` and its dedicated CI workflow. Existing
kexts, EFI files, native H.264/HEVC paths, display/audio code and stable branches
are outside the change. This establishes source isolation, not a new physical
regression result. No driver hook, PCI ownership change, generic privileged
memory access, firmware upload or protection bypass was introduced.
