# Selective Linux / FreeBSD / Darwin media interoperability

DarwinMediaKPI follows a selective compatibility strategy: preserve portable
codec/resource semantics and implement only the OS services the product actually
uses. It is not LinuxKPI for Darwin and does not make Linux ioctls callable from
DriverKit. Source inspection date: 2026-12-11.

## Reference identities and licenses

| Project | Exact inspected revision | Relevant scope and license observation |
| --- | --- | --- |
| [FreeBSD drm-kmod](https://github.com/freebsd/drm-kmod/tree/5012c9fb3e2f693f9036a6c0b75c3602b21e9e63) | `5012c9fb3e2f693f9036a6c0b75c3602b21e9e63` | Linux-derived DRM/i915 and local adapters have per-file licenses; inspected `linuxkpi/bsd/include/linux/dma-fence.h` is BSD-2-Clause. No blanket permissive license is assumed for the full tree. |
| [FreeBSD LinuxKPI](https://github.com/freebsd/freebsd-src/tree/279add6eaef30a613941d14f72c88748fe52752f/sys/compat/linuxkpi) | `279add6eaef30a613941d14f72c88748fe52752f` | Snapshot containing the latest path-specific commit observed. Inspected `completion.h`, `mutex.h`, `kref.h` have BSD-2-Clause-style notices. Other files require their own review. |
| [itlwm](https://github.com/OpenIntelWireless/itlwm/tree/53c51c2cdd6e4b69beb91f310d74c53422b0f8bd) | `53c51c2cdd6e4b69beb91f310d74c53422b0f8bd` | GPL v2 root; inspected compatibility/timeout implementations specify GPL-2.0-or-later; imported BSD/OpenBSD files retain individual notices. |
| [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C/tree/1b660b65a9d82965c07df7be49c9ab468fb666b9) | `1b660b65a9d82965c07df7be49c9ab468fb666b9` | Root `LICENSE.txt` is GPL v3; file notices apply. Read as an IOKit lifecycle reference only. |
| [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK/tree/3f750085caa17ec3a7880f11c11bf4f48cd6a164) | `3f750085caa17ec3a7880f11c11bf4f48cd6a164` | Root APSL-2.0; collected headers/binaries have individual provenance and availability constraints. |
| [Lilu](https://github.com/acidanthera/Lilu/tree/05001c3997eb2d7f342ebf006068702732710e37) | `05001c3997eb2d7f342ebf006068702732710e37` | BSD-3-Clause root; bundled components have their own notices. No new Lilu plugin is imported. |
| [XNU](https://github.com/apple-oss-distributions/xnu/tree/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea) | `f6217f891ac0bb64f3d375211650a4c1ff8ca1ea` (`xnu-12377.1.9`) | APSL/BSD and other per-file terms. Public source snapshot is not asserted to match every private interface in target build 25G342. |

All entries are reference-only for this work. No source from this table is
copied, linked or added to the DriverKit target. Imported Intel/WebM algorithms
remain separately identified in `Dependencies/lock.json`.

## What drm-kmod demonstrates

The current tree preserves Linux driver paths under `drivers/gpu/drm/`, including
i915, while FreeBSD module build files and local LinuxKPI adapters form explicit
integration layers. `i915/Makefile` includes both its local `linuxkpi/bsd/include`
and FreeBSD's `sys/compat/linuxkpi` headers. `linuxkpi_version.mk` records
`LINUXKPI_VERSION_NUMBER=61400`. The upstream-sync scripts extract, filter and
apply a known Linux change range. This is a useful maintenance model: pinned
source identities, a bounded compatibility delta and explicit version coupling.
Sources: [build](https://github.com/freebsd/drm-kmod/blob/5012c9fb3e2f693f9036a6c0b75c3602b21e9e63/i915/Makefile),
[version](https://github.com/freebsd/drm-kmod/blob/5012c9fb3e2f693f9036a6c0b75c3602b21e9e63/linuxkpi_version.mk),
[maintenance process](https://github.com/freebsd/drm-kmod/blob/5012c9fb3e2f693f9036a6c0b75c3602b21e9e63/README.md).

FreeBSD provides a real kernel implementation below those adapters, including
its driver attachment, memory manager and scheduler. It is not joining another
OS graphics owner's scheduler by renaming types. That is the critical difference
for IntelMediaBridge: Darwin already has a graphics owner that must remain in
control. A full i915 port would create a different ownership project, outside
this phase's scope.

The inspected LinuxKPI mutex wraps FreeBSD's `sx` locking primitive; its `kref`
uses FreeBSD reference-count operations and invokes release at the last
reference. Its completion header dispatches to real wait/wakeup implementations.
The DRM fence carries context, sequence, status, references and callbacks. These
are semantic adapters, not evidence that a CPU atomic or a completed parse is a
GPU fence. Sources:
[mutex](https://github.com/freebsd/freebsd-src/blob/279add6eaef30a613941d14f72c88748fe52752f/sys/compat/linuxkpi/common/include/linux/mutex.h),
[kref](https://github.com/freebsd/freebsd-src/blob/279add6eaef30a613941d14f72c88748fe52752f/sys/compat/linuxkpi/common/include/linux/kref.h),
[completion](https://github.com/freebsd/freebsd-src/blob/279add6eaef30a613941d14f72c88748fe52752f/sys/compat/linuxkpi/common/include/linux/completion.h),
[fence](https://github.com/freebsd/drm-kmod/blob/5012c9fb3e2f693f9036a6c0b75c3602b21e9e63/linuxkpi/bsd/include/linux/dma-fence.h).

## Contract matrix

| Contract | Linux / FreeBSD source model | Darwin user process | DriverKit | Kernel IOKit / owner boundary |
| --- | --- | --- | --- | --- |
| Fixed types, checked sizes, status | Integer ABI, explicit error values, resource-specific semantics | Portable checked code is reusable | Same portable subset where SDK-supported | ABI width/version must remain explicit; no pointer cast as wire handle |
| CPU allocation | MOS host allocation; kernel allocation has different context/flags | Bounded allocation/free with actual failure and quotas | Bounded service-local memory; not a GPU mapping | Kernel allocator only in a kernel component; no shared C++ heap assumption |
| References and teardown | `kref`, object lifetime and release ordering | Retained objects / RAII / owner-issued leases | Service/session ownership and explicit cleanup | Retain until the owner confirms no pending operation can touch a resource |
| Synchronization | Mutex/spinlock/waitqueue/workqueue have different blocking rules | User-space serialization and atomics for CPU state | `IODispatchQueue` / dispatch sources and service serialization | `IOWorkLoop` / `IOCommandGate` are separate kernel APIs, not DriverKit aliases |
| Timeout | Linux wait result distinguishes completion, timeout and interruption | Deadline can end admission/wait policy | Same policy only where the operation can be interrupted safely | Only the graphics owner can confirm cancellation, reset or terminal DMA state |
| Host virtual memory | CPU pointer in a process address space | Valid only within its owning process and lifetime | Valid only in the appropriate service mapping | Not physical memory, DMA address or GPU virtual address |
| DMA mapping | Bus/device mapping, pinned pages, direction and coherency | No generic entitlement to arbitrary device DMA | Family-specific authorized DMA services do not join Apple's GPU VM | IOMemoryDescriptor/IODMACommand are kernel objects; still require the right device/owner |
| Graphics resource layout | GmmLib pitch, tiling, planes, compression/auxiliary data | Can validate descriptive linear layouts and required sizes | Can transport validated metadata | Owner must create/import and bind the actual graphics resource |
| Exported image | Completed resource with access and synchronization rights | CoreVideo/IOSurface lifetime and read locks | No automatic CoreVideo/VideoToolbox availability | Export must be authorized; an IOSurface ID is not a DMA address or proof of completion |
| Decode submission | MOS -> DRM/i915 context and scheduler | NativeVideoToolbox exposes its own decoder route | No generic iHD execution service found | Missing owner ABI; no raw command or register passthrough is introduced |
| Completion | Owner timeline/fence and operation status | Backend callback/receipt must be validated | Preparation result remains syntax/resource metadata | IRQ counters, symbols and allocation success cannot fabricate a fence |
| Suspend/reset | Owner quiesces queues, power and mappings | Invalidate dependent state when notified | Observe/service lifecycle; do not reset a separately owned GPU | Only owner can coordinate shared graphics/media recovery |

Apple's [DriverKit overview](https://developer.apple.com/documentation/driverkit)
describes user-space drivers and dispatch objects. The kernel distinction is
grounded in XNU's
[IOCommandGate](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/iokit/IOKit/IOCommandGate.h),
[IOMemoryDescriptor](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/iokit/IOKit/IOMemoryDescriptor.h)
and [IODMACommand](https://github.com/apple-oss-distributions/xnu/blob/f6217f891ac0bb64f3d375211650a4c1ff8ca1ea/iokit/IOKit/IODMACommand.h).
The table's IntelMediaBridge choices are design conclusions from those contracts,
not claims that Apple provides a public Intel media scheduler API.

## macOS adaptation references

itlwm keeps imported network logic and a focused compatibility layer.
`itl80211/compat.{h,cpp}` maps selected memory/buffer abstractions into IOKit;
`itl80211/openbsd/net80211/timeout.c` dispatches timeout operations through a
command gate/work loop. This supports separating portable algorithms from OS
services. It does not make a network driver's DMA semantics suitable for a
graphics VM. Some compatibility names represent unused or simplified operations;
those cannot be copied as successful no-ops for critical media synchronization.
Sources: [compatibility declarations](https://github.com/OpenIntelWireless/itlwm/blob/53c51c2cdd6e4b69beb91f310d74c53422b0f8bd/itl80211/compat.h)
and [timeouts](https://github.com/OpenIntelWireless/itlwm/blob/53c51c2cdd6e4b69beb91f310d74c53422b0f8bd/itl80211/openbsd/net80211/timeout.c).

VoodooI2C separates controller services and published device nubs from satellite
clients. Its controller serializes transfers, uses a deadline for waiting,
coordinates power transitions, and releases event sources before teardown.
Those lifecycle responsibilities are useful, but the I2C controller owns its
device. They do not authorize a second owner of the GPU. The inspected transfer
timeout's comment and numeric duration differ, illustrating why implementations
and tests must establish units rather than copying comments. Source:
[controller implementation](https://github.com/VoodooI2C/VoodooI2C/blob/1b660b65a9d82965c07df7be49c9ab468fb666b9/VoodooI2C/VoodooI2C/VoodooI2CController/VoodooI2CControllerDriver.cpp).

MacKernelSDK supplies headers and kmod support, including version-specific and
private declarations. Lilu supplies a plugin/patching framework. Neither grants
entitlements, exports the missing Intel owner service or makes private classes
stable. No new complementary kext is warranted merely because a declaration or
patch mechanism exists. Sources: [MacKernelSDK scope](https://github.com/acidanthera/MacKernelSDK/blob/3f750085caa17ec3a7880f11c11bf4f48cd6a164/README.md)
and [Lilu scope](https://github.com/acidanthera/Lilu/blob/05001c3997eb2d7f342ebf006068702732710e37/README.md).

## Maintenance rules for the selected subset

For every reused algorithm, keep the exact upstream revision, source path,
license, modifications and source/destination hashes. Compare updates against
the existing pin before changing it. Preserve valid-path behavior with an
independent expectation, and reject unsupported mappings/submission explicitly.
Do not emulate Linux success merely to compile more iHD files.

Portable CPU resources and size/layout plans are useful production work even
while GPU execution is blocked. Their admission and memory bounds must remain
independently testable. GPU context/import/submit/fence callbacks may become
available only through a separately reviewed real provider. The corresponding
code and remaining gaps are specified in
[DARWIN-MEDIA-KPI.md](DARWIN-MEDIA-KPI.md) and
[MOS-GMMLIB-INTEGRATION.md](MOS-GMMLIB-INTEGRATION.md).
