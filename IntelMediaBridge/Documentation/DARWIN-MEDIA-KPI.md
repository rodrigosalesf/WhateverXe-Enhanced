# DarwinMediaKPI — Linux-to-macOS Media Compatibility Bridge

DarwinMediaKPI is an implemented, selective CPU compatibility layer consumed by
IntelMediaHAL and IntelMediaSurface. It is **not a connected iHD GPU backend**.
The selected Intel resource algorithms run in production preparation; the
missing GPU-owner operations return an explicit unavailable result. Scope is
Alder Lake-P 8086:46A3, x86_64, NV12/P010, initially up to 3840×2160.

## Production composition

`Sources/DarwinMediaKPI/Runtime.{hpp,cpp}` implements CPU resources, checked
arithmetic, domain identification and explicit owner dependency reporting.
`MediaResources.{hpp,cpp}` implements selected Gen12 scratch-resource sizing
and the linear memory descriptor contract shared with IntelMediaSurface.
CMake installs `libDarwinMediaKPI.a` and its headers. The Xcode dext and client
targets compile the same portable source with different domain identification.

The actual call paths are:

| Consumer | KPI use | Observable effect |
| --- | --- | --- |
| `Service::dispatchFrontend(BEGIN_FRAME)` | `CpuBuffer::allocate` | Reserves client/process capacity, allocates real CPU bytes, rolls back on failure |
| `APPEND_FRAME` | `CpuBuffer::write` | Bounded writes to that owned storage; complete input required before parse |
| Cancel, commit, flush, reset and destruction | `CpuBuffer::reset` | Releases allocation and both reservations exactly once |
| `PREPARE_VP9` | `planVp9Scratch` after `prepareCompressed` | Produces source-based sizes for eleven selected iHD resources of the actual prepared picture |
| `PREPARE_AV1` | `planAv1Temporal` after `Av1Frontend::prepare` | Produces segment-ID/motion-vector sizes for the actual SB64/SB128 picture |
| `RESOURCE_PLAN` | Stored transactional plan | Returns only the matching prepared transaction; after commit/cancel it is unavailable |
| Surface layout, validation and CRC spans | Checked arithmetic and `validateLinearImage` | Existing NV12/P010 consumers validate pitch, offsets, storage extents and nonoverlap |
| Query/hardware admission | `cooperativeOwnerStatus` / `requireOwner` | Reports absent capabilities and refuses custom GPU execution |

The dext keeps its real product role: authorized connection, per-client
namespace, bounded transport, codec validation, transaction/state ownership,
CPU quotas and resource preparation. The application does not replace it with
an in-process emulator. `intelmedia-bench` remains a separate software inspector.
NativeVideoToolbox remains the Phase II conditional reference executor.

## Environments are different

| Domain | Implemented here | Boundary |
| --- | --- | --- |
| macOS application user space | CPU KPI, Core, HAL client, CoreVideo/IOSurface, conditional NativeVideoToolbox | Public framework handles retain their documented ownership |
| DriverKit user space | CPU KPI, Core and bounded HAL service; `IMB_DRIVERKIT=1` | Default `IODispatchQueue` serializes the connection; no VideoToolbox, CoreVideo or IOKit kernel code linked into the dext |
| IOKit kernel | No implementation of this KPI library | A future companion requires separate lifetime, allocator, synchronization, privilege and ABI review; a class declaration or SDK header does not supply GPU ownership |

