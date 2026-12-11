# IntelMediaSurface

`Sources/IntelMediaSurface` provides checked CPU-linear layouts and native macOS
CoreVideo/IOSurface buffer ownership. It does not map resources into the GPU,
claim Intel tiling compatibility or prove zero-copy decoding.

Phase III preserves the Phase II surface pool, retention and read-lock behavior.
The portable layout/extent implementation now consumes
[DarwinMediaKPI](DARWIN-MEDIA-KPI.md) checked arithmetic and the original
`LinearImageInfo` metadata validator. No surface allocator is replaced, and no
GmmLib GPU allocation/import implementation is introduced.

## Portable API

Include `IntelMediaSurface/Surface.hpp`; namespace `imb::surface`, C++17.

- `makeLinearLayout` computes separate Y and interleaved UV plane extents for
  NV12 or P010, including odd-dimension chroma rounding, pitch and plane alignment.
  Dimensions are limited to 3840x2160 for the first target. Alignments must be
  powers of two from 1 to 4096. A failed computation clears its output.
- `validateLayout` checks dimensions, active row lengths, two-byte P010 sample
  alignment, plane overlap, storage bounds and arithmetic overflow. This is a
  **linear CPU** contract, not GmmLib's GPU tiling/compression layout.
- `activeRowCRC32C` calculates CRC-32C over Y followed by interleaved UV, in row
  order, excluding row padding and inter-plane gaps. Each view must declare a
  sufficiently large accessible extent. All extents are validated before any
  bytes are read. P010 compares its exact stored little-endian words; convert
  reference decoder output to P010 first. Film-grain differences need a separate
  documented comparison policy. A checksum is not engine-execution evidence.

No exceptions, heap allocation or platform SDK calls occur in the portable
layout/checksum functions.

`validateLayout` passes independently observed pitch, plane offsets, storage
extents and allocation size to `kpi::validateLinearImage`; it retains Surface's
format and plane-geometry checks. The KPI validator rejects overflow, overlap,
insufficient storage and invalid component alignment. `OwnerGpu` requests return
`OwnerUnavailable`; describing CPU-visible ranges, including those of a locked
native surface, supplies no GPU address, tiling, CCS state or DMA permission.
`checkedAdd`, `checkedMultiply` and `checkedAlign` leave their output unchanged
on failure. Surface's existing `makeLinearLayout` still clears failed output.

## Native macOS API

`SurfaceDarwin.cpp` requires CoreFoundation, CoreVideo and IOSurface. Its public
classes are available only under `__APPLE__`.

1. Call `PixelBufferPool::create` with format, dimensions, maximum requested
   buffer count and byte budget. The pool allocates IOSurface-backed buffers,
   reads their actual native allocation size and chooses the smaller of the
   requested count and the count that fits the budget. It warms and validates
   each allocation before returning the pool.
2. `acquire` returns a move-only `PixelBuffer` or `PoolExhausted`; it does not
   wait, silently allocate an unbounded extra buffer or replace a live output.
   Every allocation call uses CoreVideo's allocation-threshold attribute.
3. Pass the borrowed `native()` buffer to native consumers using their documented
   retain/lifetime conventions. CoreVideo keeps independently retained buffers
   out of the reuse pool. A renderer's reference can therefore keep the pool
   exhausted after the C++ wrapper is released.
4. Use `ReadLock` for CPU reads. It performs CoreVideo's read-only lock/unlock
   protocol and retains the buffer throughout the lock. A buffer may outlive its
   pool; the lock remains valid until explicitly unlocked or destroyed.

The default budget is 256 MiB and eight buffers; configurable maxima are 512 MiB
and 32 buffers per pool. The reported maximum allocation size counts IOSurface
storage, including native padding. It excludes CoreVideo bookkeeping and does
not impose an aggregate limit across independent pools. Session admission must
enforce its own total budget. Pool creation uses one temporary native allocation
to discover the platform's actual size; if that allocation exceeds the budget,
creation rejects it and releases it. No over-budget buffer is returned to a
client. Subsequent allocations must have the identical validated layout.

