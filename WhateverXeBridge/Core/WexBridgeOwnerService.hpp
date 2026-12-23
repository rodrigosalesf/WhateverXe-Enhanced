// WexBridgeOwnerService.hpp - owner-side cooperative service contract and bounded service
// state machine. SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// Fixed-size, versioned request/response records exchanged between a userspace client and
// the service WhateverXe owns, plus the loopback backend used to prove the contract end to
// end before any engine work exists.
//
// Contract rules:
//   * No pointer and no user-supplied address crosses the boundary. The owner allocates
//     every storage-backed resource, assigns it an address inside the abstract window and
//     hands the client handles only; the client can never name memory the owner does not
//     already hold.
//   * Every request carries the ABI magic, the major/minor it was built against and its own
//     byte size. A mismatch is refused with AbiMismatch instead of being guessed.
//   * A request is never executed directly. It first passes the WexBridgeCore admission,
//     ownership, quota, bounds, arbitration and recovery rules, and only already-validated
//     work reaches the backend.
//   * The backend runs against owner-held storage only. The loopback backend performs a
//     bounded copy inside that storage and reports hardwareDispatch = false: it proves the
//     contract (submit -> dispatch -> completion -> fence -> readback), it is not hardware
//     execution, and FeatureHardwareSubmission stays non-negotiable.
//   * Every table is fixed size and every operation has bounded cost. This header performs
//     no allocation of its own, has no STL, no exceptions and no RTTI.
//
// Threading: an OwnerService is serialised by its embedder - an IOLock in the kernel
// transport, the harness lock in the host tests.

#ifndef WEXBRIDGE_OWNER_SERVICE_HPP
#define WEXBRIDGE_OWNER_SERVICE_HPP

#include "WexBridgeCore.hpp"

