// WexBridgeMediaParsers.hpp - host-side glue around the vendored BSD-2 XeGfx bitstream
// parsers (Media/XeGfxParsers/{h264,hevc,vp9,av1}parse.{c,h}, pinned at XeGfx v0.1.5
// commit ff43e26ab6442dd3bc33af823a4445c8b834def0; see XEGFX_ORIGIN.md).
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// The four C translation units are compiled inside distinct namespaces of this header so
// that their private static helpers (all named Br/u/ue/...) cannot collide. The C sources
// themselves are kept byte-identical to upstream; only this wrapper is WEX code.
// Header-only, host-only: this file is not included by the kext build, and no parser
// result is ever fed to hardware. Callers get a MediaStreamInfo summary that is checked
// by Core/WexBridgeMedia.hpp and by the host tests.

#ifndef WEXBRIDGE_MEDIA_PARSERS_HPP
#define WEXBRIDGE_MEDIA_PARSERS_HPP

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "../Core/WexBridgeMedia.hpp"

// The vendored C sources include their own headers; provide the standard C headers inside
// the same namespace first because the parser headers assume they are already visible.
namespace WexBridge {
namespace XeGfxParsers {
namespace h264 {
#include "XeGfxParsers/h264parse.c"
}
namespace hevc {
#include "XeGfxParsers/hevcparse.c"
}
namespace vp9 {
#include "XeGfxParsers/vp9parse.c"
}
namespace av1 {
#include "XeGfxParsers/av1parse.c"
}
} // namespace XeGfxParsers
} // namespace WexBridge

