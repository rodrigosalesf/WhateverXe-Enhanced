// WexBridgeCore.hpp - capability negotiation, client isolation, resource ownership, engine
// arbitration, timeline fences, bounded submission validation and recovery state machine.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// Freestanding C++17 (no STL, no exceptions, no RTTI, no dynamic allocation), shared between
// the WhateverXe kernel plugin and host tools/tests.
//
// Threading contract: a Bridge instance is a deterministic state machine and does not lock
// internally. The host serialises access (an IOLock in the kernel adapter; a mutex in tools
// and tests). Every operation has bounded cost and bounded storage: all tables are fixed-size
// arrays and no operation can grow memory or execute for an unbounded number of steps.
//
// Ownership contract: WhateverXe stays the sole owner of the PCI function, registers, display
// engine and hardware queues. The bridge never maps MMIO, never writes a register and never
// accepts raw physical addresses from userspace. Submission validation only proves that a
// request is internally consistent and confined to resources its client owns; actual hardware
// dispatch remains behind a host backend that does not exist in the default configuration.

#ifndef WEXBRIDGE_CORE_HPP
#define WEXBRIDGE_CORE_HPP

#include "WexBridgeAbi.hpp"

namespace WexBridge {

// ---------------------------------------------------------------------------------------------
// Policy bounds (compile-time table capacity; Limits mirrors them for diagnostics)
// ---------------------------------------------------------------------------------------------

constexpr uint32_t MaxClients            = 8;
constexpr uint32_t MaxResources          = 64;
constexpr uint32_t MaxJobs               = 32;
constexpr uint32_t MaxWaiters            = 32;
constexpr uint32_t EngineCount           = 6;
constexpr uint32_t MaxResourcesPerClient = 24;
constexpr uint32_t MaxQueuePerEngine     = 8;
constexpr uint32_t MaxJobBytes           = 64u * 1024u;
constexpr uint32_t DefaultTimeoutMs      = 2000u;
constexpr uint32_t MaxTimeoutMs          = 30000u;
constexpr uint64_t AddressWindowBase     = 0x0000000100000000ull;
constexpr uint64_t AddressWindowSize     = 0x0000000040000000ull; // 1 GiB abstract window
constexpr uint64_t DefaultClientQuota    = 64ull * 1024 * 1024;
constexpr uint64_t MaxClientQuota        = 512ull * 1024 * 1024;
constexpr uint64_t MaxSurfaceBytes       = 512ull * 1024 * 1024;
constexpr uint64_t MaxSurfaceDimension   = 4096;
constexpr uint64_t MaxMediaDimension     = 4096;
constexpr uint32_t SurfaceAlignment      = 64;
constexpr uint32_t MaxTimeoutsBeforeRecovery = 2;

constexpr uint32_t HandleIndexMask = 0xFFu;
constexpr uint32_t HandleGenShift  = 8;
constexpr uint32_t HandleGenMask   = 0xFFFFFFu;

constexpr uint32_t encodeHandle(uint32_t index0, uint32_t generation) {
    return ((generation & HandleGenMask) << HandleGenShift) | ((index0 + 1u) & HandleIndexMask);
}

inline bool decodeHandle(uint32_t handle, uint32_t capacity, uint32_t *index0, uint32_t *generation) {
    const uint32_t rawIndex = handle & HandleIndexMask;
    const uint32_t gen = (handle >> HandleGenShift) & HandleGenMask;
    if (!rawIndex || !gen || rawIndex > capacity) return false;
    *index0 = rawIndex - 1u;
    *generation = gen;
    return true;
}

struct Limits {
    uint32_t maxClients;
    uint32_t maxResources;
    uint32_t maxResourcesPerClient;
    uint32_t maxJobs;
    uint32_t maxWaiters;
    uint32_t maxQueuePerEngine;
    uint32_t maxJobBytes;
    uint32_t defaultTimeoutMs;
    uint32_t maxTimeoutMs;
    uint32_t maxTimeoutsBeforeRecovery;
    uint64_t addressWindowBase;
    uint64_t addressWindowSize;
    uint64_t defaultClientQuota;
    uint64_t maxClientQuota;
    uint64_t maxSurfaceBytes;
    uint64_t maxSurfaceDimension;
};

inline Limits defaultLimits() {
    Limits l {};
    l.maxClients = MaxClients;
    l.maxResources = MaxResources;
    l.maxResourcesPerClient = MaxResourcesPerClient;
    l.maxJobs = MaxJobs;
    l.maxWaiters = MaxWaiters;
    l.maxQueuePerEngine = MaxQueuePerEngine;
    l.maxJobBytes = MaxJobBytes;
    l.defaultTimeoutMs = DefaultTimeoutMs;
    l.maxTimeoutMs = MaxTimeoutMs;
    l.maxTimeoutsBeforeRecovery = MaxTimeoutsBeforeRecovery;
    l.addressWindowBase = AddressWindowBase;
    l.addressWindowSize = AddressWindowSize;
    l.defaultClientQuota = DefaultClientQuota;
    l.maxClientQuota = MaxClientQuota;
    l.maxSurfaceBytes = MaxSurfaceBytes;
    l.maxSurfaceDimension = MaxSurfaceDimension;
    return l;
}

struct DeviceCapabilities {
    uint64_t features;
    uint64_t decodeCodecs;
    uint64_t encodeCodecs;
    uint32_t engines;
    uint32_t family;
    uint32_t display;
    uint32_t gt;
    uint32_t surfaceFormats;    // bit (1 << format) for each supported SurfaceFormat
    uint32_t surfaceAlignment;
    uint32_t maxSurfaceDimension;
    uint32_t maxMediaDimension;
};

enum BridgeState : uint32_t {
    StateUninitialized = 0,
    StateDisabled = 1,  // compiled in, not enabled by the qualification flag
    StateActive = 2,
    StateRecovering = 3,
    StateFailed = 4,
};

struct Negotiated {
    uint32_t abiMajor;
    uint32_t abiMinor;
    uint64_t features;
    uint32_t engines;
};

struct Stats {
    uint64_t clientsOpened;
    uint64_t resourcesCreated;
    uint64_t resourcesReleased;
    uint64_t jobsSubmitted;
    uint64_t jobsDispatched;
    uint64_t jobsCompleted;
    uint64_t jobsFailed;
    uint64_t jobsTimedOut;
    uint64_t jobsCancelled;
    uint64_t waitsRegistered;
    uint64_t waitsSatisfied;
    uint64_t waitsTimedOut;
    uint64_t waitsCancelled;
    uint64_t recoveries;
    uint64_t recoveryAborts;
};

// ---------------------------------------------------------------------------------------------
// Capability derivation from the physical identity supplied by the owner
// ---------------------------------------------------------------------------------------------

// Engine sets follow the Gen12/Xe-LP architecture profile. The Alder Lake-P / Raptor Lake-P
// and Tiger Lake GT2 profiles advertise the full six-engine set; smaller or less documented
// profiles advertise only the engines required for display/media compatibility work and leave
// VCS2/CCS to an explicit owner probe. VP8 is intentionally not advertised for any profile:
// XeGfx documents VP8 decode as unverified on Alder Lake-P.
inline bool deriveCapabilities(const DeviceInfo &dev, DeviceCapabilities &out) {
    DeviceCapabilities caps {};
    if (dev.vendorId != 0x8086u || dev.deviceId == 0u || dev.deviceId == 0xFFFFu || dev.revision > 255u)
        return false;
    bool admitted = false;
    switch (dev.family) {
        case FamilyTigerLake:
            admitted = dev.display == DisplayXeD &&
                       (dev.gt == GtTglGt2 || dev.gt == GtTglG4 || dev.gt == GtTglGt1);
            break;
        case FamilyAlderLakeN:
            admitted = dev.display == DisplayXeLPD && dev.gt == GtAdlnSmall;
            break;
        case FamilyAlderLakeS:
        case FamilyRaptorLakeS:
            admitted = dev.display == DisplayXeD && dev.gt == GtAdlsSmall;
            break;
        case FamilyAlderLakeP:
        case FamilyRaptorLakeP:
            admitted = dev.display == DisplayXeLPD && dev.gt == GtAdlpMobile;
            break;
        default:
            admitted = false; // Unknown and Rocket Lake have no implemented bridge backend.
            break;
    }
    if (!admitted) return false;

    const bool fullXeLP = dev.family == FamilyTigerLake || dev.family == FamilyAlderLakeP ||
                          dev.family == FamilyRaptorLakeP;
    caps.engines = fullXeLP ? (EngineRCS | EngineCCS | EngineVCS | EngineVCS2 | EngineBCS | EngineVECS)
                            : (EngineRCS | EngineVCS | EngineBCS | EngineVECS);
    caps.features = FeatureBase;
    caps.decodeCodecs = CodecH264 | CodecHEVC | CodecVP9 | CodecAV1;
    caps.encodeCodecs = CodecH264 | CodecHEVC;
    caps.family = dev.family;
    caps.display = dev.display;
    caps.gt = dev.gt;
    caps.surfaceFormats = (1u << static_cast<uint32_t>(SurfaceFormat::NV12)) |
                          (1u << static_cast<uint32_t>(SurfaceFormat::P010)) |
                          (1u << static_cast<uint32_t>(SurfaceFormat::BGRA8)) |
                          (1u << static_cast<uint32_t>(SurfaceFormat::RGB10A2));
    caps.surfaceAlignment = SurfaceAlignment;
    caps.maxSurfaceDimension = static_cast<uint32_t>(MaxSurfaceDimension);
    caps.maxMediaDimension = static_cast<uint32_t>(MaxMediaDimension);
    out = caps;
    return true;
}

// ---------------------------------------------------------------------------------------------
// Surface layout validation (pure, no pointer dereference)
// ---------------------------------------------------------------------------------------------

inline uint64_t alignUp64(uint64_t value, uint64_t alignment) {
    if (!alignment) return value;
    const uint64_t rem = value % alignment;
    return rem ? value + (alignment - rem) : value;
}

inline Status validateSurface(const SurfaceDesc &desc, uint64_t maxDimension, uint64_t maxBytes,
                              uint64_t *requiredBytes, uint32_t *planesOut) {
    const SurfaceFormat fmt = static_cast<SurfaceFormat>(desc.format);
    const uint32_t planes = surfacePlanes(fmt);
    if (!planes) return Status::UnsupportedFormat;
    if (desc.width == 0u || desc.height == 0u || desc.width > maxDimension || desc.height > maxDimension)
        return Status::OutOfBounds;
    if (desc.tiling > TilingTile4) return Status::InvalidArgument;
    if ((fmt == SurfaceFormat::NV12 || fmt == SurfaceFormat::P010) && ((desc.width & 1u) || (desc.height & 1u)))
        return Status::InvalidArgument;
    // Non-linear layouts can only be trusted when the storage comes from IOSurface, whose
    // producer owns the tiling metadata. Raw tiled memory is rejected.
    if (desc.tiling != TilingLinear && !(desc.flags & SurfaceFlagIOSurfaceBacked))
        return Status::InvalidArgument;

    const uint64_t bpp0 = (fmt == SurfaceFormat::NV12) ? 1u : (fmt == SurfaceFormat::P010) ? 2u : 4u;
    const uint64_t bpp1 = (fmt == SurfaceFormat::NV12) ? 1u : 2u;
    const uint64_t heights[2] = { desc.height, (desc.height + 1u) / 2u };
    uint64_t end = 0;
    for (uint32_t p = 0; p < planes; ++p) {
        const uint64_t minStride = alignUp64(uint64_t(desc.width) * (p == 0 ? bpp0 : bpp1), SurfaceAlignment);
        const uint64_t stride = (p == 0) ? uint64_t(desc.strideBytes) : uint64_t(desc.planeStride[p]);
        if (p == 0 && desc.planeStride[0] != 0u && desc.planeStride[0] != desc.strideBytes) return Status::InvalidArgument;
        if (stride < minStride || (stride % SurfaceAlignment) != 0u) return Status::InvalidArgument;
        if ((desc.planeOffset[p] % SurfaceAlignment) != 0u) return Status::InvalidArgument;
        if (p > 0 && desc.planeOffset[p] < end) return Status::InvalidArgument; // ordered, non-overlapping planes
        const uint64_t offset = desc.planeOffset[p];
        if (offset > maxBytes || stride > maxBytes) return Status::Overflow;
        const uint64_t planeBytes = stride * heights[p];
        if (planeBytes > maxBytes || offset > maxBytes - planeBytes) return Status::Overflow;
        end = offset + planeBytes;
    }
    for (uint32_t p = planes; p < 3u; ++p) {
        if (desc.planeOffset[p] != 0u) return Status::InvalidArgument;
        if (p > 0u && desc.planeStride[p] != 0u) return Status::InvalidArgument;
    }
    if (requiredBytes) *requiredBytes = end;
    if (planesOut) *planesOut = planes;
    if (desc.sizeBytes < end) return Status::OutOfBounds;
    return Status::Ok;
}

// ---------------------------------------------------------------------------------------------
// Bridge state machine
// ---------------------------------------------------------------------------------------------

struct ClientSlot {
    uint32_t generation;
    bool live;
    uint32_t featuresLo;   // bits 0..31 of negotiated features
    uint32_t featuresHi;   // bits 32..63 of negotiated features
    uint32_t engines;
    uint32_t resourceCount;
    uint64_t quotaBytes;
    uint64_t usedBytes;
    uint64_t openedAtNs;
};

struct ResourceSlot {
    uint32_t generation;
    bool live;
    uint32_t kind;          // ResourceKind
    uint32_t ownerClient;   // index + 1
    uint32_t format;
    uint32_t engines;
    uint32_t surfacePlanes;
    bool mapped;
    uint64_t sizeBytes;
    uint64_t gpuAddress;
    uint64_t fenceValue;
    uint64_t fenceSubmittedValue;
    bool fenceError;
};

struct JobSlot {
    uint32_t generation;
    bool live;
    uint32_t state;         // 0 queued, 1 running
    uint32_t client;        // index + 1
    uint32_t context;       // resource index + 1
    uint32_t engine;        // EngineBit
    uint32_t engineIdx;
    uint32_t srcRes;        // resource index + 1
    uint32_t dstRes;        // resource index + 1, or 0
    uint32_t fenceRes;      // resource index + 1, or 0
    uint32_t srcBytes;
    uint32_t dstBytes;
    uint32_t timeoutMs;
    uint64_t srcOffset;
    uint64_t dstOffset;
    uint64_t fenceValue;
    uint64_t sequence;
    uint64_t queuedAtNs;
    uint64_t startedAtNs;
    uint64_t deadlineNs;
};

struct WaiterSlot {
    bool live;
    uint32_t ownerClient;   // index + 1
    uint32_t fenceRes;      // resource index + 1
    uint64_t value;
    uint64_t deadlineNs;
    uint64_t sequence;
};

struct Bridge {
    uint32_t state;
    DeviceInfo device;
    DeviceCapabilities caps;
    Limits limits;
    ClientSlot clients[MaxClients];
    ResourceSlot resources[MaxResources];
    JobSlot jobs[MaxJobs];
    WaiterSlot waiters[MaxWaiters];
    uint32_t runningJob[EngineCount];   // job index + 1, or 0
    uint32_t engineCursor[EngineCount]; // next client slot for round robin
    uint32_t activeClients;
    uint32_t nextJobSequence;
    uint32_t nextWaiterSequence;
    uint32_t consecutiveTimeouts;
    uint32_t recoveryEpoch;
    uint64_t reserved0[4];
    Stats stats;
};

inline void zeroBridge(Bridge &b) {
    uint8_t *p = reinterpret_cast<uint8_t *>(&b);
    for (size_t i = 0; i < sizeof(Bridge); ++i) p[i] = 0;
}

inline uint32_t nextGeneration(uint32_t generation) {
    generation = (generation + 1u) & HandleGenMask;
    return generation ? generation : 1u;
}

inline uint64_t saturatingAdd(uint64_t a, uint64_t b) {
    return (a > UINT64_MAX - b) ? UINT64_MAX : a + b;
}

inline const char *bridgeStateName(uint32_t state) {
    switch (state) {
        case StateUninitialized: return "uninitialized";
        case StateDisabled: return "disabled";
        case StateActive: return "active";
        case StateRecovering: return "recovering";
        case StateFailed: return "failed";
    }
    return "unknown";
}

inline Status requireActive(const Bridge &b) {
    if (b.state == StateActive) return Status::Ok;
    if (b.state == StateRecovering) return Status::RecoveryRequired;
    if (b.state == StateFailed) return Status::DeviceLost;
    return Status::Inactive;
}

inline Status initBridge(Bridge &b, const DeviceInfo &info, bool enabled, uint64_t nowNs = 0) {
    (void)nowNs;
    zeroBridge(b);
    b.device = info;
    b.limits = defaultLimits();
    if (!enabled) {
        b.state = StateDisabled;
        return Status::Inactive;
    }
    if (!deriveCapabilities(info, b.caps)) {
        b.state = StateDisabled;
        return Status::NotSupported;
    }
    b.state = StateActive;
    return Status::Ok;
}

inline Status validateAbiHeader(const AbiHeader &h) {
    if (h.magic != AbiMagic) return Status::AbiMismatch;
    if (h.major != AbiMajor || h.minor > AbiMinor) return Status::AbiMismatch;
    if (h.headerBytes != AbiHeaderBytes || h.structBytes != sizeof(AbiHeader) ||
        h.reserved != AbiReserved || h.flags != 0u)
        return Status::AbiMismatch;
    return Status::Ok;
}

inline AbiHeader makeAbiHeader(uint32_t major = AbiMajor, uint32_t minor = AbiMinor) {
    AbiHeader h {};
    h.magic = AbiMagic;
    h.major = static_cast<uint16_t>(major);
    h.minor = static_cast<uint16_t>(minor);
    h.headerBytes = AbiHeaderBytes;
    h.reserved = AbiReserved;
    h.structBytes = sizeof(AbiHeader);
    h.flags = 0u;
    return h;
}

inline Status negotiateAbi(const Bridge &b, const AbiHeader &h, uint64_t requestedFeatures,
                           uint32_t requestedEngines, Negotiated *out) {
    if (!out) return Status::InvalidArgument;
    Status st = validateAbiHeader(h);
    if (st != Status::Ok) return st;
    st = requireActive(b);
    if (st != Status::Ok) return st;
    out->abiMajor = AbiMajor;
    out->abiMinor = AbiMinor;
    out->features = requestedFeatures & b.caps.features;
    out->engines = requestedEngines & b.caps.engines;
    return Status::Ok;
}

// ---- internal lookups -----------------------------------------------------------------------

inline ClientSlot *clientAt(Bridge &b, uint32_t handle, uint32_t *indexOut, Status &st) {
    uint32_t idx = 0, gen = 0;
    if (!decodeHandle(handle, MaxClients, &idx, &gen)) { st = Status::InvalidArgument; return nullptr; }
    ClientSlot &slot = b.clients[idx];
    if (!slot.live || slot.generation != gen) { st = Status::StaleHandle; return nullptr; }
    if (indexOut) *indexOut = idx;
    st = Status::Ok;
    return &slot;
}

inline ResourceSlot *resourceAt(Bridge &b, uint32_t handle, uint32_t *indexOut, Status &st) {
    uint32_t idx = 0, gen = 0;
    if (!decodeHandle(handle, MaxResources, &idx, &gen)) { st = Status::InvalidArgument; return nullptr; }
    ResourceSlot &slot = b.resources[idx];
    if (!slot.live || slot.generation != gen) { st = Status::StaleHandle; return nullptr; }
    if (indexOut) *indexOut = idx;
    st = Status::Ok;
    return &slot;
}

inline bool inWindow(const Bridge &b, uint64_t addr, uint64_t size) {
    if (!addr || !size) return false;
    const uint64_t base = b.limits.addressWindowBase;
    const uint64_t end = base + b.limits.addressWindowSize;
    if (addr < base || addr >= end) return false;
    return size <= end - addr;
}

inline bool overlaps(uint64_t aStart, uint64_t aSize, uint64_t bStart, uint64_t bSize) {
    return aStart < bStart + bSize && bStart < aStart + aSize;
}

inline bool rangeFits(uint64_t offset, uint64_t length, uint64_t size) {
    return length > 0u && offset <= size && length <= size - offset;
}

inline void satisfyWaiters(Bridge &b, uint32_t fenceRes, uint64_t value) {
    for (uint32_t i = 0; i < MaxWaiters; ++i) {
        WaiterSlot &w = b.waiters[i];
        if (w.live && w.fenceRes == fenceRes && value >= w.value) {
            w.live = false;
            b.stats.waitsSatisfied++;
        }
    }
}

inline void failWaitersForFence(Bridge &b, uint32_t fenceRes) {
    for (uint32_t i = 0; i < MaxWaiters; ++i) {
        WaiterSlot &w = b.waiters[i];
        if (w.live && w.fenceRes == fenceRes) {
            w.live = false;
            b.stats.waitsCancelled++;
        }
    }
}

// ---- clients --------------------------------------------------------------------------------

inline Status openClient(Bridge &b, const AbiHeader &h, uint64_t requestedFeatures,
                         uint32_t requestedEngines, uint64_t quotaBytes, uint64_t nowNs,
                         uint32_t *outClient) {
    if (!outClient) return Status::InvalidArgument;
    Status st = validateAbiHeader(h);
    if (st != Status::Ok) return st;
    st = requireActive(b);
    if (st != Status::Ok) return st;
    if (requestedEngines == 0u) return Status::InvalidArgument;
    const uint32_t engines = requestedEngines & b.caps.engines;
    if (!engines) return Status::UnsupportedEngine;
    const uint64_t features = requestedFeatures & b.caps.features;
    if (!quotaBytes) quotaBytes = b.limits.defaultClientQuota;
    if (quotaBytes > b.limits.maxClientQuota) return Status::QuotaExceeded;

    uint32_t slotIndex = MaxClients;
    for (uint32_t i = 0; i < MaxClients; ++i) {
        if (!b.clients[i].live) { slotIndex = i; break; }
    }
    if (slotIndex == MaxClients) return Status::QuotaExceeded;

    ClientSlot &slot = b.clients[slotIndex];
    const uint32_t gen = nextGeneration(slot.generation);
    slot = ClientSlot {};
    slot.generation = gen;
    slot.live = true;
    slot.featuresLo = static_cast<uint32_t>(features & 0xFFFFFFFFull);
    slot.featuresHi = static_cast<uint32_t>(features >> 32);
    slot.engines = engines;
    slot.resourceCount = 0;
    slot.quotaBytes = quotaBytes;
    slot.usedBytes = 0;
    slot.openedAtNs = nowNs;
    b.activeClients++;
    b.stats.clientsOpened++;
    *outClient = encodeHandle(slotIndex, gen);
    return Status::Ok;
}

inline Status closeClient(Bridge &b, uint32_t clientHandle) {
    Status st = Status::Ok;
    uint32_t ci = 0;
    ClientSlot *client = clientAt(b, clientHandle, &ci, st);
    if (!client) return st;
    const uint32_t owner = ci + 1;

    for (uint32_t ei = 0; ei < EngineCount; ++ei) {
        if (b.runningJob[ei] && b.jobs[b.runningJob[ei] - 1].client == owner) b.runningJob[ei] = 0;
    }
    for (uint32_t ji = 0; ji < MaxJobs; ++ji) {
        JobSlot &job = b.jobs[ji];
        if (!job.live || job.client != owner) continue;
        if (job.fenceRes && b.resources[job.fenceRes - 1].live) {
            ResourceSlot &f = b.resources[job.fenceRes - 1];
            if (f.kind == static_cast<uint32_t>(ResourceKind::Fence)) {
                f.fenceError = true;
                failWaitersForFence(b, job.fenceRes);
            }
        }
        job.live = false;
        b.stats.jobsCancelled++;
    }
    for (uint32_t wi = 0; wi < MaxWaiters; ++wi) {
        if (b.waiters[wi].live && b.waiters[wi].ownerClient == owner) {
            b.waiters[wi].live = false;
            b.stats.waitsCancelled++;
        }
    }
    for (uint32_t ri = 0; ri < MaxResources; ++ri) {
        if (b.resources[ri].live && b.resources[ri].ownerClient == owner) {
            b.resources[ri].live = false;
            b.stats.resourcesReleased++;
        }
    }
    client->live = false;
    if (b.activeClients) b.activeClients--;
    return Status::Ok;
}

// ---- resources ------------------------------------------------------------------------------

inline Status createResource(Bridge &b, uint32_t clientHandle, const ResourceRequest &req, uint32_t *outResource) {
    if (!outResource) return Status::InvalidArgument;
    Status st = requireActive(b);
    if (st != Status::Ok) return st;
    uint32_t ci = 0;
    ClientSlot *client = clientAt(b, clientHandle, &ci, st);
    if (!client) return st;
    if (req.structBytes != sizeof(ResourceRequest)) return Status::AbiMismatch;
    if (req.reserved != 0u || (req.flags & ~static_cast<uint32_t>(ResourceFlagIOSurfaceImport)) != 0u)
        return Status::InvalidArgument;
    if ((req.flags & ResourceFlagIOSurfaceImport) && req.surfaceID == 0u)
        return Status::InvalidArgument;

    const uint32_t kind = req.kind;
    uint32_t planes = 0;
    switch (kind) {
        case static_cast<uint32_t>(ResourceKind::Buffer):
            if (req.sizeBytes == 0u || req.sizeBytes > b.limits.maxClientQuota || req.format != 0u || req.engines != 0u)
                return Status::InvalidArgument;
            if (req.flags & ResourceFlagIOSurfaceImport) return Status::InvalidArgument;
            break;
        case static_cast<uint32_t>(ResourceKind::Surface): {
            const uint32_t fmt = req.format;
            if (fmt < 1u || fmt > 4u) return Status::UnsupportedFormat;
            if (!(b.caps.surfaceFormats & (1u << fmt))) return Status::UnsupportedFormat;
            if (req.sizeBytes == 0u || req.sizeBytes > b.limits.maxSurfaceBytes || req.engines != 0u)
                return Status::InvalidArgument;
            // An imported surface still has to fit the same window and quota; only its
            // storage origin differs, and that is the backend's business, not the core's.
            planes = surfacePlanes(static_cast<SurfaceFormat>(fmt));
            break;
        }
        case static_cast<uint32_t>(ResourceKind::Context):
            if (req.engines == 0u || req.sizeBytes != 0u || req.gpuAddress != 0u || req.format != 0u)
                return Status::InvalidArgument;
            if (req.flags & ResourceFlagIOSurfaceImport) return Status::InvalidArgument;
            if (req.engines & ~client->engines) return Status::UnsupportedEngine;
            if (req.engines & ~b.caps.engines) return Status::UnsupportedEngine;
            break;
        case static_cast<uint32_t>(ResourceKind::Fence):
            if (req.sizeBytes != 0u || req.gpuAddress != 0u || req.engines != 0u || req.format != 0u)
                return Status::InvalidArgument;
            break;
        case static_cast<uint32_t>(ResourceKind::MediaSession):
            if (req.sizeBytes != 0u || req.gpuAddress != 0u || req.engines != 0u || req.format != 0u)
                return Status::InvalidArgument;
            break;
        default:
            return Status::InvalidArgument;
    }

    const bool mapped = req.gpuAddress != 0u;
    if (mapped) {
        if (kind != static_cast<uint32_t>(ResourceKind::Buffer) && kind != static_cast<uint32_t>(ResourceKind::Surface))
            return Status::InvalidArgument;
        if (!inWindow(b, req.gpuAddress, req.sizeBytes)) return Status::OutOfBounds;
        for (uint32_t i = 0; i < MaxResources; ++i) {
            const ResourceSlot &other = b.resources[i];
            if (!other.live || !other.mapped) continue;
            if (overlaps(req.gpuAddress, req.sizeBytes, other.gpuAddress, other.sizeBytes)) return Status::Overlap;
        }
    }

    if (client->resourceCount >= b.limits.maxResourcesPerClient) return Status::QuotaExceeded;
    if (req.sizeBytes > client->quotaBytes - client->usedBytes) return Status::QuotaExceeded;

    uint32_t slotIndex = MaxResources;
    for (uint32_t i = 0; i < MaxResources; ++i) {
        if (!b.resources[i].live) { slotIndex = i; break; }
    }
    if (slotIndex == MaxResources) return Status::QuotaExceeded;

    ResourceSlot &slot = b.resources[slotIndex];
    const uint32_t gen = nextGeneration(slot.generation);
    ResourceSlot fresh {};
    fresh.live = true;
    fresh.generation = gen;
    fresh.kind = kind;
    fresh.ownerClient = ci + 1;
    fresh.format = req.format;
    fresh.engines = req.engines;
    fresh.surfacePlanes = planes;
    fresh.mapped = mapped;
    fresh.sizeBytes = req.sizeBytes;
    fresh.gpuAddress = req.gpuAddress;
    slot = fresh;
    client->resourceCount++;
    client->usedBytes += req.sizeBytes;
    b.stats.resourcesCreated++;
    *outResource = encodeHandle(slotIndex, gen);
    return Status::Ok;
}

inline Status createBuffer(Bridge &b, uint32_t client, uint64_t size, uint64_t gpuAddress, uint32_t *out) {
    ResourceRequest r {};
    r.structBytes = sizeof(ResourceRequest);
    r.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    r.sizeBytes = size;
    r.gpuAddress = gpuAddress;
    return createResource(b, client, r, out);
}

inline Status createSurface(Bridge &b, uint32_t client, SurfaceFormat format, uint64_t size, uint64_t gpuAddress, uint32_t *out) {
    ResourceRequest r {};
    r.structBytes = sizeof(ResourceRequest);
    r.kind = static_cast<uint32_t>(ResourceKind::Surface);
    r.format = static_cast<uint32_t>(format);
    r.sizeBytes = size;
    r.gpuAddress = gpuAddress;
    return createResource(b, client, r, out);
}

inline Status createContext(Bridge &b, uint32_t client, uint32_t engines, uint32_t *out) {
    ResourceRequest r {};
    r.structBytes = sizeof(ResourceRequest);
    r.kind = static_cast<uint32_t>(ResourceKind::Context);
    r.engines = engines;
    return createResource(b, client, r, out);
}

inline Status createFence(Bridge &b, uint32_t client, uint32_t *out) {
    ResourceRequest r {};
    r.structBytes = sizeof(ResourceRequest);
    r.kind = static_cast<uint32_t>(ResourceKind::Fence);
    return createResource(b, client, r, out);
}

inline Status releaseResource(Bridge &b, uint32_t clientHandle, uint32_t resourceHandle) {
    Status st = Status::Ok;
    uint32_t ci = 0, ri = 0;
    ClientSlot *client = clientAt(b, clientHandle, &ci, st);
    if (!client) return st;
    ResourceSlot *res = resourceAt(b, resourceHandle, &ri, st);
    if (!res) return st;
    if (res->ownerClient != ci + 1) return Status::OwnershipViolation;
    for (uint32_t i = 0; i < MaxJobs; ++i) {
        const JobSlot &job = b.jobs[i];
        if (!job.live) continue;
        if (job.srcRes == ri + 1 || job.dstRes == ri + 1 || job.context == ri + 1 || job.fenceRes == ri + 1)
            return Status::Busy;
    }
    for (uint32_t i = 0; i < MaxWaiters; ++i) {
        if (b.waiters[i].live && b.waiters[i].fenceRes == ri + 1) return Status::Busy;
    }
    const uint64_t size = res->sizeBytes;
    res->live = false;
    if (client->resourceCount) client->resourceCount--;
    if (client->usedBytes >= size) client->usedBytes -= size; else client->usedBytes = 0;
    b.stats.resourcesReleased++;
    return Status::Ok;
}

// ---- fences ---------------------------------------------------------------------------------

inline Status fenceSignal(Bridge &b, uint32_t clientHandle, uint32_t fenceHandle, uint64_t value) {
    Status st = Status::Ok;
    uint32_t ci = 0, ri = 0;
    ClientSlot *client = clientAt(b, clientHandle, &ci, st);
    if (!client) return st;
    ResourceSlot *fence = resourceAt(b, fenceHandle, &ri, st);
    if (!fence) return st;
    if (fence->ownerClient != ci + 1) return Status::OwnershipViolation;
    if (fence->kind != static_cast<uint32_t>(ResourceKind::Fence)) return Status::InvalidArgument;
    if (fence->fenceError) return Status::RecoveryRequired;
    if (value <= fence->fenceValue) return Status::InvalidArgument;
    fence->fenceValue = value;
    satisfyWaiters(b, ri + 1, value);
    return Status::Ok;
}

inline Status fenceWait(Bridge &b, uint32_t clientHandle, uint32_t fenceHandle, uint64_t value,
                        uint64_t timeoutNs, uint64_t nowNs) {
    Status st = Status::Ok;
    uint32_t ci = 0, ri = 0;
    ClientSlot *client = clientAt(b, clientHandle, &ci, st);
    if (!client) return st;
    ResourceSlot *fence = resourceAt(b, fenceHandle, &ri, st);
    if (!fence) return st;
    if (fence->ownerClient != ci + 1) return Status::OwnershipViolation;
    if (fence->kind != static_cast<uint32_t>(ResourceKind::Fence)) return Status::InvalidArgument;
    if (value == 0u) return Status::InvalidArgument;
    if (fence->fenceError) return Status::RecoveryRequired;
    if (fence->fenceValue >= value) return Status::Ok;
    if (timeoutNs == 0u) return Status::Timeout;
    uint32_t slot = MaxWaiters;
    for (uint32_t i = 0; i < MaxWaiters; ++i) {
        if (!b.waiters[i].live) { slot = i; break; }
    }
    if (slot == MaxWaiters) return Status::QuotaExceeded;
    WaiterSlot &w = b.waiters[slot];
    w.live = true;
    w.ownerClient = ci + 1;
    w.fenceRes = ri + 1;
    w.value = value;
    w.deadlineNs = saturatingAdd(nowNs, timeoutNs);
    w.sequence = ++b.nextWaiterSequence;
    b.stats.waitsRegistered++;
    return Status::Pending;
}

inline Status fenceQuery(Bridge &b, uint32_t clientHandle, uint32_t fenceHandle, uint64_t *value, bool *error) {
    Status st = Status::Ok;
    uint32_t ci = 0, ri = 0;
    ClientSlot *client = clientAt(b, clientHandle, &ci, st);
    if (!client) return st;
    ResourceSlot *fence = resourceAt(b, fenceHandle, &ri, st);
    if (!fence) return st;
    if (fence->ownerClient != ci + 1) return Status::OwnershipViolation;
    if (fence->kind != static_cast<uint32_t>(ResourceKind::Fence)) return Status::InvalidArgument;
    if (value) *value = fence->fenceValue;
    if (error) *error = fence->fenceError;
    return Status::Ok;
}

// ---- bounded submission validation ----------------------------------------------------------

inline Status submitJob(Bridge &b, uint32_t clientHandle, const SubmitRequest &req, uint64_t nowNs, uint32_t *outJob) {
    if (!outJob) return Status::InvalidArgument;
    Status st = requireActive(b);
    if (st != Status::Ok) return st;
    uint32_t ci = 0;
    ClientSlot *client = clientAt(b, clientHandle, &ci, st);
    if (!client) return st;
    if (req.structBytes != sizeof(SubmitRequest)) return Status::AbiMismatch;
    if (req.flags != 0u) return Status::InvalidArgument;

    const uint32_t engine = req.engine;
    if (!engine || (engine & (engine - 1u)) != 0u) return Status::InvalidArgument;
    if (!(engine & b.caps.engines) || !(engine & client->engines)) return Status::UnsupportedEngine;
    const uint32_t ei = engineIndex(engine);
    if (ei >= EngineCount) return Status::UnsupportedEngine;

    uint32_t ctxIdx = 0, srcIdx = 0;
    ResourceSlot *ctx = resourceAt(b, req.context, &ctxIdx, st);
    if (!ctx) return st;
    if (ctx->ownerClient != ci + 1) return Status::OwnershipViolation;
    if (ctx->kind != static_cast<uint32_t>(ResourceKind::Context)) return Status::InvalidArgument;
    if (!(ctx->engines & engine)) return Status::UnsupportedEngine;

    ResourceSlot *src = resourceAt(b, req.srcResource, &srcIdx, st);
    if (!src) return st;
    if (src->ownerClient != ci + 1) return Status::OwnershipViolation;
    if (src->kind != static_cast<uint32_t>(ResourceKind::Buffer) && src->kind != static_cast<uint32_t>(ResourceKind::Surface))
        return Status::InvalidArgument;
    if (!src->mapped) return Status::NotMapped;
    if (req.srcBytes == 0u || req.srcBytes > b.limits.maxJobBytes) return Status::OutOfBounds;
    if (!rangeFits(req.srcOffset, req.srcBytes, src->sizeBytes)) return Status::OutOfBounds;

    uint32_t dstIdx = 0xFFFFFFFFu, dstResField = 0;
    if (req.dstResource == 0u) {
        if (req.dstOffset != 0u || req.dstBytes != 0u) return Status::InvalidArgument;
    } else {
        ResourceSlot *dst = resourceAt(b, req.dstResource, &dstIdx, st);
        if (!dst) return st;
        if (dst->ownerClient != ci + 1) return Status::OwnershipViolation;
        if (dst->kind != static_cast<uint32_t>(ResourceKind::Buffer) && dst->kind != static_cast<uint32_t>(ResourceKind::Surface))
            return Status::InvalidArgument;
        if (!dst->mapped) return Status::NotMapped;
        if (req.dstBytes == 0u || req.dstBytes > b.limits.maxJobBytes) return Status::OutOfBounds;
        if (!rangeFits(req.dstOffset, req.dstBytes, dst->sizeBytes)) return Status::OutOfBounds;
        if (dstIdx == srcIdx && overlaps(req.srcOffset, req.srcBytes, req.dstOffset, req.dstBytes)) return Status::Overlap;
        dstResField = dstIdx + 1;
    }

    uint32_t fenceIdx = 0xFFFFFFFFu, fenceResField = 0;
    if (req.fence == 0u) {
        if (req.fenceValue != 0u) return Status::InvalidArgument;
    } else {
        ResourceSlot *fence = resourceAt(b, req.fence, &fenceIdx, st);
        if (!fence) return st;
        if (fence->ownerClient != ci + 1) return Status::OwnershipViolation;
        if (fence->kind != static_cast<uint32_t>(ResourceKind::Fence)) return Status::InvalidArgument;
        if (fence->fenceError) return Status::RecoveryRequired;
        if (req.fenceValue == 0u || req.fenceValue <= fence->fenceValue ||
            req.fenceValue <= fence->fenceSubmittedValue)
            return Status::InvalidArgument;
        fenceResField = fenceIdx + 1;
    }

    uint32_t queuedOnEngine = 0;
    for (uint32_t i = 0; i < MaxJobs; ++i) {
        if (b.jobs[i].live && b.jobs[i].state == 0u && b.jobs[i].engineIdx == ei) queuedOnEngine++;
    }
    if (queuedOnEngine >= b.limits.maxQueuePerEngine) return Status::Busy;

    uint32_t slotIndex = MaxJobs;
    for (uint32_t i = 0; i < MaxJobs; ++i) {
        if (!b.jobs[i].live) { slotIndex = i; break; }
    }
    if (slotIndex == MaxJobs) return Status::QuotaExceeded;

    JobSlot &job = b.jobs[slotIndex];
    const uint32_t gen = nextGeneration(job.generation);
    JobSlot fresh {};
    fresh.live = true;
    fresh.generation = gen;
    fresh.state = 0;
    fresh.client = ci + 1;
    fresh.context = ctxIdx + 1;
    fresh.engine = engine;
    fresh.engineIdx = ei;
    fresh.srcRes = srcIdx + 1;
    fresh.dstRes = dstResField;
    fresh.fenceRes = fenceResField;
    fresh.srcBytes = req.srcBytes;
    fresh.dstBytes = req.dstBytes;
    fresh.timeoutMs = req.timeoutMs ? req.timeoutMs : b.limits.defaultTimeoutMs;
    if (fresh.timeoutMs > b.limits.maxTimeoutMs) return Status::InvalidArgument;
    fresh.srcOffset = req.srcOffset;
    fresh.dstOffset = req.dstOffset;
    fresh.fenceValue = req.fenceValue;
    fresh.sequence = ++b.nextJobSequence;
    fresh.queuedAtNs = nowNs;
    job = fresh;
    if (fenceResField) b.resources[fenceIdx].fenceSubmittedValue = req.fenceValue;
    b.stats.jobsSubmitted++;
    *outJob = encodeHandle(slotIndex, gen);
    return Status::Ok;
}

inline Status cancelJob(Bridge &b, uint32_t clientHandle, uint32_t jobHandle) {
    Status st = Status::Ok;
    uint32_t ci = 0;
    ClientSlot *client = clientAt(b, clientHandle, &ci, st);
    if (!client) return st;
    uint32_t ji = 0, gen = 0;
    if (!decodeHandle(jobHandle, MaxJobs, &ji, &gen)) return Status::InvalidArgument;
    JobSlot &job = b.jobs[ji];
    if (!job.live || job.generation != gen) return Status::StaleHandle;
    if (job.client != ci + 1) return Status::OwnershipViolation;
    if (job.state != 0u) return Status::Busy; // non-preemptive engine: running work cannot be cancelled here
    if (job.fenceRes && b.resources[job.fenceRes - 1].live) {
        ResourceSlot &f = b.resources[job.fenceRes - 1];
        f.fenceError = true;
        failWaitersForFence(b, job.fenceRes);
    }
    job.live = false;
    b.stats.jobsCancelled++;
    return Status::Ok;
}

// ---- engine arbitration and completion ------------------------------------------------------

inline Status dispatchOne(Bridge &b, uint32_t engine, uint64_t nowNs, JobDispatch *out) {
    if (!out) return Status::InvalidArgument;
    Status st = requireActive(b);
    if (st != Status::Ok) return st;
    if (!engine || (engine & (engine - 1u)) != 0u) return Status::InvalidArgument;
    if (!(engine & b.caps.engines)) return Status::UnsupportedEngine;
    const uint32_t ei = engineIndex(engine);
    if (ei >= EngineCount) return Status::UnsupportedEngine;
    if (b.runningJob[ei] != 0u) return Status::Busy;

    uint32_t chosenJob = 0xFFFFFFFFu, chosenClient = 0xFFFFFFFFu;
    for (uint32_t off = 0; off < MaxClients; ++off) {
        const uint32_t ci = (b.engineCursor[ei] + off) % MaxClients;
        const ClientSlot &client = b.clients[ci];
        if (!client.live || !(client.engines & engine)) continue;
        uint32_t best = 0xFFFFFFFFu;
        uint64_t bestSeq = UINT64_MAX;
        for (uint32_t ji = 0; ji < MaxJobs; ++ji) {
            const JobSlot &job = b.jobs[ji];
            if (!job.live || job.state != 0u) continue;
            if (job.client != ci + 1 || job.engineIdx != ei) continue;
            if (job.sequence < bestSeq) { bestSeq = job.sequence; best = ji; }
        }
        if (best != 0xFFFFFFFFu) {
            chosenJob = best;
            chosenClient = ci;
            b.engineCursor[ei] = (ci + 1u) % MaxClients;
            break;
        }
    }
    if (chosenJob == 0xFFFFFFFFu) return Status::NotFound;

    JobSlot &job = b.jobs[chosenJob];
    ClientSlot &client = b.clients[chosenClient];
    job.state = 1;
    job.startedAtNs = nowNs;
    job.deadlineNs = saturatingAdd(nowNs, uint64_t(job.timeoutMs) * 1000000ull);
    b.runningJob[ei] = chosenJob + 1;
    b.stats.jobsDispatched++;

    const ResourceSlot &src = b.resources[job.srcRes - 1];
    out->job = encodeHandle(chosenJob, job.generation);
    out->client = encodeHandle(chosenClient, client.generation);
    out->engine = job.engine;
    out->srcResource = encodeHandle(job.srcRes - 1, src.generation);
    out->dstResource = 0;
    if (job.dstRes) {
        const ResourceSlot &dst = b.resources[job.dstRes - 1];
        out->dstResource = encodeHandle(job.dstRes - 1, dst.generation);
        out->dstGpuAddress = dst.gpuAddress + job.dstOffset;
    } else {
        out->dstGpuAddress = 0;
    }
    out->srcBytes = job.srcBytes;
    out->dstBytes = job.dstBytes;
    out->srcGpuAddress = src.gpuAddress + job.srcOffset;
    out->fenceValue = job.fenceValue;
    out->sequence = job.sequence;
    out->deadlineNs = job.deadlineNs;
    return Status::Ok;
}

inline void beginRecovery(Bridge &b) {
    if (b.state != StateActive) return;
    b.state = StateRecovering;
    for (uint32_t ei = 0; ei < EngineCount; ++ei) {
        if (!b.runningJob[ei]) continue;
        const uint32_t ji = b.runningJob[ei] - 1;
        JobSlot &job = b.jobs[ji];
        if (job.live) {
            if (job.fenceRes && b.resources[job.fenceRes - 1].live) {
                b.resources[job.fenceRes - 1].fenceError = true;
                failWaitersForFence(b, job.fenceRes);
            }
            job.live = false;
            b.stats.jobsCancelled++;
        }
        b.runningJob[ei] = 0;
    }
    for (uint32_t ji = 0; ji < MaxJobs; ++ji) {
        JobSlot &job = b.jobs[ji];
        if (!job.live) continue;
        if (job.fenceRes && b.resources[job.fenceRes - 1].live) {
            b.resources[job.fenceRes - 1].fenceError = true;
            failWaitersForFence(b, job.fenceRes);
        }
        job.live = false;
        b.stats.jobsCancelled++;
    }
    b.consecutiveTimeouts = 0;
}

inline Status finishRecovery(Bridge &b, bool success) {
    if (b.state != StateRecovering) return Status::InvalidArgument;
    if (!success) {
        b.state = StateFailed;
        b.stats.recoveryAborts++;
        return Status::Ok;
    }
    b.state = StateActive;
    b.consecutiveTimeouts = 0;
    b.recoveryEpoch++;
    b.stats.recoveries++;
    return Status::Ok;
}

inline Status completeJob(Bridge &b, uint32_t jobHandle, Status result) {
    uint32_t ji = 0, gen = 0;
    if (!decodeHandle(jobHandle, MaxJobs, &ji, &gen)) return Status::InvalidArgument;
    JobSlot &job = b.jobs[ji];
    if (!job.live || job.generation != gen) return Status::StaleHandle;
    if (job.state != 1u) return Status::InvalidArgument;
    if (job.engineIdx < EngineCount && b.runningJob[job.engineIdx] == ji + 1) b.runningJob[job.engineIdx] = 0;
    const uint32_t fenceRes = job.fenceRes;
    const uint64_t fenceValue = job.fenceValue;
    job.live = false;

    if (result == Status::Ok) {
        b.stats.jobsCompleted++;
        b.consecutiveTimeouts = 0;
        if (fenceRes && b.resources[fenceRes - 1].live) {
            ResourceSlot &fence = b.resources[fenceRes - 1];
            if (fence.kind == static_cast<uint32_t>(ResourceKind::Fence) && !fence.fenceError && fenceValue > fence.fenceValue) {
                fence.fenceValue = fenceValue;
                satisfyWaiters(b, fenceRes, fenceValue);
            }
        }
    } else {
        b.stats.jobsFailed++;
        if (fenceRes && b.resources[fenceRes - 1].live) {
            ResourceSlot &fence = b.resources[fenceRes - 1];
            if (fence.kind == static_cast<uint32_t>(ResourceKind::Fence)) {
                fence.fenceError = true;
                failWaitersForFence(b, fenceRes);
            }
        }
        if (result == Status::DeviceLost) beginRecovery(b);
    }
    return Status::Ok;
}

inline Status tick(Bridge &b, uint64_t nowNs) {
    for (uint32_t wi = 0; wi < MaxWaiters; ++wi) {
        WaiterSlot &w = b.waiters[wi];
        if (w.live && w.deadlineNs <= nowNs) {
            w.live = false;
            b.stats.waitsTimedOut++;
        }
    }
    if (b.state != StateActive) return Status::Ok;
    bool timedOut = false;
    for (uint32_t ei = 0; ei < EngineCount; ++ei) {
        if (!b.runningJob[ei]) continue;
        const uint32_t ji = b.runningJob[ei] - 1;
        JobSlot &job = b.jobs[ji];
        if (!job.live || job.deadlineNs > nowNs) continue;
        if (job.fenceRes && b.resources[job.fenceRes - 1].live) {
            ResourceSlot &fence = b.resources[job.fenceRes - 1];
            fence.fenceError = true;
            failWaitersForFence(b, job.fenceRes);
        }
        job.live = false;
        b.runningJob[ei] = 0;
        b.stats.jobsTimedOut++;
        b.consecutiveTimeouts++;
        timedOut = true;
    }
    if (timedOut && b.consecutiveTimeouts >= b.limits.maxTimeoutsBeforeRecovery) beginRecovery(b);
    return Status::Ok;
}

// ---- read-only queries ----------------------------------------------------------------------

inline uint64_t clientFeatures(const Bridge &b, uint32_t clientHandle) {
    const uint32_t raw = clientHandle & HandleIndexMask;
    if (!raw || raw > MaxClients) return 0;
    const ClientSlot &c = b.clients[raw - 1];
    if (!c.live) return 0;
    return (uint64_t(c.featuresHi) << 32) | c.featuresLo;
}

inline Status clientUsage(const Bridge &b, uint32_t clientHandle, uint64_t *usedBytes, uint64_t *quotaBytes, uint32_t *resourceCount) {
    const uint32_t raw = clientHandle & HandleIndexMask;
    const uint32_t gen = (clientHandle >> HandleGenShift) & HandleGenMask;
    if (!raw || raw > MaxClients || !gen) return Status::InvalidArgument;
    const ClientSlot &c = b.clients[raw - 1];
    if (!c.live || c.generation != gen) return Status::StaleHandle;
    if (usedBytes) *usedBytes = c.usedBytes;
    if (quotaBytes) *quotaBytes = c.quotaBytes;
    if (resourceCount) *resourceCount = c.resourceCount;
    return Status::Ok;
}

inline Status shutdownBridge(Bridge &b) {
    for (uint32_t ei = 0; ei < EngineCount; ++ei) b.runningJob[ei] = 0;
    for (uint32_t ji = 0; ji < MaxJobs; ++ji) b.jobs[ji].live = false;
    for (uint32_t wi = 0; wi < MaxWaiters; ++wi) b.waiters[wi].live = false;
    for (uint32_t ri = 0; ri < MaxResources; ++ri) b.resources[ri].live = false;
    for (uint32_t ci = 0; ci < MaxClients; ++ci) b.clients[ci].live = false;
    b.activeClients = 0;
    b.state = StateDisabled;
    return Status::Ok;
}

} // namespace WexBridge

#endif // WEXBRIDGE_CORE_HPP
