// WexBridgeAbi.hpp - versioned contract between WhateverXeBridge kernel and userspace sides.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// This header is shared by the kernel plugin, host tests and userspace tools. It must stay
// C++17, freestanding (no STL, no exceptions, no RTTI) and free of platform headers so the
// same bytes are laid out identically in both worlds.
//
// The bridge is a cooperative layer: WhateverXe (and the Apple drivers it adapts) remains
// the sole owner of the PCI function, MMIO, display engine and engines. Nothing in this
// contract grants raw memory, register or command submission access to userspace. Every
// operation is bounded, typed and validated against resources the client already owns.

#ifndef WEXBRIDGE_ABI_HPP
#define WEXBRIDGE_ABI_HPP

#include <stdint.h>
#include <stddef.h>

namespace WexBridge {

// ---------------------------------------------------------------------------------------------
// Contract identity and version negotiation
// ---------------------------------------------------------------------------------------------

constexpr uint32_t AbiMagic        = 0x57454252u; // 'WEBR'
constexpr uint32_t AbiMajor        = 1u;
constexpr uint32_t AbiMinor        = 1u;
constexpr uint32_t AbiPatch        = 0u;
constexpr uint16_t AbiHeaderBytes  = 16u;         // magic..flags, see AbiHeader
constexpr uint16_t AbiReserved     = 0u;

constexpr const char *BridgeIdentifier = "org.b00t0x.WhateverXeBridge";

// Compatibility rule: same major version, client minor <= server minor. A client sending a
// newer minor or a different major is rejected instead of guessed. structBytes guards the
// binary layout of the header itself; every other structure carries its own size/version.
struct AbiHeader {
    uint32_t magic;        // AbiMagic
    uint16_t major;        // AbiMajor of the caller
    uint16_t minor;        // AbiMinor of the caller
    uint16_t headerBytes;  // sizeof(AbiHeader) expected by the caller (16)
    uint16_t reserved;     // must be 0
    uint32_t structBytes;  // sizeof(AbiHeader) as compiled by the caller (20)
    uint32_t flags;        // must be 0 in ABI 1.0
};

static_assert(sizeof(AbiHeader) == 20, "WexBridge ABI header layout changed");

enum class Status : int32_t {
    Ok = 0,
    InvalidArgument = 1,
    NotSupported = 2,
    Busy = 3,
    QuotaExceeded = 4,
    NotFound = 5,
    StaleHandle = 6,
    OwnershipViolation = 7,   // handle belongs to another client
    UnsupportedEngine = 8,
    UnsupportedFormat = 9,
    OutOfBounds = 10,
    Overlap = 11,
    AbiMismatch = 12,
    Inactive = 13,            // bridge not enabled (default until qualified)
    RecoveryRequired = 14,
    DeviceLost = 15,
    Pending = 16,
    Timeout = 17,
    Cancelled = 18,
    NotMapped = 19,
    AlreadyExists = 20,
    Overflow = 21,
    Internal = 22,
};

inline const char *statusName(Status s) {
    switch (s) {
        case Status::Ok: return "ok";
        case Status::InvalidArgument: return "invalid-argument";
        case Status::NotSupported: return "not-supported";
        case Status::Busy: return "busy";
        case Status::QuotaExceeded: return "quota-exceeded";
        case Status::NotFound: return "not-found";
        case Status::StaleHandle: return "stale-handle";
        case Status::OwnershipViolation: return "ownership-violation";
        case Status::UnsupportedEngine: return "unsupported-engine";
        case Status::UnsupportedFormat: return "unsupported-format";
        case Status::OutOfBounds: return "out-of-bounds";
        case Status::Overlap: return "overlap";
        case Status::AbiMismatch: return "abi-mismatch";
        case Status::Inactive: return "inactive";
        case Status::RecoveryRequired: return "recovery-required";
        case Status::DeviceLost: return "device-lost";
        case Status::Pending: return "pending";
        case Status::Timeout: return "timeout";
        case Status::Cancelled: return "cancelled";
        case Status::NotMapped: return "not-mapped";
        case Status::AlreadyExists: return "already-exists";
        case Status::Overflow: return "overflow";
        case Status::Internal: return "internal";
    }
    return "unknown";
}

// ---------------------------------------------------------------------------------------------
// Hardware identity and capability vocabulary
// ---------------------------------------------------------------------------------------------

// These numeric codes mirror XELP::Family / Display / GT in WhateverXe/kern_xelp_devices.hpp.
// The kernel adapter converts them explicitly; userspace tools receive them through the JSON
// discovery document. They are part of the ABI and must never change meaning silently.
enum FamilyCode : uint32_t {
    FamilyUnknown = 0, FamilyTigerLake = 1, FamilyAlderLakeN = 2, FamilyRocketLake = 3,
    FamilyAlderLakeS = 4, FamilyAlderLakeP = 5, FamilyRaptorLakeS = 6, FamilyRaptorLakeP = 7,
};
enum DisplayCode : uint32_t { DisplayUnknown = 0, DisplayXeD = 12, DisplayXeLPD = 13 };
enum GtCode : uint32_t {
    GtUnknown = 0, GtTglGt2 = 1, GtTglG4 = 2, GtAdlnSmall = 3, GtAdlsSmall = 4,
    GtTglGt1 = 5, GtAdlpMobile = 6,
};

struct DeviceInfo {
    uint32_t vendorId;        // physical PCI vendor id (0x8086)
    uint32_t deviceId;        // physical PCI device id (e.g. 0x46A3)
    uint32_t revision;        // PCI revision
    uint32_t subsystemVendor; // 0x1025 on the Acer reference unit
    uint32_t subsystemId;     // 0x1616
    uint32_t family;          // FamilyCode
    uint32_t display;         // DisplayCode
    uint32_t gt;              // GtCode
    uint64_t bar0Bytes;       // length of the MMIO BAR observed by the owner (0 = not observed)
};

enum EngineBit : uint32_t {
    EngineRCS  = 1u << 0, // render
    EngineCCS  = 1u << 1, // compute
    EngineVCS  = 1u << 2, // video decode
    EngineVCS2 = 1u << 3, // second video decode
    EngineBCS  = 1u << 4, // blitter
    EngineVECS = 1u << 5, // video enhancement
};
constexpr uint32_t EngineAll = 0x3Fu;

constexpr uint32_t engineIndex(uint32_t bit) {
    return bit == EngineRCS ? 0u : bit == EngineCCS ? 1u : bit == EngineVCS ? 2u :
           bit == EngineVCS2 ? 3u : bit == EngineBCS ? 4u : bit == EngineVECS ? 5u : 0xFFu;
}

inline const char *engineName(uint32_t bit) {
    switch (bit) {
        case EngineRCS: return "rcs";
        case EngineCCS: return "ccs";
        case EngineVCS: return "vcs";
        case EngineVCS2: return "vcs2";
        case EngineBCS: return "bcs";
        case EngineVECS: return "vecs";
        default: return "unknown";
    }
}

// Codec bits shared by the media planner and the capability contract. Presence of a bit means
// "the Intel media engine for this platform supports it and the bridge knows how to route the
// session to a backend once one is bound". It does not mean the bridge itself decodes.
enum CodecBit : uint64_t {
    CodecH264 = 1ull << 0,
    CodecHEVC = 1ull << 1,
    CodecVP9  = 1ull << 2,
    CodecAV1  = 1ull << 3,
    CodecVP8  = 1ull << 4,
};

// Feature bits negotiated with a client. Only behaviour implemented and covered by a host test
// is advertised. HardwareSubmission and XeGfxKernelCoexist are intentionally never set:
//   - no qualified submission backend exists inside WhateverXe yet;
//   - XeGfx.kext owns the PCI function and display path and cannot coexist with WhateverXe.
enum FeatureBit : uint64_t {
    FeatureRegistryPublication   = 1ull << 0, // kernel publishes versioned capability record
    FeatureVersionNegotiation    = 1ull << 1,
    FeatureClientIsolation       = 1ull << 2,
    FeatureEngineArbitration     = 1ull << 3,
    FeatureTimelineFence         = 1ull << 4,
    FeatureRecoveryStateMachine  = 1ull << 5,
    FeatureSurfaceValidation     = 1ull << 6,
    FeatureZeroCopyPlanner       = 1ull << 7,
    FeatureMediaSessionPlan      = 1ull << 8, // admission plan from parsed headers / parameters
    FeatureXeGfxParserPort       = 1ull << 9, // BSD-2 XeGfx bitstream parsers vendored and tested
    FeatureDisplayColourMath     = 1ull << 10, // BSD-2 XeGfx colour-stage math ported and tested
    FeatureHardwareSubmission    = 1ull << 11, // reserved: never advertised
    FeatureXeGfxKernelCoexist    = 1ull << 12, // reserved: architecturally incompatible
};
constexpr uint64_t FeatureBase =
    FeatureRegistryPublication | FeatureVersionNegotiation | FeatureClientIsolation |
    FeatureEngineArbitration | FeatureTimelineFence | FeatureRecoveryStateMachine |
    FeatureSurfaceValidation | FeatureZeroCopyPlanner | FeatureMediaSessionPlan |
    FeatureXeGfxParserPort | FeatureDisplayColourMath;
constexpr uint64_t FeatureNeverAdvertised = FeatureHardwareSubmission | FeatureXeGfxKernelCoexist;

// ---------------------------------------------------------------------------------------------
// Resource and surface vocabulary
// ---------------------------------------------------------------------------------------------

enum class ResourceKind : uint32_t {
    Buffer = 1,       // opaque GPU buffer owned by the client
    Surface = 2,      // typed surface (see SurfaceFormat)
    Context = 3,      // engine affinity + lifecycle anchor for submissions
    Fence = 4,        // monotonic timeline fence
    MediaSession = 5, // admission record for a planned media session
};

enum class SurfaceFormat : uint32_t {
    Unknown = 0,
    NV12 = 1,      // 8-bit 4:2:0 semi-planar
    P010 = 2,      // 10-bit 4:2:0 semi-planar, 16-bit container
    BGRA8 = 3,     // 8-bit packed
    RGB10A2 = 4,   // 10-bit packed (ARGB2101010 display format)
};

inline uint32_t surfacePlanes(SurfaceFormat f) {
    return (f == SurfaceFormat::NV12 || f == SurfaceFormat::P010) ? 2u : (f == SurfaceFormat::BGRA8 || f == SurfaceFormat::RGB10A2) ? 1u : 0u;
}

enum SurfaceTiling : uint32_t { TilingLinear = 0, TilingX = 1, TilingY = 2, TilingTile4 = 3 };

enum SurfaceFlag : uint32_t {
    SurfaceFlagIOSurfaceBacked = 1u << 0, // storage handed over by an IOSurface (no user pointer)
    SurfaceFlagCpuReadable     = 1u << 1,
    SurfaceFlagProtected       = 1u << 2, // DRM/protected content: never planned through copy paths
    SurfaceFlagExternal        = 1u << 3, // imported from another process/vendor
};

struct SurfaceDesc {
    uint32_t format;       // SurfaceFormat
    uint32_t width;
    uint32_t height;
    uint32_t strideBytes;  // plane 0 row stride
    uint32_t planeStride[3]; // per-plane row stride (bytes); plane 0 must equal strideBytes
    uint64_t planeOffset[3]; // per-plane byte offset from the start of the allocation
    uint64_t sizeBytes;    // total allocation size claimed by the producer
    uint32_t tiling;       // SurfaceTiling
    uint32_t flags;        // SurfaceFlag bits
};

// ---------------------------------------------------------------------------------------------
// Bounded request structures (ABI 1.0)
// ---------------------------------------------------------------------------------------------

// Resource flags. Only the import bit exists in ABI 1.1; every other bit is refused.
enum ResourceFlag : uint32_t {
    // The storage already exists and belongs to a producer (an IOSurface). The owner imports
    // it instead of allocating: it is still quota-accounted, addressed in the owner window,
    // validated like any other resource, and released through the backend that supplied it.
    ResourceFlagIOSurfaceImport = 1u << 0,
};

struct ResourceRequest {
    uint32_t structBytes;  // sizeof(ResourceRequest)
    uint32_t kind;         // ResourceKind
    uint32_t format;       // SurfaceFormat for Surface, 0 otherwise
    uint32_t engines;      // engine mask for Context, 0 otherwise
    uint64_t sizeBytes;    // Buffer/Surface storage size; ignored (but checked) when importing
    uint64_t gpuAddress;   // 0 = not mapped; otherwise inside the bridge address window
    uint32_t flags;        // ResourceFlag bits
    uint32_t reserved;
    uint64_t surfaceID;    // producer surface to import when ResourceFlagIOSurfaceImport is set
};

// A submission never names an arbitrary address: srcResource/dstResource must be mapped resources
// owned by the calling client, offsets are validated against their sizes, and total transfer is
// capped by Limits::maxJobBytes. fence (optional) is signalled with fenceValue on completion.
struct SubmitRequest {
    uint32_t structBytes;  // sizeof(SubmitRequest)
    uint32_t context;      // ContextHandle
    uint32_t engine;       // exactly one EngineBit
    uint32_t srcResource;  // mapped Buffer/Surface handle
    uint32_t dstResource;  // 0, or mapped Buffer/Surface handle
    uint32_t fence;        // 0, or FenceHandle
    uint32_t timeoutMs;    // 0 = default (Limits::defaultTimeoutMs)
    uint32_t flags;        // must be 0 in ABI 1.0
    uint64_t srcOffset;
    uint64_t dstOffset;
    uint32_t srcBytes;
    uint32_t dstBytes;
    uint64_t fenceValue;   // strictly increasing for a given fence
};

struct JobDispatch {
    uint32_t job;          // JobHandle for completeJob()/failJob()
    uint32_t client;       // ClientHandle that owns the job
    uint32_t engine;       // EngineBit
    uint32_t srcResource;
    uint32_t dstResource;
    uint32_t srcBytes;
    uint32_t dstBytes;
    uint64_t srcGpuAddress; // validated address inside the client's own resource
    uint64_t dstGpuAddress;
    uint64_t fenceValue;
    uint64_t sequence;
    uint64_t deadlineNs;
};

} // namespace WexBridge

#endif // WEXBRIDGE_ABI_HPP
