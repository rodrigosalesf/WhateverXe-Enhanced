// WexBridgeMedia.hpp - media session admission from inspected stream metadata.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// Turns a bitstream summary (produced by Media/WexBridgeMediaParsers.hpp from the
// vendored BSD-2 XeGfx parsers) into a bounded session plan: surface format, aligned
// plane geometry, required pool size, preferred engine and denial reason. The plan is
// an admission record only; no hardware decode/encode backend exists in the bridge,
// so an admitted plan does not claim playback or encoding capability.
//
// Freestanding C++17; usable from the kernel side if a future phase exposes it.

#ifndef WEXBRIDGE_MEDIA_HPP
#define WEXBRIDGE_MEDIA_HPP

#include "WexBridgeCore.hpp"

namespace WexBridge {

enum class Codec : uint32_t {
    Unknown = 0,
    H264 = 1,
    HEVC = 2,
    VP9 = 3,
    AV1 = 4,
    VP8 = 5,
};

inline uint64_t codecBit(Codec c) {
    switch (c) {
        case Codec::H264: return CodecH264;
        case Codec::HEVC: return CodecHEVC;
        case Codec::VP9: return CodecVP9;
        case Codec::AV1: return CodecAV1;
        case Codec::VP8: return CodecVP8;
        default: return 0u;
    }
}

inline const char *codecName(Codec c) {
    switch (c) {
        case Codec::H264: return "h264";
        case Codec::HEVC: return "hevc";
        case Codec::VP9: return "vp9";
        case Codec::AV1: return "av1";
        case Codec::VP8: return "vp8";
        default: return "unknown";
    }
}

enum class MediaDirection : uint32_t { Decode = 0, Encode = 1 };

// Summary filled by the parser glue. chromaFormat uses the ITU-T convention:
// 0 = monochrome, 1 = 4:2:0, 2 = 4:2:2, 3 = 4:4:4.
struct MediaStreamInfo {
    Codec codec;
    uint32_t width;
    uint32_t height;
    uint32_t bitDepth;
    uint32_t chromaFormat;
    uint32_t profile;
    uint32_t level;
    uint32_t tileCols;
    uint32_t tileRows;
    bool fullRange;
    bool keyframe;
    uint32_t parsedUnits;   // NAL units / OBUs / frames inspected, for diagnostics
};

enum class MediaDeny : uint32_t {
    None = 0,
    UnknownCodec,
    FeatureNotNegotiated,
    UnsupportedCodec,
    UnsupportedEncode,
    InvalidDimensions,
    Oversize,
    UnsupportedBitDepth,
    UnsupportedChroma,
    UnsupportedFormat,
    EngineUnavailable,
    QuotaExceeded,
};

inline const char *mediaDenyName(MediaDeny d) {
    switch (d) {
        case MediaDeny::None: return "admitted";
        case MediaDeny::UnknownCodec: return "unknown-codec";
        case MediaDeny::FeatureNotNegotiated: return "feature-not-negotiated";
        case MediaDeny::UnsupportedCodec: return "unsupported-codec";
        case MediaDeny::UnsupportedEncode: return "unsupported-encode";
        case MediaDeny::InvalidDimensions: return "invalid-dimensions";
        case MediaDeny::Oversize: return "oversize";
        case MediaDeny::UnsupportedBitDepth: return "unsupported-bit-depth";
        case MediaDeny::UnsupportedChroma: return "unsupported-chroma";
        case MediaDeny::UnsupportedFormat: return "unsupported-format";
        case MediaDeny::EngineUnavailable: return "engine-unavailable";
        case MediaDeny::QuotaExceeded: return "quota-exceeded";
    }
    return "unknown";
}

struct MediaPlan {
    bool admitted;
    MediaDeny deny;
    uint32_t surfaceFormat;   // SurfaceFormat
    uint32_t engine;          // preferred single EngineBit (0 if none)
    uint32_t engines;         // acceptable engine mask
    uint32_t alignedWidth;
    uint32_t alignedHeight;
    uint32_t yStride;
    uint32_t uvStride;
    uint64_t uvOffset;
    uint64_t frameBytes;
    uint64_t poolBytes;       // frameBytes * surfaces
    uint32_t surfaces;
    const char *reason;
};

// Build the linear NV12/P010 surface description matching a plan, for validateSurface().
inline SurfaceDesc planSurfaceDesc(const MediaPlan &plan) {
    SurfaceDesc d {};
    d.format = plan.surfaceFormat;
    d.width = plan.alignedWidth;
    d.height = plan.alignedHeight;
    d.strideBytes = plan.yStride;
    d.planeStride[0] = plan.yStride;
    d.planeStride[1] = plan.uvStride;
    d.planeOffset[0] = 0;
    d.planeOffset[1] = plan.uvOffset;
    d.planeOffset[2] = 0;
    d.sizeBytes = plan.frameBytes;
    d.tiling = TilingLinear;
    d.flags = 0;
    return d;
}

inline MediaPlan planMediaSession(const DeviceCapabilities &caps, uint64_t negotiatedFeatures,
                                  uint32_t negotiatedEngines, const MediaStreamInfo &info,
                                  MediaDirection dir, uint32_t surfaceCount = 4,
                                  uint64_t availableQuotaBytes = DefaultClientQuota) {
    MediaPlan plan {};
    plan.admitted = false;
    plan.deny = MediaDeny::UnknownCodec;
    plan.reason = "unknown codec";

    if (!(negotiatedFeatures & FeatureMediaSessionPlan)) {
        plan.deny = MediaDeny::FeatureNotNegotiated;
        plan.reason = "client did not negotiate FeatureMediaSessionPlan";
        return plan;
    }
    const uint64_t bit = codecBit(info.codec);
    if (!bit) return plan;
    if (!(caps.decodeCodecs & bit) && !(caps.encodeCodecs & bit)) {
        plan.deny = MediaDeny::UnsupportedCodec;
        plan.reason = "codec is not advertised by this platform profile";
        return plan;
    }
    if (dir == MediaDirection::Encode && !(caps.encodeCodecs & bit)) {
        plan.deny = MediaDeny::UnsupportedEncode;
        plan.reason = "codec has no encode support in this profile";
        return plan;
    }
    if (dir == MediaDirection::Decode && !(caps.decodeCodecs & bit)) {
        plan.deny = MediaDeny::UnsupportedCodec;
        plan.reason = "codec has no decode support in this profile";
        return plan;
    }
    if (info.width == 0u || info.height == 0u || (info.width & 1u) || (info.height & 1u)) {
        plan.deny = MediaDeny::InvalidDimensions;
        plan.reason = "dimensions must be non-zero and even for 4:2:0";
        return plan;
    }
    if (info.width > caps.maxMediaDimension || info.height > caps.maxMediaDimension) {
        plan.deny = MediaDeny::Oversize;
        plan.reason = "dimensions exceed the platform media bound";
        return plan;
    }
    if (info.chromaFormat != 1u) {
        plan.deny = MediaDeny::UnsupportedChroma;
        plan.reason = "only 4:2:0 streams have a validated bridge surface layout";
        return plan;
    }
    if (info.bitDepth != 8u && info.bitDepth != 10u) {
        plan.deny = MediaDeny::UnsupportedBitDepth;
        plan.reason = "only 8-bit (NV12) and 10-bit (P010) 4:2:0 are planned";
        return plan;
    }

    const uint32_t engineMask = dir == MediaDirection::Decode ? (EngineVCS | EngineVCS2) : EngineVECS;
    uint32_t usable = engineMask & caps.engines & negotiatedEngines;
    if (!usable) {
        plan.deny = MediaDeny::EngineUnavailable;
        plan.reason = "no negotiated engine serves this media direction";
        return plan;
    }
    // Preferred engine: VCS for decode (VCS2 is the fallback), VECS for encode.
    const uint32_t preferred = dir == MediaDirection::Decode
        ? ((usable & EngineVCS) ? EngineVCS : EngineVCS2) : EngineVECS;

    const SurfaceFormat fmt = info.bitDepth == 8u ? SurfaceFormat::NV12 : SurfaceFormat::P010;
    const uint32_t bpp = info.bitDepth == 8u ? 1u : 2u;
    const uint64_t yStride = alignUp64(uint64_t(info.width) * bpp, SurfaceAlignment);
    const uint64_t uvStride = yStride; // interleaved UV: one 2*bpp sample pair per 2 luma columns
    const uint64_t yBytes = yStride * info.height;
    const uint64_t uvOffset = alignUp64(yBytes, SurfaceAlignment);
    const uint64_t uvBytes = uvStride * (info.height / 2u);
    const uint64_t frameBytes = uvOffset + uvBytes;
    if (frameBytes > MaxSurfaceBytes / (surfaceCount ? surfaceCount : 1u) || surfaceCount == 0u) {
        plan.deny = MediaDeny::Oversize;
        plan.reason = "aligned frame pool exceeds the surface bound";
        return plan;
    }
    const uint64_t poolBytes = frameBytes * surfaceCount;
    if (poolBytes > availableQuotaBytes) {
        plan.deny = MediaDeny::QuotaExceeded;
        plan.reason = "surface pool exceeds the client's available quota";
        return plan;
    }

    plan.admitted = true;
    plan.deny = MediaDeny::None;
    plan.surfaceFormat = static_cast<uint32_t>(fmt);
    plan.engine = preferred;
    plan.engines = usable;
    plan.alignedWidth = info.width;
    plan.alignedHeight = info.height;
    plan.yStride = static_cast<uint32_t>(yStride);
    plan.uvStride = static_cast<uint32_t>(uvStride);
    plan.uvOffset = uvOffset;
    plan.frameBytes = frameBytes;
    plan.poolBytes = poolBytes;
    plan.surfaces = surfaceCount;
    plan.reason = "admitted";
    return plan;
}

} // namespace WexBridge

#endif // WEXBRIDGE_MEDIA_HPP