Calls on a given pool must be serialized by its owning session or queue.
Different pools are independent. Pixel buffers must not be modified while a
decoder, renderer or read lock owns an outstanding access. This layer does not
create GPU fences; a real backend must establish completion before exposing a
buffer for reading or reuse.

There is no global IOSurface ID lookup. The API accepts its own pool buffers and, through
`PixelBuffer::retainCompleted`, an existing callback-owned native pixel buffer.
That method validates and retains a buffer; its name does not manufacture or
independently prove completion. The calling backend must first establish it. The native IOSurface fields and CoreVideo plane
fields must agree, or admission fails. Plane offsets are measured from the
actual read-locked IOSurface base and plane addresses, using the public
`IOSurfaceGetBaseAddress` and `IOSurfaceGetBaseAddressOfPlane` APIs. The mapping
must agree with CoreVideo's plane pointers, remain within the reported native
allocation, and pass checked extent/overlap validation. Offsets are never
inferred from width, pitch or an unavailable offset getter. Every early return
releases the read lock.

## Native completed output

`NativeVp9Decoder` calls `retainCompleted` only after successful synchronous
VideoToolbox callback validation. NV12 video/full range is accepted for native
outputs; pools keep their existing format contract. CPU access uses the same
read-lock and checked plane mapping as pool allocations. Copy-free GPU import
and zero-copy are not inferred from retaining a CVPixelBuffer.

The decoder limits outstanding frame leases to eight / 256 MiB across session
reopens. Independent retains and internal VideoToolbox memory are outside that
lease budget. No new owner-level GPU mapping or fence is exposed.

The new KPI frame budgets cover the service's transported compressed CPU bytes
(64 MiB/client, 128 MiB/process), not this native pool or the decoder's output
leases. The selected VP9/AV1 scratch-size plans describe additional future owner
resources; returning those sizes allocates neither CPU surface storage nor GPU
memory. These categories are not an observed total GPU allocation.

## Validation boundaries

`Tests/surface_tests.cpp` uses standard CRC-32C vectors, independently specified
1080p/4K byte counts, odd-width chroma geometry, malformed extents and overflow
cases. Under macOS it additionally allocates real NV12/P010 native surfaces at
1080p and 4K, exercises capacity exhaustion, renderer retains, read-lock
pinning and survival across pool destruction. The macOS cases require a real
Apple runtime and cannot be established by the Linux portable tests.

None of these tests decode a compressed frame or certify GPU access. Native
allocation success establishes only allocation and lifetime behavior on the
machine where that test ran.

Phase III's KPI suite also exercises these production Surface functions and
the linear metadata contract. All eleven portable suites pass locally with
ASan/UBSan (`detect_leaks=0`, so no local leak-check qualification).
[QUALITY.md](QUALITY.md) records Phase III macOS builds, native surface reruns
and analysis against exact commits and CI runs. The retained Phase II native
results qualify only their recorded revision. Activated-dext/client runtime
and Acer execution remain unqualified.

Primary API references:

- [CVPixelBufferPool](https://developer.apple.com/documentation/corevideo/cvpixelbufferpool)
- [Allocation threshold](https://developer.apple.com/documentation/corevideo/kcvpixelbufferpoolallocationthresholdkey)
- [IOSurface-backed pixel buffers](https://developer.apple.com/documentation/corevideo/kcvpixelbufferiosurfacepropertieskey)
- [CPU buffer locking](https://developer.apple.com/documentation/corevideo/cvpixelbufferlockbaseaddress(_:_:))
- [IOSurface allocation size](https://developer.apple.com/documentation/iosurface/iosurfacegetallocsize(_:))
- [IOSurface base address](https://developer.apple.com/documentation/iosurface/iosurfacegetbaseaddress(_:))
- [IOSurface plane base address](https://developer.apple.com/documentation/iosurface/iosurfacegetbaseaddressofplane(_:_:))
- [CRC-32C test vectors, RFC 3720 appendix B.4](https://www.rfc-editor.org/rfc/rfc3720#appendix-B.4)