namespace WexBridge {

inline MediaStreamInfo emptyMediaStreamInfo(Codec codec) {
    MediaStreamInfo info {};
    info.codec = codec;
    info.bitDepth = 8;
    info.chromaFormat = 1;
    return info;
}

// ---- H.264 / Annex B ------------------------------------------------------------------------

// Reads Annex B NAL units: SPS/PPS update the parameter sets and the first coded slice
// fills the slice summary. Returns Ok once a valid SPS was parsed with plausible geometry.
inline Status inspectH264AnnexB(const uint8_t *data, size_t size, MediaStreamInfo *out) {
    typedef XeGfxParsers::h264::H264Params Params;
    typedef XeGfxParsers::h264::H264Slice Slice;
    if (!data || !size || !out) return Status::InvalidArgument;
    Params *p = nullptr;
    // Bounded storage on the stack: H264Params is ~7 KiB, acceptable for host tools/tests.
    Params params {};
    p = &params;
    Slice slice {};
    bool haveSps = false, havePps = false, haveSlice = false;
    size_t pos = 0;
    const uint8_t *nal = nullptr;
    size_t len = 0;
    uint32_t units = 0;
    while (XeGfxParsers::h264::h264_next_annexb(data, size, &pos, &nal, &len)) {
        if (!len) continue;
        units++;
        const int type = nal[0] & 0x1f;
        if (type == 7) {
            if (XeGfxParsers::h264::h264_parse_sps(p, nal, len) == 0) haveSps = true;
        } else if (type == 8) {
            if (XeGfxParsers::h264::h264_parse_pps(p, nal, len) == 0) havePps = true;
        } else if ((type == 1 || type == 5) && haveSps && havePps && !haveSlice) {
            if (XeGfxParsers::h264::h264_parse_slice_header(p, nal, len, &slice) == 0) haveSlice = true;
        }
    }
    if (!haveSps) return Status::InvalidArgument;
    const XeGfxParsers::h264::H264Sps *sps = nullptr;
    if (haveSlice) {
        const int ppsId = slice.pps_id;
        if (ppsId >= 0 && ppsId < 256 && p->pps[ppsId].valid) {
            const int spsId = p->pps[ppsId].sps_id;
            if (spsId >= 0 && spsId < 32 && p->sps[spsId].valid) sps = &p->sps[spsId];
        }
    }
    if (!sps) {
        for (int i = 0; i < 32; ++i) {
            if (p->sps[i].valid) { sps = &p->sps[i]; break; }
        }
    }
    if (!sps || sps->width <= 0 || sps->height <= 0) return Status::InvalidArgument;
    MediaStreamInfo info = emptyMediaStreamInfo(Codec::H264);
    info.width = static_cast<uint32_t>(sps->width);
    info.height = static_cast<uint32_t>(sps->height);
    info.bitDepth = static_cast<uint32_t>(8 + sps->bit_depth_luma_minus8);
    info.chromaFormat = sps->separate_colour_plane_flag ? 3u : static_cast<uint32_t>(sps->chroma_format_idc);
    info.profile = static_cast<uint32_t>(sps->profile_idc);
    info.level = static_cast<uint32_t>(sps->level_idc);
    info.fullRange = sps->video_full_range_flag != 0;
    info.keyframe = haveSlice && (slice.idr != 0 || slice.slice_type == 2 || slice.slice_type == 4);
    info.parsedUnits = units;
    *out = info;
    return Status::Ok;
}

// ---- HEVC / Annex B -------------------------------------------------------------------------

inline Status inspectHevcAnnexB(const uint8_t *data, size_t size, MediaStreamInfo *out) {
    typedef XeGfxParsers::hevc::HevcParams Params;
    typedef XeGfxParsers::hevc::HevcSlice Slice;
    if (!data || !size || !out) return Status::InvalidArgument;
    Params params {};
    Slice slice {};
    bool haveSps = false, havePps = false, haveSlice = false;
    size_t pos = 0;
    const uint8_t *nal = nullptr;
    size_t len = 0;
    uint32_t units = 0;
    while (XeGfxParsers::hevc::hevc_next_annexb(data, size, &pos, &nal, &len)) {
        if (len < 2) continue;
        units++;
        const int type = (nal[0] >> 1) & 0x3f;
        if (type == 33) {
            if (XeGfxParsers::hevc::hevc_parse_sps(&params, nal, len) >= 0) haveSps = true;
        } else if (type == 34) {
            if (XeGfxParsers::hevc::hevc_parse_pps(&params, nal, len) >= 0) havePps = true;
        } else if (type <= 31 && haveSps && havePps && !haveSlice) {
            if (XeGfxParsers::hevc::hevc_parse_slice_header(&params, nal, len, &slice) == 0) haveSlice = true;
        }
    }
    if (!haveSps) return Status::InvalidArgument;
    const XeGfxParsers::hevc::HevcSps *sps = nullptr;
    if (haveSlice) {
        const int ppsId = slice.pps_id;
        if (ppsId >= 0 && ppsId < 64 && params.pps[ppsId].valid) {
            const int spsId = params.pps[ppsId].sps_id;
            if (spsId >= 0 && spsId < 16 && params.sps[spsId].valid) sps = &params.sps[spsId];
        }
    }
    if (!sps) {
        for (int i = 0; i < 16; ++i) {
            if (params.sps[i].valid) { sps = &params.sps[i]; break; }
        }
    }
    if (!sps || sps->width <= 0 || sps->height <= 0) return Status::InvalidArgument;
    MediaStreamInfo info = emptyMediaStreamInfo(Codec::HEVC);
    info.width = static_cast<uint32_t>(sps->width);
    info.height = static_cast<uint32_t>(sps->height);
    info.bitDepth = static_cast<uint32_t>(sps->bit_depth_luma);
    info.chromaFormat = static_cast<uint32_t>(sps->chroma_format_idc);
    info.profile = static_cast<uint32_t>(sps->general_profile_idc);
    info.level = static_cast<uint32_t>(sps->general_level_idc);
    info.fullRange = sps->video_full_range_flag != 0;
    bool idr = false;
    if (haveSlice) {
        const int t = slice.nal_type;
        idr = (t == 19 || t == 20 || (t >= 16 && t <= 23));
    }
    info.keyframe = haveSlice && idr;
    info.parsedUnits = units;
    *out = info;
    return Status::Ok;
}

// ---- VP9 ------------------------------------------------------------------------------------

// Parses the first frame of `data` (a plain frame or a superframe payload, as stored in
// an IVF frame or WebM block). Returns Ok for a successfully parsed uncompressed header.
inline Status inspectVp9Frame(const uint8_t *data, size_t size, MediaStreamInfo *out) {
    if (!data || !size || !out) return Status::InvalidArgument;
    size_t sizes[8] = { 0 };
    const int frames = XeGfxParsers::vp9::vp9_superframe(data, size, sizes);
    if (frames <= 0 || sizes[0] == 0 || sizes[0] > size) return Status::InvalidArgument;
    XeGfxParsers::vp9::Vp9Hdr *h = nullptr;
    XeGfxParsers::vp9::Vp9Hdr hdr;
    XeGfxParsers::vp9::vp9_init(&hdr);
    h = &hdr;
    if (XeGfxParsers::vp9::vp9_parse(h, data, sizes[0]) != 0) return Status::InvalidArgument;
    if (h->show_existing_frame) return Status::NotSupported;
    if (h->width <= 0 || h->height <= 0) return Status::InvalidArgument;
    MediaStreamInfo info = emptyMediaStreamInfo(Codec::VP9);
    info.width = static_cast<uint32_t>(h->width);
    info.height = static_cast<uint32_t>(h->height);
    info.bitDepth = static_cast<uint32_t>(h->bit_depth);
    info.chromaFormat = (h->subsampling_x && h->subsampling_y) ? 1u : (h->subsampling_x || h->subsampling_y) ? 2u : 3u;
    info.profile = static_cast<uint32_t>(h->profile);
    info.fullRange = h->color_range != 0;
    info.keyframe = h->frame_type == 0; // KEY_FRAME
    info.tileCols = 1u << (h->tile_cols_log2 & 7);
    info.tileRows = 1u << (h->tile_rows_log2 & 7);
    info.parsedUnits = static_cast<uint32_t>(frames);
    *out = info;
    return Status::Ok;
}

// ---- AV1 ------------------------------------------------------------------------------------

// Parses a temporal unit (concatenated OBUs, as stored in an AV1 IVF frame or sample):
// sequence header -> Av1Seq, then the first frame header / frame OBU header.
inline Status inspectAv1TemporalUnit(const uint8_t *data, size_t size, MediaStreamInfo *out) {
    if (!data || !size || !out) return Status::InvalidArgument;
    XeGfxParsers::av1::Av1State state {};
    XeGfxParsers::av1::Av1Frame frame {};
    bool haveSeq = false, haveFrame = false;
    uint32_t units = 0;
    size_t off = 0;
    while (off < size) {
        XeGfxParsers::av1::Av1Obu obu {};
        if (XeGfxParsers::av1::av1_obu(data + off, size - off, &obu) != 0) break;
        units++;
        const uint8_t *payload = data + off + obu.header_len;
        if (obu.type == 1) {
            if (XeGfxParsers::av1::av1_parse_sequence_header(&state.seq, payload, obu.payload_len) == 0) haveSeq = true;
        } else if (haveSeq && !haveFrame && (obu.type == 3 || obu.type == 6)) {
            size_t bytes = 0;
            if (XeGfxParsers::av1::av1_parse_frame_header(&state, payload, obu.payload_len, &frame, &bytes) == 0)
                haveFrame = true;
        }
        off += obu.header_len + obu.payload_len;
        if (haveFrame) break;
    }
    if (!haveSeq) return Status::InvalidArgument;
    const XeGfxParsers::av1::Av1Seq &seq = state.seq;
    const uint32_t seqW = static_cast<uint32_t>(seq.max_frame_width_minus_1 + 1);
    const uint32_t seqH = static_cast<uint32_t>(seq.max_frame_height_minus_1 + 1);
    MediaStreamInfo info = emptyMediaStreamInfo(Codec::AV1);
    info.width = haveFrame && frame.upscaled_width > 0 ? static_cast<uint32_t>(frame.upscaled_width) : seqW;
    info.height = haveFrame && frame.frame_height > 0 ? static_cast<uint32_t>(frame.frame_height) : seqH;
    info.bitDepth = static_cast<uint32_t>(seq.bit_depth);
    info.chromaFormat = seq.mono_chrome ? 0u : (seq.subsampling_x && seq.subsampling_y) ? 1u : (seq.subsampling_x || seq.subsampling_y) ? 2u : 3u;
    info.profile = static_cast<uint32_t>(seq.profile);
    info.level = static_cast<uint32_t>(seq.seq_level_idx[0]);
    info.fullRange = seq.color_range != 0;
    info.keyframe = haveFrame && frame.frame_type == XeGfxParsers::av1::AV1_KEY_FRAME;
    info.tileCols = haveFrame ? static_cast<uint32_t>(frame.tile_cols) : 0u;
    info.tileRows = haveFrame ? static_cast<uint32_t>(frame.tile_rows) : 0u;
    info.parsedUnits = units;
    *out = info;
    return Status::Ok;
}

// ---- IVF container --------------------------------------------------------------------------

struct IvfInfo {
    char fourcc[5];
    uint16_t width;
    uint16_t height;
    uint32_t headerBytes;
    bool valid;
};

inline bool inspectIvfHeader(const uint8_t *data, size_t size, IvfInfo *out) {
    if (!data || size < 32 || !out) return false;
    if (data[0] != 'D' || data[1] != 'K' || data[2] != 'I' || data[3] != 'F') return false;
    IvfInfo info {};
    info.headerBytes = static_cast<uint32_t>(data[6]) | (static_cast<uint32_t>(data[7]) << 8);
    if (info.headerBytes < 32 || info.headerBytes > size) return false;
    for (int i = 0; i < 4; ++i) info.fourcc[i] = static_cast<char>(data[8 + i]);
    info.fourcc[4] = 0;
    info.width = static_cast<uint16_t>(data[12] | (data[13] << 8));
    info.height = static_cast<uint16_t>(data[14] | (data[15] << 8));
    info.valid = true;
    *out = info;
    return true;
}

// Iterates IVF frames, stopping after maxFrames; calls cb(context, payload, size) and
// stops early when cb returns false. Bounded by the buffer length.
template <typename Callback>
inline Status walkIvfFrames(const uint8_t *data, size_t size, uint32_t maxFrames, Callback cb) {
    IvfInfo ivf {};
    if (!inspectIvfHeader(data, size, &ivf)) return Status::InvalidArgument;
    size_t off = ivf.headerBytes;
    uint32_t seen = 0;
    while (off + 12 <= size && seen < maxFrames) {
        const uint32_t frameSize = static_cast<uint32_t>(data[off]) |
                                   (static_cast<uint32_t>(data[off + 1]) << 8) |
                                   (static_cast<uint32_t>(data[off + 2]) << 16) |
                                   (static_cast<uint32_t>(data[off + 3]) << 24);
        off += 12;
        if (frameSize > size - off) return Status::InvalidArgument;
        if (!cb(static_cast<uint32_t>(seen), data + off, static_cast<size_t>(frameSize))) break;
        off += frameSize;
        seen++;
    }
    return seen ? Status::Ok : Status::InvalidArgument;
}

// Convenience: inspect the first frame of an IVF file for VP9 ("VP90"/"VP09") or AV1 ("AV01").
inline Status inspectIvfFirstFrame(const uint8_t *data, size_t size, MediaStreamInfo *out) {
    IvfInfo ivf {};
    if (!inspectIvfHeader(data, size, &ivf)) return Status::InvalidArgument;
    const bool vp9 = (ivf.fourcc[0] == 'V' && ivf.fourcc[1] == 'P' && ivf.fourcc[2] == '9');
    const bool av1 = (ivf.fourcc[0] == 'A' && ivf.fourcc[1] == 'V' && ivf.fourcc[2] == '0' && ivf.fourcc[3] == '1');
    if (!vp9 && !av1) return Status::NotSupported;
    Status result = Status::InvalidArgument;
    walkIvfFrames(data, size, 1, [&](uint32_t, const uint8_t *payload, size_t payloadSize) {
        result = vp9 ? inspectVp9Frame(payload, payloadSize, out)
                     : inspectAv1TemporalUnit(payload, payloadSize, out);
        return false;
    });
    return result;
}

} // namespace WexBridge

#endif // WEXBRIDGE_MEDIA_PARSERS_HPP
