// WexBridgeZeroCopy.hpp - zero-copy eligibility planner for interoperating surfaces.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// The planner is pure: it compares two validated producer surface descriptions and
// decides whether they can be shared without touching pixels. It never maps, copies or
// submits anything. A Direct verdict only states that the two descriptions denote the
// same storage layout; granting access to that storage remains the owner's decision.
// Protected content is never eligible for any bridge path, including copies.

#ifndef WEXBRIDGE_ZEROCOPY_HPP
#define WEXBRIDGE_ZEROCOPY_HPP

#include "WexBridgeCore.hpp"

namespace WexBridge {

enum class ZeroCopyVerdict : uint32_t {
    Direct = 0,               // identical storage layout; share the handle, no copy
    BlitRequired = 1,         // same format/dimensions, different stride/offset/tiling
    ConversionRequired = 2,   // format or dimensions differ; a converter would be needed
    Rejected = 3,             // invalid, protected or unattributable storage: never bridge
};

inline const char *zeroCopyVerdictName(ZeroCopyVerdict v) {
    switch (v) {
        case ZeroCopyVerdict::Direct: return "direct";
        case ZeroCopyVerdict::BlitRequired: return "blit-required";
        case ZeroCopyVerdict::ConversionRequired: return "conversion-required";
        case ZeroCopyVerdict::Rejected: return "rejected";
    }
    return "unknown";
}

struct ZeroCopyPlan {
    ZeroCopyVerdict verdict;
    Status status;          // Ok for Direct, otherwise the cause or NotSupported
    uint64_t srcRequiredBytes;
    uint64_t dstRequiredBytes;
    const char *reason;
};

inline bool isProtected(const SurfaceDesc &d) {
    return (d.flags & SurfaceFlagProtected) != 0u;
}

inline ZeroCopyPlan planZeroCopy(const SurfaceDesc &src, const SurfaceDesc &dst,
                                 uint64_t maxDimension, uint64_t maxBytes) {
    ZeroCopyPlan plan {};
    plan.verdict = ZeroCopyVerdict::Rejected;
    plan.status = Status::InvalidArgument;
    plan.reason = "invalid surface description";

    Status s = validateSurface(src, maxDimension, maxBytes, &plan.srcRequiredBytes, nullptr);
    if (s != Status::Ok) {
        plan.status = s;
        plan.reason = "source surface failed validation";
        return plan;
    }
    s = validateSurface(dst, maxDimension, maxBytes, &plan.dstRequiredBytes, nullptr);
    if (s != Status::Ok) {
        plan.status = s;
        plan.reason = "destination surface failed validation";
        return plan;
    }
    // Protected frames never cross the bridge in either direction, not even through a
    // hypothetical blit. A protected surface paired with a clear one is a downgrade path.
    if (isProtected(src) || isProtected(dst)) {
        plan.status = Status::NotSupported;
        plan.reason = "protected content is never bridged";
        return plan;
    }
    // External storage without IOSurface provenance has no owner metadata the bridge can
    // trust for tiling or lifetime; reject instead of guessing a linear layout.
    const uint32_t bothFlags = src.flags | dst.flags;
    if ((bothFlags & SurfaceFlagExternal) && !(src.flags & SurfaceFlagIOSurfaceBacked) &&
        !(dst.flags & SurfaceFlagIOSurfaceBacked)) {
        plan.status = Status::InvalidArgument;
        plan.reason = "external surface without IOSurface provenance";
        return plan;
    }

    const bool sameGeometry = src.format == dst.format && src.width == dst.width && src.height == dst.height;
    if (!sameGeometry) {
        plan.verdict = ZeroCopyVerdict::ConversionRequired;
        plan.status = Status::NotSupported;
        plan.reason = "format or dimension change requires a converter";
        return plan;
    }
    if (src.tiling != dst.tiling) {
        plan.verdict = ZeroCopyVerdict::BlitRequired;
        plan.status = Status::NotSupported;
        plan.reason = "tiling differs; re-layout requires a blit";
        return plan;
    }
    const bool sameLayout = src.strideBytes == dst.strideBytes &&
                            src.planeStride[1] == dst.planeStride[1] &&
                            src.planeOffset[0] == dst.planeOffset[0] &&
                            src.planeOffset[1] == dst.planeOffset[1] &&
                            src.planeOffset[2] == dst.planeOffset[2];
    if (!sameLayout) {
        plan.verdict = ZeroCopyVerdict::BlitRequired;
        plan.status = Status::NotSupported;
        plan.reason = "stride or plane offset differs; re-layout requires a blit";
        return plan;
    }
    // Same layout, same format: a consumer may share the storage handle. The planner does
    // not verify that the two descriptions refer to the same physical allocation; the
    // owner must still bind the resource identity.
    plan.verdict = ZeroCopyVerdict::Direct;
    plan.status = Status::Ok;
    plan.reason = "identical surface layout";
    return plan;
}

} // namespace WexBridge

#endif // WEXBRIDGE_ZEROCOPY_HPP
