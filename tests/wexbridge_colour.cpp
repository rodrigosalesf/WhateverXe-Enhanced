// Host contract test for WhateverXeBridge/Display/WexBridgeColour.hpp.
//
// Contract basis: the colour-stage number formats of display 12/13 (linearization LUT ->
// 3x3 matrix + offsets -> gamma LUT) as implemented by XeGfx v0.1.5
// kexts/XeGfxIntelFB/xefb_colour.h (BSD-2-Clause) and its upstream host test
// tools/test_xefb_colour.c. The original header is vendored verbatim as
// WhateverXeBridge/License/xefb_colour.h.orig and serves as the differential oracle:
// the port must produce bit-identical results for every input, while adding metadata
// validation the original did not have.
//
// The test exercises the production header directly. It does not touch registers, the
// display engine or a panel transaction; wiring the port into WhateverXe's colour
// pipeline is a separate hardware-qualified step (docs/bridge/COMPATIBILITY_MATRIX.md).

#include "../WhateverXeBridge/Display/WexBridgeColour.hpp"

extern "C" {
#include "../WhateverXeBridge/License/xefb_colour.h.orig"
}

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <cstdlib>
#include <cstring>

using namespace WexBridge;

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); ++failures; } } while (0)

static uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

static double decodeCoeff(uint32_t c) {
    static const double scales[8] = { 1, .5, .25, .125, 0, 0, 4, 2 };
    const double v = ((c >> 3) & 0x1ff) / 512.0 * scales[(c >> 12) & 7];
    return (c & 0x8000) ? -v : v;
}

static void testDifferentialFloats() {
    // Special values first: zero, signed zero, infinity, NaN, denormals.
    const uint32_t special[] = { 0u, 0x80000000u, 0x7f800000u, 0xff800000u, 0x7fc00000u, 0x00000001u, 0x007fffffu, 0x00800000u, 0x3f800000u, 0xbf800000u };
    for (uint32_t f : special) {
        for (int frac : { 7, 8, 9, 12, 16, 20 }) {
            CHECK_EQ(Colour::fix(f, frac), xefb_fix(f, frac));
        }
        CHECK_EQ(Colour::unit(f, 16), xefb_unit(f, 16));
        CHECK_EQ(Colour::cscCoeff(f), xefb_csc_coeff(f));
        CHECK_EQ(Colour::cscOffset(f), xefb_csc_off(f));
    }
    // Upstream coverage: every coefficient in [-3.9999, 3.9999] step 0.0001.
    double worst = 0;
    for (int i = -39999; i < 40000; ++i) {
        const float f = i / 10000.f;
        const uint32_t got = Colour::cscCoeff(bits(f));
        CHECK_EQ(got, xefb_csc_coeff(bits(f)));
        const double error = std::fabs(decodeCoeff(got) - f);
        const double limit = std::fabs(f) < 1 ? 1.01 / 512 : std::fabs(f) < 2 ? 2.01 / 512 : 4.01 / 512;
        if (error > limit) {
            std::fprintf(stderr, "FAIL coefficient %f -> %04x error %f\n", f, got, error);
            ++failures;
            break;
        }
        if (error > worst) worst = error;
    }
    CHECK(worst <= 4.01 / 512);
    // Upstream fixed-point rounding check.
    for (int i = -30000; i <= 30000; ++i) {
        const float f = i / 7000.f;
        const long long expect = std::llround(static_cast<double>(f) * 65536.0);
        const long long got = static_cast<long long>(Colour::fix(bits(f), 16));
        CHECK(got - expect <= 1 && expect - got <= 1);
    }
    CHECK(Colour::fix(0x7f800000u, 16) == (1ll << 40));
    CHECK(Colour::fix(0xff800000u, 16) == -(1ll << 40));
    CHECK(Colour::fix(1u, 16) == 0);
    CHECK(Colour::fix(bits(1e-30f), 16) == 0);
    CHECK(Colour::cscCoeff(bits(1.0f)) == 0x7800u);
    CHECK(Colour::cscCoeff(bits(0.0f)) == 0u);
    CHECK(Colour::cscCoeff(bits(-0.0f)) == 0u);
    CHECK(Colour::cscOffset(bits(0.5f)) == 0x800u);
    CHECK(Colour::cscOffset(bits(-0.5f)) == 0x1800u);
    // Saturation of unit().
    CHECK(Colour::unit(bits(-3.0f), 16) == 0u);
    CHECK(Colour::unit(bits(9.0f), 16) == 65536u);
    CHECK(Colour::unit(bits(0.5f), 16) == 32768u);
}