Apple documents [serial DriverKit queues](https://developer.apple.com/documentation/driverkit/iodispatchqueue)
and [default dispatch queue selection](https://developer.apple.com/documentation/driverkit/ioservice/setdispatchqueue).
No pthread lock, Linux spinlock or IOKit command gate is substituted for this
service's DriverKit queue. Application callers serialize each Service/Core
instance. Cross-client capacity accounting uses atomics independently.

## CPU resource and concurrency contract

`CpuBuffer` is noncopyable and movable. It owns exactly one `new (nothrow)[]`
allocation and reservations in two distinct `ByteBudget` objects. Client
reservation failure makes no allocation; process reservation failure returns the
client reservation; allocation failure returns both. A move transfers all four
pieces of ownership. Reset/destruction releases exactly once. Budgets must
outlive their allocations; Service's member order and explicit teardown enforce
that requirement.

The existing limits remain 32 MiB/frame, 64 MiB/client and 128 MiB/process for
frame storage. These are not a total process/GPU-memory limit: parser objects,
allocator bookkeeping, native decoder internals and independent native surface
retains have separate lifetimes. CPU buffers are never returned before the
existing contiguous-write contract has received every byte.

Budget atomics use relaxed ordering because they reserve capacity, not publish
data. Serial queue ownership publishes/accesses each frame. Neither an atomic
counter nor a C++ acquire/release operation implies DMA coherency, an engine
fence, or completed video. No CPU address is cast into a GPU/physical address.

`checkedAdd`, `checkedMultiply` and `checkedAlign` reject overflow without
changing the caller's output. Size planners also publish outputs only on success.
Surface's preexisting API still clears failed layout output, preserving its
different documented contract.

## Memory semantics and Gmm boundary

`CpuVirtual` is host virtual storage. `NativeSurface` describes observable
linear byte ranges under the existing CoreVideo retain/read-lock protocol.
`OwnerGpu` cannot be constructed from those bytes: `validateLinearImage`
returns `OwnerUnavailable` for it. The descriptor validates independent pitch,
offsets and plane extents; it does not infer UV offset as width×height.

The existing Surface producer and validator consume this contract; the pool
and native callback-retention implementation are preserved. This is a selective
MOS/Gmm **metadata adaptation**, not a port of GmmLib's tiled/compressed resource
calculator. Intel Y/Yf tiles, CCS/auxiliary storage, PAT/cache policy, GPU VM,
DMA address and allocation identity remain owner responsibilities. Details are
in [MOS-GMMLIB-INTEGRATION.md](MOS-GMMLIB-INTEGRATION.md).

## ABI 1 additions

All old selectors and record sizes are retained. New records are fixed-width,
little-endian x86_64 structures with compile-time size assertions. Every reply
retains version, request ID, complete record size and explicit status.

| Selector | Request → response | Contract |
| --- | --- | --- |
| 14 `KPI_STATUS` | Query → 56-byte KPI status | Contract version 1; actual compiled execution domain; CPU memory kind; configured target; absent owner mask |
| 15 `RESOURCE_PLAN` | Frame transaction → 160-byte plan | Eleven slots in `ScratchKind` order; VP9 populates all selected sizes; AV1 only CurrentMotionVectors and SegmentIds; show-existing zeros |
| 16 `PREPARE_AV1` | Frame transaction → 96-byte picture summary | Main video/still syntax, order hint, refresh flags and CDF source; no entropy state/pixels |
| 17 `VP9_HEADER_CONTEXT` | Frame transaction → 2104-byte context record | Known key-frame default context plus parsed compressed updates, before tiles; inter/show-existing returns missing_reference |

`FRONTEND_CAPS` revision becomes 2 and advertises both preparation codecs. Its
record size and frame quotas remain unchanged. Capability queries still report
zero hardware codec mask and zero decoded frames for the custom owner path.
Pointers, IOSurface global IDs, physical/GPU addresses, raw commands and register
offsets never cross this ABI.

The key-context operation has a real production computation:
`initializeVp9Probabilities` → preserve signaled segmentation probabilities →
`applyVp9ProbabilityUpdates` → transaction-bound query. It exposes CPU bytes
before tile decoding. Commit/cancel erases readiness and storage; an earlier
key context cannot be returned as an inter context. Frame-parallel streams could
support additional persistent header-only banks in a future implementation;
nonparallel refreshed banks additionally need real tile entropy feedback.

## Missing owner, synchronization and timeout semantics

The current owner capability mask is zero. All eight obligations are missing:
context, resource import, GPU address space, bounded codec submission,
completion fence, coherency, bounded wait, reset/power integration. This is the
concrete blocker recorded by the product. `requireOwner` rejects absent services;
there is no callback table with successful dummy implementations.

This layer does not wait on a GPU, schedule a hardware timeout, cancel DMA or
reset an engine. A deadline without an actual cancellation/retirement contract
would not make those operations safe. CPU transport is synchronous and bounded
in size; an idle client retains its quota until cancel/close/teardown. NativeVT's
existing synchronous OS call still has no enforced completion deadline. No new
timeout/recovery guarantee is inferred from this work.

## Qualification

The KPI suite exercises real allocation, two-budget rollback, moves/destruction,
eight concurrent clients sharing a four-allocation budget, range/overflow and
real Surface consumers. VP9 size expectations come from a separately compiled
unmodified pinned iHD `GetVp9BufferSize` with host wrappers, not from the port.
HAL suites exercise production dispatch through actual preparation and cleanup.
They explicitly model no GPU completion. See [QUALITY.md](QUALITY.md) for actual
build/test/analysis evidence and [PROGRESS.md](PROGRESS.md) for acceptance status.