namespace WexBridge {

// ---------------------------------------------------------------------------------------------
// Record bounds
// ---------------------------------------------------------------------------------------------

// One structure argument crosses IOKit in-band, bounded by io_struct_inband_t (4096
// bytes). A larger record is handed over out-of-line instead: the kernel then wraps the
// caller's own pages in a descriptor, so the service would be acting on memory the caller
// can still change after admission. The owner contract keeps both records inside that
// window, which makes every byte the service reads a copy the kernel took before dispatch.
// OwnerResponse carries the larger fixed header (184 bytes), so it is what sizes the
// shared payload budget: 4096 - 184 = 3912, leaving OwnerRequest at 4008 bytes.
constexpr uint32_t OwnerInbandBytes = 4096u;
constexpr uint32_t OwnerMaxPayload = OwnerInbandBytes - 184u;
// Largest single owner allocation the service will make for one resource.
constexpr uint64_t OwnerMaxBlockBytes = 8ull * 1024 * 1024;
// Owner addresses are handed out from the abstract window on this granularity.
constexpr uint64_t OwnerAddressAlign = 4096ull;

// ---------------------------------------------------------------------------------------------
// Operations
// ---------------------------------------------------------------------------------------------

enum OwnerOp : uint32_t {
    OwnerQuery          = 1,  // state, capabilities, limits, backend identity (always allowed)
    OwnerOpen           = 2,  // ABI negotiation + client admission
    OwnerClose          = 3,  // client teardown, releases every resource it owns
    OwnerCreateResource = 4,  // owner allocates storage-backed resources, returns a handle
    OwnerReleaseResource= 5,
    OwnerUpload         = 6,  // client bytes -> owner resource
    OwnerDownload       = 7,  // owner resource -> client bytes
    OwnerSubmit         = 8,  // bounded, validated job admission
    OwnerPump           = 9,  // dispatch one queued job, run the backend, complete it
    OwnerWaitFence      = 10, // non-blocking fence poll (tick + query)
    OwnerStats          = 11, // counters
};

inline const char *ownerOpName(uint32_t op) {
    switch (op) {
        case OwnerQuery: return "query";
        case OwnerOpen: return "open";
        case OwnerClose: return "close";
        case OwnerCreateResource: return "create-resource";
        case OwnerReleaseResource: return "release-resource";
        case OwnerUpload: return "upload";
        case OwnerDownload: return "download";
        case OwnerSubmit: return "submit";
        case OwnerPump: return "pump";
        case OwnerWaitFence: return "wait-fence";
        case OwnerStats: return "stats";
    }
    return "unknown";
}

// ---------------------------------------------------------------------------------------------
// Records (ABI: fixed layout, no pointers, explicit sizes)
// ---------------------------------------------------------------------------------------------

struct OwnerOpenArgs {
    uint64_t features;    // requested FeatureBit mask
    uint64_t quotaBytes;  // 0 = default quota
    uint32_t engines;     // requested EngineBit mask
    uint32_t reserved;
};

// Flags for OwnerCreateResource. ABI 1.1 added them without changing sizeof(OwnerRequest):
// the argument union is sized by OwnerSubmitArgs, so the create record had room.
constexpr uint32_t OwnerCreateFlagIOSurface = 1u << 0;

struct OwnerCreateArgs {
    uint32_t kind;        // ResourceKind
    uint32_t format;      // SurfaceFormat for Surface, 0 otherwise
    uint32_t engines;     // engine mask for Context, 0 otherwise
    uint32_t flags;       // OwnerCreateFlag bits; must be 0 unless importing
    uint64_t surfaceID;   // producer surface ID when OwnerCreateFlagIOSurface is set
    uint64_t sizeBytes;   // Buffer/Surface owner storage; 0 when importing
};

struct OwnerIoArgs {
    uint32_t resource;
    uint32_t reserved;
    uint64_t offset;      // byte offset inside the resource
    uint64_t bytes;       // transfer length (Upload/Download)
};

struct OwnerFenceArgs {
    uint32_t resource;    // fence handle
    uint32_t reserved;
    uint64_t value;       // fence value to wait for
    uint64_t timeoutNs;   // reserved; 0 = poll only (the service never blocks)
};

struct OwnerSubmitArgs {
    uint32_t context;
    uint32_t engine;      // exactly one EngineBit
    uint32_t srcResource;
    uint32_t dstResource; // 0 = no destination
    uint32_t fence;       // 0 = no fence
    uint32_t timeoutMs;   // 0 = default
    uint32_t srcBytes;
    uint32_t dstBytes;
    uint64_t srcOffset;
    uint64_t dstOffset;
    uint64_t fenceValue;  // strictly increasing for a given fence
};

struct OwnerPumpArgs {
    uint32_t engine;
    uint32_t reserved;
    uint64_t reserved2[2];
};

struct OwnerRequest {
    uint32_t magic;        // AbiMagic
    uint16_t major;        // AbiMajor of the caller
    uint16_t minor;        // AbiMinor of the caller
    uint32_t structBytes;  // sizeof(OwnerRequest) as compiled by the caller
    uint32_t op;           // OwnerOp
    uint32_t client;       // session handle (0 for OwnerOpen/OwnerQuery)
    uint32_t flags;        // must be 0
    uint32_t reserved;     // must be 0
    union {
        OwnerOpenArgs open;
        OwnerCreateArgs create;
        OwnerIoArgs io;
        OwnerFenceArgs fence;
        OwnerSubmitArgs submit;
        OwnerPumpArgs pump;
    } args;
    uint32_t payloadBytes; // bytes valid in payload (Upload only)
    uint32_t payloadPad;
    uint8_t payload[OwnerMaxPayload];
};

struct OwnerResponse {
    uint32_t magic;        // AbiMagic
    uint16_t major;        // AbiMajor of the service
    uint16_t minor;        // AbiMinor of the service
    uint32_t structBytes;  // sizeof(OwnerResponse) as compiled by the service
    uint32_t op;           // echoed OwnerOp
    int32_t status;        // Status of this operation
    uint32_t state;        // BridgeState after the operation
    uint32_t hardwareDispatch; // 0 for every backend until a qualified one exists
    uint32_t handle;       // client / resource / job handle
    uint32_t handle2;
    uint32_t payloadBytes; // bytes valid in payload (Download only)
    uint32_t engines;
    uint32_t family;       // FamilyCode
    uint32_t display;      // DisplayCode
    uint32_t gt;           // GtCode
    uint64_t value;        // gpuAddress / fence value / negotiated features
    uint64_t value2;
    char backend[16];      // NUL-terminated backend name
    uint64_t u64[8];
    uint32_t u32[8];
    uint8_t payload[OwnerMaxPayload];
};

static_assert(sizeof(OwnerRequest) == 4008, "WexBridge owner request layout changed");
static_assert(sizeof(OwnerRequest) <= OwnerInbandBytes, "request must stay one in-band copy");
static_assert(sizeof(OwnerResponse) == OwnerInbandBytes, "response must stay one in-band copy");

// Zero a record in place. A plain `record = Record{}` materialises a full-size temporary
// on the stack, which at -O0 costs one extra record per frame and breaks the kernel's
// per-function frame budget; the byte loop keeps the frame flat.
template <typename Record>
inline void ownerZeroRecord(Record &record) {
    uint8_t *bytes = reinterpret_cast<uint8_t *>(&record);
    for (size_t i = 0; i < sizeof(Record); ++i) bytes[i] = 0;
}

// Fill an existing record in place: correct magic, ABI version and byte size, everything
// else zero. The kernel transport uses this instead of ownerMakeRequest, because returning
// a full record by value hands the caller a record-sized stack frame that the kernel's
// per-function frame budget does not allow.
inline void ownerMakeRequestInto(OwnerRequest &req, uint32_t op, uint32_t client = 0) {
    ownerZeroRecord(req);
    req.magic = AbiMagic;
    req.major = AbiMajor;
    req.minor = AbiMinor;
    req.structBytes = static_cast<uint32_t>(sizeof(OwnerRequest));
    req.op = op;
    req.client = client;
}

// Userspace convenience wrapper. Host tools and tests have no frame budget, so building
// the record by value is fine there.
inline OwnerRequest ownerMakeRequest(uint32_t op, uint32_t client = 0) {
    OwnerRequest req {};
    ownerMakeRequestInto(req, op, client);
    return req;
}

// ---------------------------------------------------------------------------------------------
// Backend interface
// ---------------------------------------------------------------------------------------------

// Bounded byte copy used by the loopback backend and by upload/download.
inline void ownerLoopbackCopy(void *destination, const void *source, uint64_t bytes) {
    uint8_t *d = static_cast<uint8_t *>(destination);
    const uint8_t *s = static_cast<const uint8_t *>(source);
    for (uint64_t i = 0; i < bytes; ++i) d[i] = s[i];
}

// Work the core has already validated: both pointers live inside owner storage, the ranges
// fit their resources and the job passed ownership/quota/bounds checks.
struct OwnerBackendJob {
    const void *src;
    void *dst;
    uint32_t bytes;
    uint32_t engine;      // EngineBit the job was arbitrated onto
    uint64_t sequence;    // bridge job sequence, for traceability
};

// A producer-owned surface the owner is allowed to address. The pointer is the producer's
// storage: the owner validates the range exactly as it does for its own allocations, and the
// producer keeps ownership of the memory itself.
struct OwnerSurfaceView {
    void *pointer;
    uint64_t sizeBytes;   // total allocation the owner may address
    uint64_t rowBytes;
    uint64_t width;
    uint64_t height;
    uint32_t format;      // SurfaceFormat reported by the producer
    uint32_t reserved;
};

struct OwnerBackend {
    const char *name;     // reported in OwnerResponse::backend
    uint32_t hardwareDispatch; // must stay 0 until a backend is qualified on hardware
    // Execute one validated dispatch. Returns the completion status the core records.
    Status (*execute)(void *context, const OwnerBackendJob &job);
    // Owner storage for resources. The returned pointer never leaves the owner.
    void *(*allocate)(void *context, uint64_t bytes);
    // Called for every block the owner drops, including imported surfaces: a backend that did
    // not allocate the storage drops its import record here instead of freeing it.
    void (*release)(void *context, void *pointer, uint64_t bytes);
    // Resolve a producer surface to storage the owner can address. Optional: a backend that
    // leaves this null makes OwnerCreateResource with OwnerCreateFlagIOSurface fail with
    // Status::NotSupported rather than pretend the import worked.
    Status (*importSurface)(void *context, uint64_t surfaceID, OwnerSurfaceView *out);
};

// Contract-proof backend: a bounded copy inside owner storage. It touches no MMIO, no
// register and no engine, and its OwnerBackend::hardwareDispatch is 0 by construction.
inline Status ownerLoopbackExecute(void *context, const OwnerBackendJob &job) {
    (void)context;
    if (!job.src || !job.dst || !job.bytes) return Status::InvalidArgument;
    if (job.bytes > MaxJobBytes) return Status::OutOfBounds;
    ownerLoopbackCopy(job.dst, job.src, job.bytes);
    return Status::Ok;
}

// ---------------------------------------------------------------------------------------------
// Service state
// ---------------------------------------------------------------------------------------------

struct OwnerBlock {
    bool live;
    uint32_t resource;    // resource handle that owns this storage
    uint64_t gpuAddress;  // address inside the abstract window
    uint64_t sizeBytes;
    void *pointer;        // owner-held storage; never published
};

struct OwnerService {
    Bridge bridge;
    const OwnerBackend *backend;
    void *backendContext;
    OwnerBlock blocks[MaxResources];
    bool enabled;
};

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------

inline void ownerCopyString(char *destination, uint32_t capacity, const char *source) {
    if (!capacity) return;
    uint32_t i = 0;
    if (source) {
        for (; i + 1u < capacity && source[i]; ++i) destination[i] = source[i];
    }
    for (; i < capacity; ++i) destination[i] = '\0';
}

inline void ownerFreeBlock(OwnerService &s, uint32_t index) {
    OwnerBlock &block = s.blocks[index];
    if (!block.live) return;
    if (s.backend && s.backend->release) s.backend->release(s.backendContext, block.pointer, block.sizeBytes);
    block = OwnerBlock {};
}

inline Status ownerBlockFor(OwnerService &s, uint32_t resource, uint32_t *indexOut, Status &st) {
    for (uint32_t i = 0; i < MaxResources; ++i) {
        if (s.blocks[i].live && s.blocks[i].resource == resource) {
            if (indexOut) *indexOut = i;
            st = Status::Ok;
            return Status::Ok;
        }
    }
    st = Status::NotMapped;
    return Status::NotMapped;
}

// First-fit address assignment inside the abstract window. Released blocks become available
// again, so a long-lived service never exhausts the window while blocks stay within quota.
// Each collision advances past one live block, so the loop is bounded by MaxResources.
inline bool ownerAllocAddress(const OwnerService &s, uint64_t span, uint64_t *out) {
    if (!out || !span) return false;
    const uint64_t windowEnd = AddressWindowBase + AddressWindowSize;
    uint64_t candidate = AddressWindowBase;
    for (uint32_t guard = 0; guard <= MaxResources; ++guard) {
        if (span > windowEnd - candidate) return false;
        const uint64_t candidateEnd = candidate + span;
        uint64_t advanceTo = 0;
        for (uint32_t i = 0; i < MaxResources; ++i) {
            const OwnerBlock &block = s.blocks[i];
            if (!block.live) continue;
            const uint64_t blockStart = block.gpuAddress;
            const uint64_t blockEnd = blockStart + alignUp64(block.sizeBytes, OwnerAddressAlign);
            if (candidate < blockEnd && blockStart < candidateEnd && blockEnd > advanceTo)
                advanceTo = blockEnd;
        }
        if (!advanceTo) { *out = candidate; return true; }
        candidate = alignUp64(advanceTo, OwnerAddressAlign);
    }
    return false;
}

// Resolve an address range to owner storage. The range must fit a single live block.
inline Status ownerResolve(OwnerService &s, uint64_t address, uint64_t bytes, void **out) {
    if (out) *out = nullptr;
    if (!out || !address || !bytes) return Status::InvalidArgument;
    for (uint32_t i = 0; i < MaxResources; ++i) {
        const OwnerBlock &block = s.blocks[i];
        if (!block.live || address < block.gpuAddress) continue;
        const uint64_t delta = address - block.gpuAddress;
        if (delta > block.sizeBytes || bytes > block.sizeBytes - delta) continue;
        *out = static_cast<uint8_t *>(block.pointer) + delta;
        return Status::Ok;
    }
    return Status::NotMapped;
}

// Drop every block a closing client owns. Called before closeClient retires the handles.
inline void ownerReleaseClientBlocks(OwnerService &s, uint32_t clientHandle) {
    Status st = Status::Ok;
    uint32_t ci = 0;
    if (!clientAt(s.bridge, clientHandle, &ci, st)) return;
    for (uint32_t i = 0; i < MaxResources; ++i) {
        const OwnerBlock &block = s.blocks[i];
        if (!block.live) continue;
        uint32_t ri = 0;
        ResourceSlot *slot = resourceAt(s.bridge, block.resource, &ri, st);
        if (!slot || slot->ownerClient != ci + 1) continue;
        ownerFreeBlock(s, i);
    }
}

// ---------------------------------------------------------------------------------------------
// Service lifecycle
// ---------------------------------------------------------------------------------------------

inline Status ownerInit(OwnerService &s, const DeviceInfo &info, bool enabled,
                        const OwnerBackend *backend, void *backendContext, uint64_t nowNs) {
    for (uint32_t i = 0; i < MaxResources; ++i) s.blocks[i] = OwnerBlock {};
    s.backend = backend;
    s.backendContext = backendContext;
    s.enabled = false;
    const Status st = initBridge(s.bridge, info, enabled, nowNs);
    if (st != Status::Ok) return st;
    if (!backend || !backend->execute || !backend->allocate || !backend->release) {
        s.enabled = false;
        return Status::NotSupported;
    }
    s.enabled = true;
    return Status::Ok;
}

inline void ownerShutdown(OwnerService &s) {
    for (uint32_t i = 0; i < MaxResources; ++i) ownerFreeBlock(s, i);
    shutdownBridge(s.bridge);
    s.enabled = false;
}

// ---------------------------------------------------------------------------------------------
// Dispatch of one validated job through the bound backend
// ---------------------------------------------------------------------------------------------

inline Status ownerPump(OwnerService &s, uint32_t engine, uint64_t nowNs, OwnerResponse &res) {
    tick(s.bridge, nowNs);
    JobDispatch d {};
    Status st = dispatchOne(s.bridge, engine, nowNs, &d);
    if (st == Status::NotFound) {
        res.u64[0] = 0; // nothing was queued for this engine
        return Status::Ok;
    }
    if (st != Status::Ok) return st;

    res.handle = d.job;
    res.value = d.sequence;
    res.u64[0] = 1;          // a job was dispatched and completed
    res.u64[1] = d.sequence;

    // A job with no destination only has to reach completion (fence signal); there is no
    // storage transfer for the backend to run.
    if (!d.dstGpuAddress) {
        res.u64[2] = 0;
        return completeJob(s.bridge, d.job, Status::Ok);
    }

    void *src = nullptr;
    void *dst = nullptr;
    Status rs = ownerResolve(s, d.srcGpuAddress, d.srcBytes, &src);
    if (rs == Status::Ok) rs = ownerResolve(s, d.dstGpuAddress, d.dstBytes, &dst);
    if (rs != Status::Ok || !src || !dst) {
        const Status failure = (rs != Status::Ok) ? rs : Status::NotMapped;
        res.u64[2] = 0;
        completeJob(s.bridge, d.job, failure);
        return failure;
    }
    if (d.srcBytes != d.dstBytes) {
        res.u64[2] = 0;
        completeJob(s.bridge, d.job, Status::InvalidArgument);
        return Status::InvalidArgument;
    }

    OwnerBackendJob job { src, dst, d.dstBytes, d.engine, d.sequence };
    const Status executed = s.backend->execute(s.backendContext, job);
    const Status completed = completeJob(s.bridge, d.job, executed);

    res.u64[2] = d.dstBytes;  // bytes the backend processed
    return (completed != Status::Ok) ? completed : executed;
}

// ---------------------------------------------------------------------------------------------
// Request handling
// ---------------------------------------------------------------------------------------------

inline Status ownerHandle(OwnerService &s, const OwnerRequest &req, OwnerResponse &res, uint64_t nowNs) {
    ownerZeroRecord(res);
    res.magic = AbiMagic;
    res.major = AbiMajor;
    res.minor = AbiMinor;
    res.structBytes = static_cast<uint32_t>(sizeof(OwnerResponse));
    res.op = req.op;
    res.hardwareDispatch = s.backend ? s.backend->hardwareDispatch : 0u;
    ownerCopyString(res.backend, static_cast<uint32_t>(sizeof(res.backend)),
                    s.backend ? s.backend->name : nullptr);

    Status st = Status::Ok;
    if (req.magic != AbiMagic || req.structBytes != sizeof(OwnerRequest) ||
        req.major != AbiMajor || req.minor > AbiMinor) {
        st = Status::AbiMismatch;
    } else if (req.flags != 0u || req.reserved != 0u) {
        st = Status::InvalidArgument;
    } else if (req.op != OwnerQuery && !s.enabled) {
        st = Status::Inactive;
    } else {
        switch (req.op) {
        case OwnerQuery: {
            const Bridge &b = s.bridge;
            res.state = b.state;
            res.family = b.caps.family;
            res.display = b.caps.display;
            res.gt = b.caps.gt;
            res.engines = b.caps.engines;
            res.value = b.caps.features;
            res.value2 = b.caps.decodeCodecs;
            res.u64[0] = b.caps.encodeCodecs;
            res.u64[1] = b.recoveryEpoch;
            res.u64[2] = b.activeClients;
            res.u64[3] = b.limits.maxJobBytes;
            res.u64[4] = b.limits.addressWindowBase;
            res.u64[5] = b.limits.addressWindowSize;
            res.u64[6] = b.limits.defaultClientQuota;
            res.u64[7] = b.stats.jobsCompleted;
            res.u32[0] = b.caps.maxSurfaceDimension;
            res.u32[1] = b.caps.maxMediaDimension;
            res.u32[2] = s.enabled ? 1u : 0u;
            res.u32[3] = static_cast<uint32_t>(b.stats.jobsSubmitted);
            res.u32[4] = static_cast<uint32_t>(b.stats.jobsFailed);
            break;
        }
        case OwnerOpen: {
            uint32_t client = 0;
            st = openClient(s.bridge, makeAbiHeader(req.major, req.minor),
                            req.args.open.features, req.args.open.engines,
                            req.args.open.quotaBytes, nowNs, &client);
            if (st == Status::Ok) {
                res.handle = client;
                res.value = clientFeatures(s.bridge, client);
                uint64_t used = 0, quota = 0;
                uint32_t count = 0;
                if (clientUsage(s.bridge, client, &used, &quota, &count) == Status::Ok) {
                    res.u64[0] = quota;
                    res.u64[1] = used;
                    res.u32[0] = count;
                }
                uint32_t idx = 0, gen = 0;
                if (decodeHandle(client, MaxClients, &idx, &gen) && s.bridge.clients[idx].live &&
                    s.bridge.clients[idx].generation == gen) {
                    res.engines = s.bridge.clients[idx].engines;
                }
            }
            break;
        }
        case OwnerClose:
            ownerReleaseClientBlocks(s, req.client);
            st = closeClient(s.bridge, req.client);
            break;
        case OwnerCreateResource: {
            ResourceRequest r {};
            r.structBytes = static_cast<uint32_t>(sizeof(ResourceRequest));
            r.kind = req.args.create.kind;
            r.format = req.args.create.format;
            r.engines = req.args.create.engines;
            r.sizeBytes = req.args.create.sizeBytes;
            if (req.args.create.flags & ~OwnerCreateFlagIOSurface) {
                st = Status::InvalidArgument;
                break;
            }
            const bool needsStorage = r.kind == static_cast<uint32_t>(ResourceKind::Buffer) ||
                                      r.kind == static_cast<uint32_t>(ResourceKind::Surface);
            const bool importing = needsStorage &&
                                   (req.args.create.flags & OwnerCreateFlagIOSurface) != 0;
            if (!importing && req.args.create.surfaceID != 0u) {
                st = Status::InvalidArgument;
                break;
            }
            if (importing && (r.kind != static_cast<uint32_t>(ResourceKind::Surface) ||
                              req.args.create.surfaceID == 0u)) {
                st = Status::InvalidArgument;
                break;
            }

            // An imported surface is created by someone else: the owner asks the backend for
            // its storage, then treats it exactly like its own allocation for addressing,
            // quota, bounds and release. A backend without an import hook refuses the
            // request instead of handing out storage it does not own.
            OwnerSurfaceView view {};
            if (importing) {
                if (!s.backend || !s.backend->importSurface || !s.backend->release) {
                    st = Status::NotSupported;
                    break;
                }
                st = s.backend->importSurface(s.backendContext, req.args.create.surfaceID, &view);
                if (st != Status::Ok) break;
                if (!view.pointer || !view.sizeBytes) {
                    st = Status::Internal;
                    break;
                }
                r.flags = static_cast<uint32_t>(ResourceFlagIOSurfaceImport);
                r.surfaceID = req.args.create.surfaceID;
                r.sizeBytes = view.sizeBytes;
            }
            if (needsStorage && r.sizeBytes > OwnerMaxBlockBytes) {
                if (importing) s.backend->release(s.backendContext, view.pointer, view.sizeBytes);
                st = Status::OutOfBounds;
                break;
            }
            uint64_t address = 0;
            if (needsStorage) {
                const uint64_t span = alignUp64(r.sizeBytes, OwnerAddressAlign);
                if (!ownerAllocAddress(s, span, &address)) {
                    if (importing) s.backend->release(s.backendContext, view.pointer, view.sizeBytes);
                    st = Status::OutOfBounds;
                    break;
                }
                r.gpuAddress = address;
            }
            uint32_t resource = 0;
            st = createResource(s.bridge, req.client, r, &resource);
            if (st != Status::Ok) {
                if (importing) s.backend->release(s.backendContext, view.pointer, view.sizeBytes);
                break;
            }
            res.handle = resource;
            res.value = address;
            res.u64[0] = r.sizeBytes;
            if (needsStorage) {
                void *pointer = importing ? view.pointer
                                          : s.backend->allocate(s.backendContext, r.sizeBytes);
                uint32_t slot = MaxResources;
                if (pointer) {
                    for (uint32_t i = 0; i < MaxResources; ++i) {
                        if (!s.blocks[i].live) { slot = i; break; }
                    }
                }
                if (!pointer || slot == MaxResources) {
                    if (pointer) s.backend->release(s.backendContext, pointer, r.sizeBytes);
                    releaseResource(s.bridge, req.client, resource);
                    res.handle = 0;
                    st = pointer ? Status::QuotaExceeded : Status::Overflow;
                    break;
                }
                s.blocks[slot].live = true;
                s.blocks[slot].resource = resource;
                s.blocks[slot].gpuAddress = address;
                s.blocks[slot].sizeBytes = r.sizeBytes;
                s.blocks[slot].pointer = pointer;
            }
            break;
        }
        case OwnerReleaseResource: {
            const uint32_t resource = req.args.io.resource;
            st = releaseResource(s.bridge, req.client, resource);
            if (st != Status::Ok) break;
            uint32_t slot = 0;
            Status lookup = Status::Ok;
            if (ownerBlockFor(s, resource, &slot, lookup) == Status::Ok) ownerFreeBlock(s, slot);
            break;
        }
        case OwnerUpload:
        case OwnerDownload: {
            // The transfer length is io.bytes for both directions; a download fills the
            // response payload with exactly that many bytes. An upload must carry exactly
            // the bytes it claims, so a stale length can never over-read the record.
            const uint64_t bytes = req.args.io.bytes;
            if (bytes == 0u || bytes > OwnerMaxPayload) {
                st = Status::InvalidArgument;
                break;
            }
            if (req.op == OwnerUpload && req.payloadBytes != bytes) {
                st = Status::InvalidArgument;
                break;
            }
            Status lookup = Status::Ok;
            uint32_t ci = 0;
            if (!clientAt(s.bridge, req.client, &ci, lookup)) { st = lookup; break; }
            uint32_t ri = 0;
            ResourceSlot *slot = resourceAt(s.bridge, req.args.io.resource, &ri, lookup);
            if (!slot) { st = lookup; break; }
            if (slot->ownerClient != ci + 1) { st = Status::OwnershipViolation; break; }
            if (slot->kind != static_cast<uint32_t>(ResourceKind::Buffer) &&
                slot->kind != static_cast<uint32_t>(ResourceKind::Surface)) {
                st = Status::InvalidArgument;
                break;
            }
            if (!rangeFits(req.args.io.offset, bytes, slot->sizeBytes)) {
                st = Status::OutOfBounds;
                break;
            }
            uint32_t blockIndex = 0;
            if (ownerBlockFor(s, req.args.io.resource, &blockIndex, lookup) != Status::Ok) {
                st = Status::NotMapped;
                break;
            }
            uint8_t *base = static_cast<uint8_t *>(s.blocks[blockIndex].pointer);
            if (!base) { st = Status::Internal; break; }
            if (req.op == OwnerUpload) {
                ownerLoopbackCopy(base + req.args.io.offset, req.payload, bytes);
            } else {
                ownerLoopbackCopy(res.payload, base + req.args.io.offset, bytes);
                res.payloadBytes = static_cast<uint32_t>(bytes);
            }
            res.value = bytes;
            res.u64[0] = bytes;
            break;
        }
        case OwnerSubmit: {
            SubmitRequest sr {};
            sr.structBytes = static_cast<uint32_t>(sizeof(SubmitRequest));
            sr.context = req.args.submit.context;
            sr.engine = req.args.submit.engine;
            sr.srcResource = req.args.submit.srcResource;
            sr.dstResource = req.args.submit.dstResource;
            sr.fence = req.args.submit.fence;
            sr.timeoutMs = req.args.submit.timeoutMs;
            sr.flags = 0;
            sr.srcOffset = req.args.submit.srcOffset;
            sr.dstOffset = req.args.submit.dstOffset;
            sr.srcBytes = req.args.submit.srcBytes;
            sr.dstBytes = req.args.submit.dstBytes;
            sr.fenceValue = req.args.submit.fenceValue;
            uint32_t job = 0;
            st = submitJob(s.bridge, req.client, sr, nowNs, &job);
            if (st == Status::Ok) res.handle = job;
            break;
        }
        case OwnerPump:
            st = ownerPump(s, req.args.pump.engine, nowNs, res);
            break;
        case OwnerWaitFence: {
            tick(s.bridge, nowNs);
            uint64_t value = 0;
            bool error = false;
            st = fenceQuery(s.bridge, req.client, req.args.fence.resource, &value, &error);
            res.value = value;
            if (st != Status::Ok) break;
            if (error) { st = Status::RecoveryRequired; break; }
            st = (value >= req.args.fence.value) ? Status::Ok : Status::Pending;
            break;
        }
        case OwnerStats: {
            const Stats &stats = s.bridge.stats;
            res.state = s.bridge.state;
            res.u64[0] = stats.clientsOpened;
            res.u64[1] = stats.resourcesCreated;
            res.u64[2] = stats.resourcesReleased;
            res.u64[3] = stats.jobsSubmitted;
            res.u64[4] = stats.jobsDispatched;
            res.u64[5] = stats.jobsCompleted;
            res.u64[6] = stats.jobsFailed;
            res.u64[7] = stats.jobsTimedOut;
            res.u32[0] = stats.waitsRegistered;
            res.u32[1] = stats.waitsSatisfied;
            res.u32[2] = stats.recoveries;
            res.u32[3] = s.bridge.recoveryEpoch;
            break;
        }
        default:
            st = Status::NotSupported;
            break;
        }
    }

    res.status = static_cast<int32_t>(st);
    res.state = s.bridge.state;
    return st;
}

} // namespace WexBridge

#endif // WEXBRIDGE_OWNER_SERVICE_HPP