static void testDifferentialLuts() {
    static uint32_t t[Colour::LutMax][3];
    const uint32_t sizes[] = { 2, 256, 512, 513, 1024, 1025 };
    for (uint32_t n : sizes) {
        for (uint32_t i = 0; i < n; ++i)
            for (int c = 0; c < 3; ++c)
                t[i][c] = bits(static_cast<float>(i) / (n - 1));
        for (uint32_t i = 0; i < 1024; ++i) {
            CHECK_EQ(Colour::lutAt(t, n, 0, i, 1024), xefb_lut_at(t, n, 0, i, 1024));
            CHECK_EQ(Colour::lutAt(t, n, 1, i, 1024), xefb_lut_at(t, n, 1, i, 1024));
            CHECK_EQ(Colour::lutAt(t, n, 2, i, 1024), xefb_lut_at(t, n, 2, i, 1024));
            // A linear ramp spread over the table yields the index in every channel.
            CHECK_EQ(Colour::lut10(t, n, i), (i << 20) | (i << 10) | i);
            CHECK_EQ(Colour::lut10(t, n, i), xefb_lut10(t, n, i));
        }
        for (uint32_t i = 0; i < 33; ++i) {
            const int got = static_cast<int>(Colour::lutAt(t, n, 1, i, 33));
            const int expect = static_cast<int>(i * 2048);
            CHECK(got - expect <= 1 && expect - got <= 1);
        }
        for (uint32_t i = 0; i < n; ++i)
            for (int c = 0; c < 3; ++c)
                t[i][c] = bits(1 - static_cast<float>(i) / (n - 1));
        for (uint32_t i = 0; i < 1024; ++i) {
            CHECK_EQ(Colour::lut10(t, n, i), xefb_lut10(t, n, i));
            const int got = static_cast<int>(Colour::lut10(t, n, i) & 1023u);
            const int expect = static_cast<int>(1023 - i);
            CHECK(got - expect <= 1 && expect - got <= 1);
        }
    }
    // Clamping: out-of-range table entries clamp to 0 and 1.0.
    for (int c = 0; c < 3; ++c) { t[0][c] = bits(-3.0f); t[1][c] = bits(9.0f); }
    CHECK_EQ(Colour::lut10(t, 2, 0), 0u);
    CHECK_EQ(Colour::lut10(t, 2, 1023), 0x3fffffffu);
    CHECK_EQ(Colour::lut10(t, 2, 0), xefb_lut10(t, 2, 0));
    // Degenerate table sizes fall back to entry 0 instead of dividing by zero.
    CHECK_EQ(Colour::lutAt(t, 0, 0, 10, 1024), 0u);
    CHECK_EQ(Colour::lutAt(t, 1, 0, 10, 1024), Colour::unit(t[0][0], 16));
    CHECK_EQ(Colour::lutAt(t, 2, 0, 10, 1), Colour::unit(t[0][0], 16));
    // LUT sizes are independently variable; width and index need not match.
    for (uint32_t i = 0; i < 7; ++i) {
        CHECK_EQ(Colour::lutAt(t, 2, 0, i, 7), xefb_lut_at(t, 2, 0, i, 7));
    }
}

static void testCscIdentityAndStageMeta() {
    uint32_t m[12] = { 0 };
    m[0] = m[5] = m[10] = bits(1.0f);
    m[1] = bits(-0.0f);
    CHECK(Colour::cscIdentity(m));
    CHECK(xefb_csc_identity(m));
    m[3] = bits(0.1f);
    CHECK(!Colour::cscIdentity(m));
    CHECK(!xefb_csc_identity(m));
    m[3] = 0;
    m[6] = bits(0.25f);
    CHECK(!Colour::cscIdentity(m));
    // Random-ish matrices: differential check of identity detection.
    for (int k = 0; k < 12; ++k) {
        uint32_t n[12] = { 0 };
        n[0] = n[5] = n[10] = bits(1.0f);
        n[k] = bits(0.5f);
        CHECK_EQ(Colour::cscIdentity(n) ? 1 : 0, xefb_csc_identity(n) ? 1 : 0);
    }
    // Offsets are part of the identity definition: any non-zero offset breaks identity,
    // matching the upstream helper.
    uint32_t off[12] = { 0 };
    off[0] = off[5] = off[10] = bits(1.0f);
    off[8] = bits(1.0f);
    CHECK_EQ(Colour::cscIdentity(off) ? 1 : 0, xefb_csc_identity(off) ? 1 : 0);
    CHECK(!Colour::cscIdentity(off));

    Colour::StageMeta s {};
    for (int i = 0; i < 12; i += 5) s.matrix[i] = bits(1.0f);
    CHECK(Colour::validateStageMeta(s) == Status::Ok); // all stages absent, identity matrix
    s.flags = Colour::ColPre | Colour::ColPost;
    CHECK(Colour::validateStageMeta(s) == Status::InvalidArgument); // sizes missing
    s.preN = 2; s.postN = 1025;
    CHECK(Colour::validateStageMeta(s) == Status::Ok);
    s.preN = 1; CHECK(Colour::validateStageMeta(s) == Status::InvalidArgument);
    s.preN = 1026; CHECK(Colour::validateStageMeta(s) == Status::InvalidArgument);
    s.preN = 1025; s.postN = 0; CHECK(Colour::validateStageMeta(s) == Status::InvalidArgument);
    s.postN = 1025; CHECK(Colour::validateStageMeta(s) == Status::Ok);
    s.flags |= 0x80000000u; CHECK(Colour::validateStageMeta(s) == Status::InvalidArgument);
    s.flags = Colour::ColCsc; s.preN = 0; s.postN = 0;
    CHECK(Colour::validateStageMeta(s) == Status::InvalidArgument); // matrix is identity
    s.matrix[1] = bits(0.3f);
    CHECK(Colour::validateStageMeta(s) == Status::Ok);
    s.flags = 0; s.matrix[1] = 0;
    s.preN = 0; s.postN = 4;
    CHECK(Colour::validateStageMeta(s) == Status::InvalidArgument); // size without flag
    CHECK_EQ(Colour::ColAllFlags, 7u);
    CHECK_EQ(Colour::bpcLevels(6), 64u);
    CHECK_EQ(Colour::bpcLevels(8), 256u);
    CHECK_EQ(Colour::bpcLevels(10), 1024u);
    CHECK_EQ(Colour::bpcLevels(0), 0u);
    CHECK_EQ(Colour::bpcLevels(16), 65536u);
    CHECK_EQ(Colour::bpcLevels(17), 0u);
}

int main() {
    testDifferentialFloats();
    testDifferentialLuts();
    testCscIdentityAndStageMeta();
    if (failures) {
        std::fprintf(stderr, "wexbridge_colour: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("wexbridge_colour: ok\n");
    return 0;
}
