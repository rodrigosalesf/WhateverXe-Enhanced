# Selective Intel MOS/GmmLib integration

This phase preserves the imported Intel Media Driver pin
`1b5e6626308a50878b2cd593f7fddc63902597bd` (26.3.5) and GmmLib reference pin
`733c91a19baa65c40f4b1cf95a3991cc8c84d866` (22.10.2). The objective is to reuse
portable resource and codec work while leaving GPU ownership explicit.
No libva dispatcher, Linux ioctl, whole GmmLib/i915 library or proprietary
kernel binary is linked into the product.

## Selective dependency inventory

All Intel paths in this table refer to the pinned media-driver commit.

| Layer / source | Portable part | OS/owner dependency | Phase III result |
| --- | --- | --- | --- |
| `media_common/agnostic/common/os/mos_defs.h`, MOS utility contracts | Types, bounded memory operations, alignment/error semantics | Linux-specific handles/status conventions are not Darwin ABI | Original `Runtime` adapter: CPU buffers, atomic quotas, checked arithmetic; no attempt to impersonate all MOS callbacks |
| `media_driver/agnostic/common/codec/hal/codechal_decode_vp9.cpp` | Probability defaults/update decisions | Buffer save/restore, segment maps and post-tile feedback rely on resources | Existing imports preserved; compressed-header deltas applied to an explicitly known CPU context |
| `media_driver/agnostic/gen12/hw/vdbox/mhw_vdbox_hcp_g12_X.cpp`, `GetVp9BufferSize` | Resource-size calculations | Allocation and rowstore policy belong to owner | Eleven selected non-scalable 4:2:0 cases ported and used after real VP9 preparation |
| `.../mhw_vdbox_avp_g12_X.cpp`, `GetAv1BufferSize` | AV1 segment-ID and temporal-MV sizes | Remaining rowstore/tile/CDF/status and execution resources | Two cases ported and consumed by AV1 preparation; explicitly not a full AV1 allocation plan |
| Gen12 Codec HAL / MHW HCP and AVP command builders | Some packet construction is CPU work | Resource addresses, relocations, scheduling and status ownership | Not imported; CPU-buildable command code cannot be safely connected without owner services |
| `media_driver/linux/common/os/mos_os_specific.c` | High-level operation names/semantics | DRM FD, contexts, resource synchronization, submission | No Darwin syscall equivalence; requests stay unavailable |
| `mos_graphicsresource_specific.cpp`, `mos_gpucontext_specific.cpp` | Descriptive bookkeeping | GEM objects, VM binding, residency, context lifetime, fences | No fabricated handles or CPU-pointer-as-GPU-address conversion |
| `media_softlet/linux/common/os/i915/mos_bufmgr_api.c` and implementations | Interface contract reference | Linux DRM/i915 UAPI and actual Linux owner | Reference-only; not a DriverKit dependency |
| GmmLib `Source/GmmLib/Texture/GmmGen12Texture.cpp` | Format geometry, pitch and plane metadata | SKU/WA, tile format, CCS/aux state, allocation/cache policy | Original checked linear descriptor adaptation reused by Surface; tiled/compressed allocation remains unavailable |
| GmmLib `Source/GmmLib/Resource/GmmResourceInfo.cpp` | Accessors for render pitch, size, plane offsets | ResourceInfo constructed from genuine platform/allocation data | No fake `GMM_RESOURCE_INFO`; observable CPU metadata remains separately typed |
| LibVA `va_dec_vp9.h`, `va_dec_av1.h` | Codec picture/reference description | VA display/surface IDs and driver dispatch | Concepts retained; no VA handle treated as an IOSurface or owner context |
| VPL GPU Runtime async decode | Task/surface ordering | Actual backend and synchronization services | Reference-only; return of syntax parameters is not an MFX sync point |
| Intel Gen12 film-grain feature and `GetFilmGrainKernelInfo` | Grain parameters and scheduling description | Combined nonfree kernel payload and initialized render/state heaps | Parameters/reuse implemented in Core; synthesis and kernel path unavailable |

