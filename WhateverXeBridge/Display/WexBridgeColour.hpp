// WexBridgeColour.hpp - colour-stage number formats and LUT interpolation for the display
// pipeline (linearization table -> 3x3 matrix/offset -> gamma table).
// SPDX-License-Identifier: BSD-3-Clause
// Ported from XeGfx v0.1.5 kexts/XeGfxIntelFB/xefb_colour.h (BSD-2-Clause, Copyright (c) 2026
// watchthelight), see WhateverXeBridge/License/XeGfx-BSD-2-Clause.txt and NOTICE.md.
// Pure integer/fixed-point math: no registers, no floating point, no locks. Host-tested by
// tests/wexbridge_colour.cpp; usable unchanged inside a kext if a later phase wires it to
// WhateverXe's display colour pipeline.

#ifndef WEXBRIDGE_COLOUR_HPP
#define WEXBRIDGE_COLOUR_HPP

#include "../Core/WexBridgeAbi.hpp"

namespace WexBridge {
namespace Colour {

constexpr uint32_t LutMax = 1025u;
constexpr uint32_t ColPre  = 1u; // linearization table present
constexpr uint32_t ColPost = 2u; // gamma table present
constexpr uint32_t ColCsc  = 4u; // matrix is not the identity
constexpr uint32_t ColAllFlags = ColPre | ColPost | ColCsc;

// Layout expected from a display transaction (three rows of r, g, b, offset as IEEE-754 bits;
// table entries are r, g, b per index).
struct Stage {
    uint32_t flags;
    uint32_t preN;
    uint32_t postN;
    uint32_t m[12];
    uint32_t pre[LutMax][3];
    uint32_t post[LutMax][3];
};

struct StageMeta {
    uint32_t flags;
    uint32_t preN;
    uint32_t postN;
    uint32_t matrix[12];
};

// IEEE-754 single in bits `f` as a fixed-point number with `frac` fraction bits, rounded;
// saturates at +-2^40. Pure integer; no host FPU state is touched.
inline int64_t fix(uint32_t f, int frac) {
    const int e = static_cast<int>((f >> 23) & 255u);
    const int s = e - 150 + frac;
    if (!e) return 0;
    const int64_t big = int64_t(1) << 40;
    const int64_t m = static_cast<int64_t>((f & 0x7fffffu) | 0x800000u);
    const int64_t v = (e == 255 || s > 16) ? big : (s >= 0) ? (m << s) : (s < -25) ? 0 : ((m + (int64_t(1) << (-s - 1))) >> -s);
    return (f >> 31) ? -v : v;
}

// Value clamped to 0..1.0 in `frac` fraction bits.
inline uint32_t unit(uint32_t f, int frac) {
    const int64_t v = fix(f, frac);
    const int64_t one = int64_t(1) << frac;
    return v < 0 ? 0u : v > one ? static_cast<uint32_t>(one) : static_cast<uint32_t>(v);
}

// Matrix coefficient: sign, 3 exponent bits, 9 mantissa bits (i915 ilk_csc_convert_ctm).
inline uint32_t cscCoeff(uint32_t f) {
    static const struct { uint32_t below, exp; int frac; } r[5] = { // below: in 1/65536
        { 0x2000, 3, 12 }, { 0x4000, 2, 11 }, { 0x8000, 1, 10 }, { 0x10000, 0, 9 }, { 0x20000, 7, 8 } };
    const uint32_t a = f & 0x7fffffffu;
    const uint32_t sign = (f >> 31) ? 0x8000u : 0u;
    const int64_t w = fix(a, 16);
    uint32_t exp = 6;
    int frac = 7;
    for (int i = 0; i < 5; ++i) {
        if (w < static_cast<int64_t>(r[i].below)) { exp = r[i].exp; frac = r[i].frac; break; }
    }
    int64_t v = fix(a, frac + 3) + 4;
    if (v > 0xfff) v = 0xfff;
    v &= 0xff8;
    return v ? (sign | (exp << 12) | static_cast<uint32_t>(v)) : 0u;
}

inline uint32_t cscOffset(uint32_t f) {
    return static_cast<uint32_t>(fix(f, 12)) & 0x1fffu;
}

// Entry i of n of a table of tn entries, both spread over 0..1.0, interpolated between its two
// neighbours; result has 16 fraction bits.
inline uint32_t lutAt(const uint32_t (*t)[3], uint32_t tn, unsigned c, uint32_t i, uint32_t n) {
    if (tn < 2u || n < 2u) return tn ? unit(t[0][c], 16) : 0u;
    const uint64_t p = uint64_t(i) * (tn - 1u);
    const uint32_t d = n - 1u;
    const uint32_t k = static_cast<uint32_t>(p / d);
    const uint32_t r = static_cast<uint32_t>(p % d);
    const uint32_t a = unit(t[k][c], 16);
    if (!r) return a;
    const int64_t b = unit(t[k + 1u][c], 16);
    return static_cast<uint32_t>(a + ((b - static_cast<int64_t>(a)) * r + (b >= a ? d / 2 : -(int64_t)(d / 2))) / d);
}

// PREC_PAL_DATA style packed 10-bit r,g,b for table index i in 0..1023.
inline uint32_t lut10(const uint32_t (*t)[3], uint32_t tn, uint32_t i) {
    uint32_t w = 0;
    for (unsigned c = 0; c < 3; ++c) {
        const uint64_t v = uint64_t(lutAt(t, tn, c, i, 1024u)) * 1023u + 32768u;
        w = (w << 10) | static_cast<uint32_t>(v >> 16);
    }
    return w;
}

inline bool cscIdentity(const uint32_t *m) {
    for (int i = 0; i < 12; ++i) {
        if ((i % 5) ? ((m[i] & 0x7fffffffu) != 0u) : (m[i] != 0x3f800000u)) return false;
    }
    return true;
}

// Bridge-side metadata validation used before the stage math is ever applied to a display
// transaction. It only checks the declared sizes and flag consistency; tables are caller
// storage and are not touched. Preserves the distinction between "stage absent" and "stage
// present with invalid size".
inline Status validateStageMeta(const StageMeta &s) {
    if (s.flags & ~ColAllFlags) return Status::InvalidArgument;
    if (s.flags & ColPre) {
        if (s.preN < 2u || s.preN > LutMax) return Status::InvalidArgument;
    } else if (s.preN != 0u) {
        return Status::InvalidArgument;
    }
    if (s.flags & ColPost) {
        if (s.postN < 2u || s.postN > LutMax) return Status::InvalidArgument;
    } else if (s.postN != 0u) {
        return Status::InvalidArgument;
    }
    const bool identity = cscIdentity(s.matrix);
    if ((s.flags & ColCsc) && identity) return Status::InvalidArgument;
    return Status::Ok;
}

// Number of 6-bpc panel levels (the Acer N156HGA-EA3 reference panel is 6 bpc) produced for a
// 10-bit stage value. Used by tests/tools to reason about gradient stepping; no dithering is
// applied here because dithering belongs to the display engine, not to the colour conversion.
inline uint32_t bpcLevels(uint32_t bits) {
    return bits >= 1u && bits <= 16u ? (1u << bits) : 0u;
}

} // namespace Colour
} // namespace WexBridge

#endif // WEXBRIDGE_COLOUR_HPP