Primary sources: [iHD Gen12 HCP](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/agnostic/gen12/hw/vdbox/mhw_vdbox_hcp_g12_X.cpp),
[iHD Gen12 AVP](https://github.com/intel/media-driver/blob/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/agnostic/gen12/hw/vdbox/mhw_vdbox_avp_g12_X.cpp),
[MOS](https://github.com/intel/media-driver/tree/1b5e6626308a50878b2cd593f7fddc63902597bd/media_driver/linux/common/os),
[Gmm Gen12 texture](https://github.com/intel/gmmlib/blob/733c91a19baa65c40f4b1cf95a3991cc8c84d866/Source/GmmLib/Texture/GmmGen12Texture.cpp),
[Gmm ResourceInfo](https://github.com/intel/gmmlib/blob/733c91a19baa65c40f4b1cf95a3991cc8c84d866/Source/GmmLib/Resource/GmmResourceInfo.cpp).

## Imported sizing and useful limits

For VP9, width/height are rounded to 64-pixel superblocks before applying the
selected upstream formulas. In scratch-slot order these are deblock line,
deblock tile line/column, metadata line/tile line/tile column, current/collocated
MV, segment IDs and HVD line/tile. The two MV sizes are per-resource requirements,
not a claim about the number of live reference resources in an executing codec.

At 1920×1080, the independently executed original HCP routine yields:

| Resource | 8-bit bytes | 10-bit bytes |
| --- | ---: | ---: |
| Deblock line, each of two selected kinds | 34,560 | 69,120 |
| Deblock tile column | 18,496 | 36,992 |
| Metadata line, each of two selected kinds | 9,600 | 9,600 |
| Metadata tile column | 5,440 | 5,440 |
| Current/collocated MV, each | 293,760 | 293,760 |
| Segment IDs | 32,640 | 32,640 |
| HVD line/tile, each | 1,920 | 1,920 |
| Sum of these eleven selected requirements | 736,256 | 823,872 |

The original pure sizing method was compiled separately with status/assert and
enclosing-class declarations replaced by host equivalents. Its arithmetic was
unchanged. The fixed table is tested against the production port. No MOS GPU
allocation or successful hardware callback is part of that oracle.

AV1 temporal scratch at 1920×1080 is 65,280 segment-ID bytes and 130,560 MV bytes
for SB64; SB128 rounds differently and gives 69,120 / 138,240. Both reflect the
final upstream multiplication by a 64-byte cacheline. These sizes do not include
CDF, decoded surfaces, tile buffers, command/status allocations or film grain.

The planner is CPU metadata that a future reviewed owner adapter can consume.
The dext records the sizes from the current picture and exports them under its
existing session/epoch/transaction checks. It allocates **none** of these as GPU
resources. Show-existing performs no new decode and returns zero new scratch
requirements.

## Gmm adaptation without invented GPU allocation

The existing `makeLinearLayout` is preserved; it is not reimplemented as a
pretend Gen12 tiled layout. Its checked arithmetic and `validateLayout` now
consume KPI helpers and `LinearImageInfo`. The descriptor records the actual
two-plane geometry independently of backing memory kind. NV12/P010 odd-width
chroma needs a complete UV pair; pitch, offsets and allocation size are separate
quantities. This matches the reviewed Gmm format semantics without assuming
that Gmm's platform padding rules describe a CoreVideo allocation.

Linear validation rejects overflow, undersized pitch/storage, overlap and bad
component alignment. `OwnerGpu` returns unavailable. Native CPU read locks and
retains remain in SurfaceDarwin. A successful descriptor validation grants no
GPU address, residency, DMA permission, cache-coherency guarantee or completion.

## Upstream update review

Observed default heads on 2026-12-11 were iHD
`daf46680104dae2127792fc527b318d0a32c46f9` and GmmLib
`8e3f37dffcdd9f3a42fa51fdb1ca226b59a39bb0`. iHD tag 26.4.4 remains
`56103ea61e4aa086c7d93ed18ee7e87784292ff3`. A direct diff of the selected HCP,
AVP and existing VP9 HAL files against iHD's observed head found no changes.
The Gmm Gen12 texture diff widens arithmetic in the 64-KiB slice-pitch-padding
calculation; the KPI's independent arithmetic already uses checked 64-bit
operations and does not import that tiling allocator. No dependency pin was
replaced wholesale.

Additional observed heads: libva `20c92c8a306e9a72bc2985ee81f95447f4a1416e`
(packed encode-header ordering), VPL `2b3e85cc1c5c0b56d5dfc5402eb95bab1e554e38`
(Xe3P OpenCL frame interpolation), FFmpeg `13079a6828fe6a651a52ccf2c0d5f9a3e4de677d`
(large triangle-wave generation fix). These head changes do not supply the
missing ADL-P Darwin owner interface. This is a selective review, not an audit
of every intervening commit. Media Delivery remains archived at its previous
pin; original WhateverXe/Graphics remain at their previously inspected SHAs.

## License and execution gates

Both imported sizing functions carry Intel MIT notices, retained in the
destination. Source/destination SHA-256, exact symbols, modifications and notices
are recorded in `Dependencies/lock.json`. GmmLib remains reference-only;
the new metadata adapter is original code. No GPL kernel implementation,
closed shader, firmware or Apple binary is redistributed. See
[third-party notices](../THIRD_PARTY_NOTICES.md).

Resource sizing, parsing and CPU probability writes reduce portable work still
needed for an iHD backend. They do not resolve owner context/VM, validated submit,
coherency, fence, bounded cancellation or reset/power integration. NativeVT does
not consume these iHD plans. [AV1-VIDEO.md](AV1-VIDEO.md) traces the additional
Gen12 Full-Feature/Free-Kernel dependency and the remaining CDF/grain limits.
