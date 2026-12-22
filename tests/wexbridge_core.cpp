// Host contract test for WhateverXeBridge/Core: ABI header, capability derivation, client
// isolation, resource ownership/quotas, address window, engine arbitration, timeline fences,
// bounded submission validation, recovery and shutdown.
//
// Contract basis: WhateverXeBridge/Core/WexBridgeAbi.hpp and WexBridgeCore.hpp (ABI 1.0),
// derived from the audit in docs/bridge/ARCHITECTURE.md. The bridge is a cooperative state
// machine: WhateverXe remains the sole hardware owner and the bridge never maps MMIO,
// dereferences a user address or dispatches to hardware. The tests exercise the production
// header directly. Hardware dispatch, kernel locking and real GPU completion are outside
// this check; those are documented boundaries, not modeled results.

#include "../WhateverXeBridge/Core/WexBridgeCore.hpp"
#include "../WhateverXeBridge/Core/WexBridgeZeroCopy.hpp"
#include "../WhateverXeBridge/Core/WexBridgeMedia.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace WexBridge;

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); ++failures; } } while (0)

static DeviceInfo acerDevice() {
    DeviceInfo d {};
    d.vendorId = 0x8086;
    d.deviceId = 0x46A3;
    d.revision = 0x0C;
    d.subsystemVendor = 0x1025;
    d.subsystemId = 0x1616;
    d.family = FamilyAlderLakeP;
    d.display = DisplayXeLPD;
    d.gt = GtAdlpMobile;
    d.bar0Bytes = 16u * 1024 * 1024;
    return d;
}

static void testAbiHeader() {
    AbiHeader h = makeAbiHeader();
    CHECK(validateAbiHeader(h) == Status::Ok);
    CHECK_EQ(sizeof(AbiHeader), 20u);
    CHECK_EQ(AbiHeaderBytes, 16u);

    AbiHeader bad = h; bad.magic = 0x12345678u; CHECK(validateAbiHeader(bad) == Status::AbiMismatch);
    bad = h; bad.major = AbiMajor + 1; CHECK(validateAbiHeader(bad) == Status::AbiMismatch);
    bad = h; bad.major = AbiMajor - 1; CHECK(validateAbiHeader(bad) == Status::AbiMismatch);
    bad = h; bad.minor = AbiMinor + 1; CHECK(validateAbiHeader(bad) == Status::AbiMismatch);
    bad = h; bad.minor = 0; CHECK(validateAbiHeader(bad) == Status::Ok); // same minor is fine
    bad = h; bad.headerBytes = 8; CHECK(validateAbiHeader(bad) == Status::AbiMismatch);
    bad = h; bad.structBytes = 16; CHECK(validateAbiHeader(bad) == Status::AbiMismatch);
    bad = h; bad.reserved = 1; CHECK(validateAbiHeader(bad) == Status::AbiMismatch);
    bad = h; bad.flags = 1; CHECK(validateAbiHeader(bad) == Status::AbiMismatch);

    // Every status has a distinct readable name and the string table covers the enum.
    CHECK(std::strcmp(statusName(Status::Ok), "ok") == 0);
    CHECK(std::strcmp(statusName(static_cast<Status>(999)), "unknown") == 0);
    CHECK(std::strcmp(engineName(EngineRCS), "rcs") == 0);
    CHECK(std::strcmp(engineName(EngineVCS2), "vcs2") == 0);
    CHECK(std::strcmp(engineName(0x40u), "unknown") == 0);
    CHECK(std::strcmp(bridgeStateName(StateRecovering), "recovering") == 0);
}

static void testCapabilities() {
    DeviceCapabilities caps {};
    CHECK(deriveCapabilities(acerDevice(), caps));
    CHECK_EQ(caps.family, static_cast<uint32_t>(FamilyAlderLakeP));
    CHECK_EQ(caps.display, static_cast<uint32_t>(DisplayXeLPD));
    CHECK_EQ(caps.gt, static_cast<uint32_t>(GtAdlpMobile));
    CHECK_EQ(caps.engines, EngineAll);
    CHECK_EQ(caps.features, FeatureBase);
    CHECK((caps.features & FeatureNeverAdvertised) == 0u);
    CHECK((caps.features & FeatureHardwareSubmission) == 0u);
    CHECK((caps.features & FeatureXeGfxKernelCoexist) == 0u);
    CHECK((caps.decodeCodecs & CodecVP8) == 0u);   // not verified on Alder Lake-P
    CHECK((caps.encodeCodecs & CodecAV1) == 0u);
    CHECK((caps.decodeCodecs & (CodecH264 | CodecHEVC | CodecVP9 | CodecAV1)) ==
          (CodecH264 | CodecHEVC | CodecVP9 | CodecAV1));
    CHECK_EQ(caps.encodeCodecs, static_cast<uint64_t>(CodecH264 | CodecHEVC));
    CHECK_EQ(caps.surfaceAlignment, 64u);
    CHECK((caps.surfaceFormats & (1u << static_cast<uint32_t>(SurfaceFormat::NV12))) != 0u);
    CHECK((caps.surfaceFormats & (1u << static_cast<uint32_t>(SurfaceFormat::P010))) != 0u);

    // Invalid identities are refused, never guessed.
    DeviceInfo d = acerDevice(); d.vendorId = 0x1002; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.deviceId = 0xFFFF; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.deviceId = 0; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.revision = 256; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.family = FamilyUnknown; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.family = FamilyRocketLake; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.display = DisplayXeD; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.gt = GtAdlsSmall; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.family = FamilyAlderLakeN; d.gt = GtAdlnSmall; d.display = DisplayXeD; CHECK(!deriveCapabilities(d, caps));
    d = acerDevice(); d.family = FamilyAlderLakeN; d.gt = GtAdlnSmall; d.display = DisplayXeLPD; CHECK(deriveCapabilities(d, caps));
    d = acerDevice(); d.gt = GtUnknown; CHECK(!deriveCapabilities(d, caps));

    // Smaller Gen12 profiles advertise the reduced set, never VCS2/CCS.
    DeviceInfo adln = acerDevice();
    adln.family = FamilyAlderLakeN; adln.gt = GtAdlnSmall;
    CHECK(deriveCapabilities(adln, caps));
    CHECK_EQ(caps.engines, static_cast<uint32_t>(EngineRCS | EngineVCS | EngineBCS | EngineVECS));
    CHECK((caps.engines & EngineVCS2) == 0u);
    DeviceInfo adls = acerDevice();
    adls.family = FamilyAlderLakeS; adls.display = DisplayXeD; adls.gt = GtAdlsSmall;
    CHECK(deriveCapabilities(adls, caps));
    CHECK((caps.engines & EngineCCS) == 0u);
    DeviceInfo tgl = acerDevice();
    tgl.family = FamilyTigerLake; tgl.display = DisplayXeD; tgl.gt = GtTglGt2;
    CHECK(deriveCapabilities(tgl, caps));
    CHECK_EQ(caps.engines, EngineAll);
}

static void testInitAndNegotiation() {
    Bridge b {};
    DeviceInfo dev = acerDevice();
    CHECK(initBridge(b, dev, false) == Status::Inactive);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateDisabled));
    AbiHeader h = makeAbiHeader();
    Negotiated n {};
    CHECK(negotiateAbi(b, h, FeatureBase, EngineAll, &n) == Status::Inactive);
    CHECK(openClient(b, h, FeatureBase, EngineVCS, 0, 10, nullptr) == Status::InvalidArgument);
    uint32_t client = 0;
    CHECK(openClient(b, h, FeatureBase, EngineVCS, 0, 10, &client) == Status::Inactive);

    CHECK(initBridge(b, dev, true) == Status::Ok);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateActive));
    CHECK(negotiateAbi(b, h, FeatureBase, EngineAll, nullptr) == Status::InvalidArgument);
    CHECK(negotiateAbi(b, h, FeatureBase | FeatureHardwareSubmission | (1ull << 40), EngineAll | 0x80u, &n) == Status::Ok);
    CHECK_EQ(n.abiMajor, static_cast<uint32_t>(AbiMajor));
    CHECK_EQ(n.features, FeatureBase);            // unknown/hardware bits dropped
    CHECK_EQ(n.engines, EngineAll);               // unknown engine bit dropped
    AbiHeader bad = h; bad.major = 2;
    CHECK(negotiateAbi(b, bad, FeatureBase, EngineAll, &n) == Status::AbiMismatch);

    // Unsupported identity cannot activate even when enabled.
    Bridge badBridge {};
    DeviceInfo unsupported = acerDevice(); unsupported.deviceId = 0xFFFF;
    CHECK(initBridge(badBridge, unsupported, true) == Status::NotSupported);
    CHECK_EQ(badBridge.state, static_cast<uint32_t>(StateDisabled));
}

static void testClientsAndQuota() {
    Bridge b {};
    CHECK(initBridge(b, acerDevice(), true) == Status::Ok);
    const AbiHeader h = makeAbiHeader();
    uint32_t c[MaxClients + 1] = { 0 };
    for (uint32_t i = 0; i < MaxClients; ++i)
        CHECK(openClient(b, h, FeatureBase, EngineRCS | EngineVCS, 0, 1000 + i, &c[i]) == Status::Ok);
    CHECK(openClient(b, h, FeatureBase, EngineRCS, 0, 2000, &c[MaxClients]) == Status::QuotaExceeded);
    CHECK_EQ(b.activeClients, MaxClients);

    // Engines/features are masked to what the platform and request allow.
    uint32_t onlyRcs = 0;
    CHECK(closeClient(b, c[1]) == Status::Ok);
    CHECK(openClient(b, h, FeatureBase | (1ull << 50), EngineVCS, 4096, 3000, &onlyRcs) == Status::Ok);
    CHECK_EQ(clientFeatures(b, onlyRcs), static_cast<uint64_t>(FeatureBase));
    uint32_t none = 0;
    CHECK(closeClient(b, c[2]) == Status::Ok);
    CHECK(openClient(b, h, FeatureBase, 0x80u, 0, 3001, &none) == Status::UnsupportedEngine);
    CHECK(openClient(b, h, FeatureBase, 0, 0, 3001, &none) == Status::InvalidArgument);
    CHECK(openClient(b, h, FeatureBase, EngineRCS, MaxClientQuota + 1, 3001, &none) == Status::QuotaExceeded);
    AbiHeader bad = h; bad.flags = 3;
    CHECK(openClient(b, bad, FeatureBase, EngineRCS, 0, 3001, &none) == Status::AbiMismatch);

    // Stale handles survive slot reuse: closing and reopening advances the generation.
    const uint32_t old = c[0];
    CHECK(closeClient(b, old) == Status::Ok);
    uint32_t fresh = 0;
    CHECK(openClient(b, h, FeatureBase, EngineRCS, 0, 3002, &fresh) == Status::Ok);
    CHECK(old != fresh);
    CHECK(closeClient(b, old) == Status::StaleHandle);
    // One slot (c[2]) was closed and never reused, so the next open fills it; the one
    // after that finds the table full.
    uint32_t lastSlot = 0;
    CHECK(openClient(b, h, FeatureBase, EngineRCS, 0, 3003, &lastSlot) == Status::Ok);
    CHECK(openClient(b, h, FeatureBase, EngineRCS, 0, 3004, &fresh) == Status::QuotaExceeded);
    CHECK(closeClient(b, 0) == Status::InvalidArgument);
    CHECK(closeClient(b, 0x00000101u) == Status::StaleHandle);

    // Quota accounting and release.
    Bridge q {};
    CHECK(initBridge(q, acerDevice(), true) == Status::Ok);
    uint32_t cl = 0;
    CHECK(openClient(q, h, FeatureBase, EngineRCS | EngineVCS, 10000, 1, &cl) == Status::Ok);
    uint32_t r1 = 0, r2 = 0;
    CHECK(createBuffer(q, cl, 6000, 0, &r1) == Status::Ok);
    CHECK(createBuffer(q, cl, 5000, 0, &r2) == Status::QuotaExceeded);
    CHECK(createBuffer(q, cl, 4000, 0, &r2) == Status::Ok);
    uint64_t used = 0, quota = 0; uint32_t count = 0;
    CHECK(clientUsage(q, cl, &used, &quota, &count) == Status::Ok);
    CHECK_EQ(used, 10000ull); CHECK_EQ(quota, 10000ull); CHECK_EQ(count, 2u);
    CHECK(createBuffer(q, cl, 1, 0, &r2) == Status::QuotaExceeded);
    CHECK(releaseResource(q, cl, r1) == Status::Ok);
    CHECK(releaseResource(q, cl, r1) == Status::StaleHandle);
    CHECK(createBuffer(q, cl, 6000, 0, &r1) == Status::Ok);

    // Per-client resource count bound.
    Bridge cnt {};
    CHECK(initBridge(cnt, acerDevice(), true) == Status::Ok);
    uint32_t c2 = 0;
    CHECK(openClient(cnt, h, FeatureBase, EngineRCS, 0, 1, &c2) == Status::Ok);
    uint32_t handles[MaxResourcesPerClient + 1] = { 0 };
    for (uint32_t i = 0; i < MaxResourcesPerClient; ++i)
        CHECK(createBuffer(cnt, c2, 64, 0, &handles[i]) == Status::Ok);
    CHECK(createBuffer(cnt, c2, 64, 0, &handles[MaxResourcesPerClient]) == Status::QuotaExceeded);
}

static void testResourceValidation() {
    SurfaceDesc d {};
    d.format = static_cast<uint32_t>(SurfaceFormat::NV12);
    d.width = 320; d.height = 240;
    d.strideBytes = 320; d.planeStride[0] = 320; d.planeStride[1] = 320;
    d.planeOffset[0] = 0; d.planeOffset[1] = 76800;
    d.sizeBytes = 76800 + 320 * 120;
    d.tiling = TilingLinear;
    uint64_t required = 0; uint32_t planes = 0;
    CHECK(validateSurface(d, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::Ok);
    CHECK_EQ(required, 115200ull);
    CHECK_EQ(planes, 2u);

    SurfaceDesc t = d; t.sizeBytes = required - 1;
    CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::OutOfBounds);
    t = d; t.width = 321; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.height = 0; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::OutOfBounds);
    t = d; t.width = 8192; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::OutOfBounds);
    t = d; t.format = 99; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::UnsupportedFormat);
    t = d; t.format = static_cast<uint32_t>(SurfaceFormat::Unknown); CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::UnsupportedFormat);
    t = d; t.tiling = TilingY; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.tiling = TilingY; t.flags = SurfaceFlagIOSurfaceBacked;
    CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::Ok);
    t = d; t.tiling = 9; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.strideBytes = 300; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.strideBytes = 960; t.planeStride[0] = 960; t.planeOffset[1] = 64; // overlap/out-of-order
    CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.planeStride[0] = 128; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.planeStride[2] = 64; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.planeOffset[2] = 64; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.planeOffset[1] = 76801; CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);
    t = d; t.sizeBytes = UINT64_MAX; // no overflow in required bytes
    CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::Ok);
    CHECK_EQ(required, 115200ull);
    // Overflow guard: huge stride/plane must not wrap requiredBytes.
    t = d; t.width = 4096; t.height = 4096; t.strideBytes = 4096; t.planeStride[0] = 4096; t.planeStride[1] = 4096; t.planeOffset[1] = UINT64_MAX - 10;
    CHECK(validateSurface(t, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::InvalidArgument);

    // P010 layout (10-bit 4:2:0 in 16-bit container): 2 bytes per luma sample.
    SurfaceDesc p {};
    p.format = static_cast<uint32_t>(SurfaceFormat::P010);
    p.width = 320; p.height = 240;
    p.strideBytes = 640; p.planeStride[0] = 640; p.planeStride[1] = 640;
    p.planeOffset[1] = 153600; p.sizeBytes = 153600 + 640 * 120;
    CHECK(validateSurface(p, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::Ok);
    CHECK_EQ(required, 230400ull);
    // BGRA8 and RGB10A2 are single-plane packed formats.
    SurfaceDesc g {};
    g.format = static_cast<uint32_t>(SurfaceFormat::BGRA8);
    g.width = 64; g.height = 32; g.strideBytes = 256; g.planeStride[0] = 256; g.sizeBytes = 256 * 32;
    CHECK(validateSurface(g, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::Ok);
    CHECK_EQ(required, 8192ull); CHECK_EQ(planes, 1u);
    g.format = static_cast<uint32_t>(SurfaceFormat::RGB10A2);
    CHECK(validateSurface(g, MaxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::Ok);
}

static void testResourcesOwnershipAndWindow() {
    Bridge b {};
    CHECK(initBridge(b, acerDevice(), true) == Status::Ok);
    const AbiHeader h = makeAbiHeader();
    uint32_t c1 = 0, c2 = 0;
    CHECK(openClient(b, h, FeatureBase, EngineAll, 0, 1, &c1) == Status::Ok);
    CHECK(openClient(b, h, FeatureBase, EngineAll, 0, 1, &c2) == Status::Ok);

    ResourceRequest r {};
    r.structBytes = sizeof(ResourceRequest);
    r.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    r.sizeBytes = 4096;
    r.gpuAddress = AddressWindowBase + 0x10000;
    uint32_t buf = 0;
    CHECK(createResource(b, c1, r, &buf) == Status::Ok);
    CHECK(createResource(b, 0, r, nullptr) == Status::InvalidArgument);
    ResourceRequest bad = r; bad.structBytes = 8; uint32_t tmp = 0;
    CHECK(createResource(b, c1, bad, &tmp) == Status::AbiMismatch);
    bad = r; bad.flags = 1; CHECK(createResource(b, c1, bad, &tmp) == Status::InvalidArgument);
    bad = r; bad.reserved = 1; CHECK(createResource(b, c1, bad, &tmp) == Status::InvalidArgument);
    bad = r; bad.gpuAddress = 0; bad.sizeBytes = 0; CHECK(createResource(b, c1, bad, &tmp) == Status::InvalidArgument);
    bad = r; bad.gpuAddress = AddressWindowBase + 0x10000 + 2048; // overlaps the mapped buffer
    CHECK(createResource(b, c1, bad, &tmp) == Status::Overlap);
    bad = r; bad.gpuAddress = AddressWindowBase - 4096;
    CHECK(createResource(b, c1, bad, &tmp) == Status::OutOfBounds);
    bad = r; bad.gpuAddress = AddressWindowBase + AddressWindowSize - 4096;
    CHECK(createResource(b, c1, bad, &tmp) == Status::Ok);
    bad = r; bad.gpuAddress = AddressWindowBase + AddressWindowSize - 6144;
    CHECK(createResource(b, c1, bad, &tmp) == Status::Overlap);
    bad = r; bad.gpuAddress = AddressWindowBase + AddressWindowSize - 2048;
    CHECK(createResource(b, c1, bad, &tmp) == Status::OutOfBounds);

    // Surface format admission and validation.
    ResourceRequest s = r; s.gpuAddress = 0; s.kind = static_cast<uint32_t>(ResourceKind::Surface);
    s.format = static_cast<uint32_t>(SurfaceFormat::NV12); s.sizeBytes = 115200;
    CHECK(createResource(b, c1, s, &tmp) == Status::Ok);
    s.format = 0; CHECK(createResource(b, c1, s, &tmp) == Status::UnsupportedFormat);
    s.format = 42; CHECK(createResource(b, c1, s, &tmp) == Status::UnsupportedFormat);
    s.format = static_cast<uint32_t>(SurfaceFormat::NV12); s.sizeBytes = 0;
    CHECK(createResource(b, c1, s, &tmp) == Status::InvalidArgument);
    s.engines = EngineVCS; CHECK(createResource(b, c1, s, &tmp) == Status::InvalidArgument);
    s.engines = 0;

    // Context admission: only engines negotiated by that client.
    ResourceRequest ctx {}; ctx.structBytes = sizeof(ResourceRequest);
    ctx.kind = static_cast<uint32_t>(ResourceKind::Context);
    ctx.engines = EngineRCS | EngineVCS;
    uint32_t c1ctx = 0, c2ctx = 0;
    CHECK(createResource(b, c1, ctx, &c1ctx) == Status::Ok);
    CHECK(createResource(b, c2, ctx, &c2ctx) == Status::Ok);
    uint32_t limited = 0;
    CHECK(openClient(b, h, FeatureBase, EngineVCS, 0, 1, &limited) == Status::Ok);
    ctx.engines = EngineRCS;
    CHECK(createResource(b, limited, ctx, &tmp) == Status::UnsupportedEngine);
    ctx.engines = EngineVCS | 0x40u;
    CHECK(createResource(b, limited, ctx, &tmp) == Status::UnsupportedEngine);
    ctx.engines = 0; CHECK(createResource(b, limited, ctx, &tmp) == Status::InvalidArgument);
    ctx.engines = EngineVCS; ctx.sizeBytes = 64; CHECK(createResource(b, limited, ctx, &tmp) == Status::InvalidArgument);

    // Fence resource rejects stray fields.
    ResourceRequest f {}; f.structBytes = sizeof(ResourceRequest); f.kind = static_cast<uint32_t>(ResourceKind::Fence);
    uint32_t fence = 0;
    CHECK(createResource(b, c1, f, &fence) == Status::Ok);
    f.engines = EngineRCS; CHECK(createResource(b, c1, f, &tmp) == Status::InvalidArgument);
    f.engines = 0; f.gpuAddress = AddressWindowBase; CHECK(createResource(b, c1, f, &tmp) == Status::InvalidArgument);
    f.gpuAddress = 0; f.format = 1; CHECK(createResource(b, c1, f, &tmp) == Status::InvalidArgument);
    f.format = 0; f.kind = static_cast<uint32_t>(ResourceKind::MediaSession);
    CHECK(createResource(b, c1, f, &tmp) == Status::Ok);
    f.kind = 77; CHECK(createResource(b, c1, f, &tmp) == Status::InvalidArgument);

    // Ownership violations.
    CHECK(releaseResource(b, c2, buf) == Status::OwnershipViolation);
    CHECK(fenceSignal(b, c2, fence, 1) == Status::OwnershipViolation);
    CHECK(releaseResource(b, c1, buf) == Status::Ok);
    CHECK(releaseResource(b, c1, buf) == Status::StaleHandle);
    CHECK(releaseResource(b, c1, 0) == Status::InvalidArgument);

    // Closing a client releases all of its resources.
    CHECK(closeClient(b, c1) == Status::Ok);
    CHECK(releaseResource(b, c1, c1ctx) == Status::StaleHandle);
    CHECK(closeClient(b, c1) == Status::StaleHandle);
    CHECK_EQ(b.activeClients, 2u);

    // Not active states refuse resource creation.
    Bridge inactive {};
    CHECK(initBridge(inactive, acerDevice(), false) == Status::Inactive);
    ResourceRequest q {}; q.structBytes = sizeof(ResourceRequest); q.kind = static_cast<uint32_t>(ResourceKind::Buffer); q.sizeBytes = 64;
    CHECK(createResource(inactive, 0x0101u, q, &tmp) == Status::Inactive);
}

static void testFences() {
    Bridge b {};
    CHECK(initBridge(b, acerDevice(), true) == Status::Ok);
    const AbiHeader h = makeAbiHeader();
    uint32_t c1 = 0, c2 = 0, fence = 0, fence2 = 0;
    CHECK(openClient(b, h, FeatureBase, EngineAll, 0, 1, &c1) == Status::Ok);
    CHECK(openClient(b, h, FeatureBase, EngineAll, 0, 1, &c2) == Status::Ok);
    CHECK(createFence(b, c1, &fence) == Status::Ok);
    CHECK(createFence(b, c1, &fence2) == Status::Ok);
    uint64_t v = 0; bool err = true;
    CHECK(fenceQuery(b, c1, fence, &v, &err) == Status::Ok);
    CHECK_EQ(v, 0ull); CHECK(!err);
    CHECK(fenceSignal(b, c1, fence, 0) == Status::InvalidArgument);
    CHECK(fenceSignal(b, c1, fence, 5) == Status::Ok);
    CHECK(fenceSignal(b, c1, fence, 5) == Status::InvalidArgument); // must strictly increase
    CHECK(fenceSignal(b, c1, fence, 4) == Status::InvalidArgument);
    CHECK(fenceSignal(b, c1, fence, 9) == Status::Ok);
    CHECK(fenceQuery(b, c1, fence, &v, &err) == Status::Ok);
    CHECK_EQ(v, 9ull);
    // Waiting for an already reached value completes immediately; zero/timeout handling.
    CHECK(fenceWait(b, c1, fence, 9, 100, 1000) == Status::Ok);
    CHECK(fenceWait(b, c1, fence, 0, 100, 1000) == Status::InvalidArgument);
    CHECK(fenceWait(b, c1, fence, 10, 0, 1000) == Status::Timeout);
    CHECK(fenceWait(b, c1, fence, 10, 50, 1000) == Status::Pending);
    CHECK_EQ(b.stats.waitsRegistered, 1ull);
    CHECK(fenceSignal(b, c1, fence, 10) == Status::Ok);
    CHECK_EQ(b.stats.waitsSatisfied, 1ull);
    CHECK(tick(b, 100000) == Status::Ok);
    CHECK_EQ(b.stats.waitsTimedOut, 0ull);

    // Waiter timeout via tick, then late signal does not satisfy an expired waiter.
    CHECK(fenceWait(b, c1, fence, 11, 100, 2000) == Status::Pending);
    CHECK(fenceWait(b, c1, fence, 12, 50, 2000) == Status::Pending);
    CHECK(tick(b, 2060) == Status::Ok); // only the 50ns waiter expired at 2050
    CHECK_EQ(b.stats.waitsTimedOut, 1ull);
    CHECK(fenceWait(b, c1, fence, 12, 100, 3000) == Status::Pending);
    CHECK(fenceSignal(b, c1, fence, 12) == Status::Ok);
    CHECK_EQ(b.stats.waitsSatisfied, 3ull);

    // Waiters on a fence owned by another client are an ownership violation.
    CHECK(fenceWait(b, c2, fence, 13, 10, 3000) == Status::OwnershipViolation);
    CHECK(fenceSignal(b, c2, fence, 13) == Status::OwnershipViolation);
    CHECK(fenceQuery(b, c2, fence, &v, &err) == Status::OwnershipViolation);
    // Non-fence resource rejected by fence API.
    uint32_t buf = 0;
    CHECK(createBuffer(b, c1, 64, 0, &buf) == Status::Ok);
    CHECK(fenceSignal(b, c1, buf, 1) == Status::InvalidArgument);
    CHECK(fenceQuery(b, c1, buf, &v, &err) == Status::InvalidArgument);
    CHECK(fenceSignal(b, c1, fence2, 1) == Status::Ok);

    // Waiter capacity is bounded.
    Bridge w {};
    CHECK(initBridge(w, acerDevice(), true) == Status::Ok);
    uint32_t wc = 0, wf = 0;
    CHECK(openClient(w, h, FeatureBase, EngineAll, 0, 1, &wc) == Status::Ok);
    CHECK(createFence(w, wc, &wf) == Status::Ok);
    for (uint32_t i = 1; i <= MaxWaiters; ++i)
        CHECK(fenceWait(w, wc, wf, i, 1000000, 0) == Status::Pending);
    CHECK(fenceWait(w, wc, wf, MaxWaiters + 1u, 1000000, 0) == Status::QuotaExceeded);
    // Releasing a fence with live waiters is refused as busy.
    CHECK(releaseResource(w, wc, wf) == Status::Busy);
    CHECK(fenceSignal(w, wc, wf, MaxWaiters + 1u) == Status::Ok);
    CHECK_EQ(w.stats.waitsSatisfied, static_cast<uint64_t>(MaxWaiters));
    CHECK(releaseResource(w, wc, wf) == Status::Ok);
}

static uint32_t setupClient(Bridge &b, uint32_t engines, uint64_t t = 0) {
    uint32_t c = 0;
    CHECK(openClient(b, makeAbiHeader(), FeatureBase, engines, 0, t, &c) == Status::Ok);
    return c;
}

static void testSubmissionAndArbitration() {
    Bridge b {};
    CHECK(initBridge(b, acerDevice(), true) == Status::Ok);
    uint32_t c1 = setupClient(b, EngineAll, 1);
    uint32_t c2 = setupClient(b, EngineAll, 2);
    uint32_t ctx1 = 0, ctx2 = 0, fence1 = 0, fence2 = 0;
    CHECK(createContext(b, c1, EngineRCS | EngineVCS, &ctx1) == Status::Ok);
    CHECK(createContext(b, c2, EngineRCS, &ctx2) == Status::Ok);
    CHECK(createFence(b, c1, &fence1) == Status::Ok);
    CHECK(createFence(b, c2, &fence2) == Status::Ok);
    uint32_t src1 = 0, dst1 = 0, src2 = 0;
    uint64_t v = 0; bool err = false;
    CHECK(createBuffer(b, c1, 1u << 20, AddressWindowBase + 0x100000, &src1) == Status::Ok);
    CHECK(createBuffer(b, c1, 1u << 20, AddressWindowBase + 0x300000, &dst1) == Status::Ok);
    CHECK(createBuffer(b, c2, 1u << 20, AddressWindowBase + 0x500000, &src2) == Status::Ok);

    SubmitRequest q {};
    q.structBytes = sizeof(SubmitRequest);
    q.context = ctx1;
    q.engine = EngineRCS;
    q.srcResource = src1;
    q.dstResource = dst1;
    q.fence = fence1;
    q.fenceValue = 1;
    q.srcBytes = 4096;
    q.dstBytes = 4096;
    uint32_t job = 0;
    CHECK(submitJob(b, c1, q, 1000, nullptr) == Status::InvalidArgument);
    SubmitRequest bad = q; bad.structBytes = 4;
    CHECK(submitJob(b, c1, bad, 1000, &job) == Status::AbiMismatch);
    bad = q; bad.flags = 1; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);
    bad = q; bad.engine = 0; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);
    bad = q; bad.engine = EngineRCS | EngineVCS; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);
    bad = q; bad.engine = 1u << 6; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::UnsupportedEngine);
    bad = q; bad.context = ctx2; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OwnershipViolation);
    bad = q; bad.context = src1; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);
    bad = q; bad.srcResource = src2; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OwnershipViolation);
    bad = q; bad.srcResource = ctx1; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);
    bad = q; bad.srcBytes = 0; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OutOfBounds);
    bad = q; bad.srcBytes = MaxJobBytes + 1; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OutOfBounds);
    bad = q; bad.srcOffset = (1u << 20); CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OutOfBounds);
    bad = q; bad.srcOffset = UINT64_MAX - 10; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OutOfBounds);
    bad = q; bad.dstResource = 0; bad.dstOffset = 64; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);
    bad = q; bad.dstBytes = 0; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OutOfBounds);
    bad = q; bad.dstOffset = (1u << 20) - 64; bad.dstBytes = 128; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OutOfBounds);
    bad = q; bad.dstResource = src1; bad.dstOffset = 2048; bad.dstBytes = 4096; bad.srcOffset = 0; bad.srcBytes = 4096;
    CHECK(submitJob(b, c1, bad, 1000, &job) == Status::Overlap);
    bad = q; bad.fence = 0; bad.fenceValue = 5; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);
    bad = q; bad.fenceValue = 0; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);
    bad = q; bad.fence = fence2; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::OwnershipViolation);
    bad = q; bad.timeoutMs = MaxTimeoutMs + 1; CHECK(submitJob(b, c1, bad, 1000, &job) == Status::InvalidArgument);

    // A submission without a fence is valid and must leave fenceValue zero.
    {
        Bridge nf {};
        CHECK(initBridge(nf, acerDevice(), true) == Status::Ok);
        uint32_t nc = setupClient(nf, EngineAll, 1);
        uint32_t nctx = 0, nbuf = 0, nj = 0;
        CHECK(createContext(nf, nc, EngineRCS, &nctx) == Status::Ok);
        CHECK(createBuffer(nf, nc, 1u << 20, AddressWindowBase + 0x10000, &nbuf) == Status::Ok);
        SubmitRequest nr {}; nr.structBytes = sizeof(SubmitRequest); nr.context = nctx; nr.engine = EngineRCS;
        nr.srcResource = nbuf; nr.srcBytes = 64;
        CHECK(submitJob(nf, nc, nr, 10, &nj) == Status::Ok);
        JobDispatch nd {};
        CHECK(dispatchOne(nf, EngineRCS, 11, &nd) == Status::Ok);
        CHECK_EQ(nd.fenceValue, 0ull);
        CHECK_EQ(nd.dstResource, 0u);
        CHECK_EQ(nd.dstGpuAddress, 0ull);
        CHECK(completeJob(nf, nd.job, Status::Ok) == Status::Ok);
    }

    // Valid submission with fence; duplicate fence value is refused.
    CHECK(submitJob(b, c1, q, 1000, &job) == Status::Ok);
    SubmitRequest dup = q;
    CHECK(submitJob(b, c1, dup, 1000, &job) == Status::InvalidArgument);
    dup.fenceValue = 2;
    uint32_t job2 = 0;
    CHECK(submitJob(b, c1, dup, 1001, &job2) == Status::Ok);

    // Queue-depth bound per engine.
    Bridge depth {};
    CHECK(initBridge(depth, acerDevice(), true) == Status::Ok);
    uint32_t dc = setupClient(depth, EngineAll, 1);
    uint32_t dctx = 0, dbuf = 0;
    CHECK(createContext(depth, dc, EngineRCS, &dctx) == Status::Ok);
    CHECK(createBuffer(depth, dc, 1u << 20, AddressWindowBase + 0x10000, &dbuf) == Status::Ok);
    SubmitRequest dq {};
    dq.structBytes = sizeof(SubmitRequest); dq.context = dctx; dq.engine = EngineRCS; dq.srcResource = dbuf; dq.srcBytes = 64;
    for (uint32_t i = 0; i < MaxQueuePerEngine; ++i) {
        uint32_t j = 0;
        CHECK(submitJob(depth, dc, dq, 10 + i, &j) == Status::Ok);
    }
    uint32_t extra = 0;
    CHECK(submitJob(depth, dc, dq, 50, &extra) == Status::Busy);
    // The per-engine queue bound counts waiting jobs; dispatching moves one job to the
    // running slot and frees exactly one queue position.
    JobDispatch d {};
    CHECK(dispatchOne(depth, EngineRCS, 100, &d) == Status::Ok);
    CHECK(dispatchOne(depth, EngineRCS, 101, &d) == Status::Busy);
    CHECK(dispatchOne(depth, EngineVCS, 101, &d) == Status::NotFound);
    CHECK(dispatchOne(depth, 0, 101, &d) == Status::InvalidArgument);
    CHECK(dispatchOne(depth, 0x40u, 101, &d) == Status::UnsupportedEngine);
    CHECK(submitJob(depth, dc, dq, 60, &extra) == Status::Ok);
    CHECK(submitJob(depth, dc, dq, 61, &extra) == Status::Busy);
    CHECK(completeJob(depth, d.job, Status::Ok) == Status::Ok);
    CHECK(submitJob(depth, dc, dq, 62, &extra) == Status::Busy);
    JobDispatch dRun {};
    CHECK(dispatchOne(depth, EngineRCS, 102, &dRun) == Status::Ok);
    CHECK(submitJob(depth, dc, dq, 63, &extra) == Status::Ok);

    // Round-robin across two clients on RCS with per-client FIFO order.
    Bridge rr {};
    CHECK(initBridge(rr, acerDevice(), true) == Status::Ok);
    uint32_t a = setupClient(rr, EngineAll, 1);
    uint32_t bcl = setupClient(rr, EngineAll, 1);
    uint32_t actx = 0, bctx = 0, abuf = 0, bbuf = 0;
    CHECK(createContext(rr, a, EngineRCS, &actx) == Status::Ok);
    CHECK(createContext(rr, bcl, EngineRCS, &bctx) == Status::Ok);
    CHECK(createBuffer(rr, a, 1u << 20, AddressWindowBase + 0x10000, &abuf) == Status::Ok);
    CHECK(createBuffer(rr, bcl, 1u << 20, AddressWindowBase + 0x300000, &bbuf) == Status::Ok);
    SubmitRequest ra {}; ra.structBytes = sizeof(SubmitRequest); ra.context = actx; ra.engine = EngineRCS; ra.srcResource = abuf; ra.srcBytes = 128;
    SubmitRequest rb = ra; rb.context = bctx; rb.srcResource = bbuf;
    uint32_t ja1 = 0, ja2 = 0, jb1 = 0, jb2 = 0;
    CHECK(submitJob(rr, a, ra, 10, &ja1) == Status::Ok);
    CHECK(submitJob(rr, a, ra, 11, &ja2) == Status::Ok);
    CHECK(submitJob(rr, bcl, rb, 12, &jb1) == Status::Ok);
    CHECK(submitJob(rr, bcl, rb, 13, &jb2) == Status::Ok);
    JobDispatch d1 {}, d2 {}, d3 {}, d4 {};
    CHECK(dispatchOne(rr, EngineRCS, 100, &d1) == Status::Ok);
    CHECK_EQ(d1.client, a);
    CHECK(completeJob(rr, d1.job, Status::Ok) == Status::Ok);
    CHECK(dispatchOne(rr, EngineRCS, 101, &d2) == Status::Ok);
    CHECK_EQ(d2.client, bcl); // second client served before first client's second job
    CHECK(completeJob(rr, d2.job, Status::Ok) == Status::Ok);
    CHECK(dispatchOne(rr, EngineRCS, 102, &d3) == Status::Ok);
    CHECK_EQ(d3.client, a);
    CHECK(dispatchOne(rr, EngineVCS, 102, &d4) == Status::NotFound);
    CHECK(completeJob(rr, d3.job, Status::Ok) == Status::Ok);
    CHECK(dispatchOne(rr, EngineRCS, 103, &d4) == Status::Ok);
    CHECK_EQ(d4.client, bcl);
    CHECK(completeJob(rr, d4.job, Status::Ok) == Status::Ok);
    CHECK_EQ(rr.stats.jobsCompleted, 4ull);

    // Dispatch payload carries validated addresses and deadline; completion signals the fence.
    JobDispatch first {};
    CHECK(fenceQuery(b, c1, fence1, &v, &err) == Status::Ok);
    CHECK_EQ(v, 0ull);
    CHECK(fenceWait(b, c1, fence1, 1, 1000, 2000) == Status::Pending);
    CHECK(dispatchOne(b, EngineRCS, 2000, &first) == Status::Ok);
    CHECK_EQ(first.client, c1);
    CHECK_EQ(first.engine, static_cast<uint32_t>(EngineRCS));
    CHECK_EQ(first.srcResource, src1);
    CHECK_EQ(first.dstResource, dst1);
    CHECK_EQ(first.srcGpuAddress, AddressWindowBase + 0x100000);
    CHECK_EQ(first.dstGpuAddress, AddressWindowBase + 0x300000);
    CHECK_EQ(first.fenceValue, 1ull);
    CHECK_EQ(first.deadlineNs, 2000ull + uint64_t(DefaultTimeoutMs) * 1000000ull);
    // jobHandle in dispatch is a job handle, completeJob accepts it.
    CHECK(fenceQuery(b, c1, fence1, &v, &err) == Status::Ok);
    CHECK_EQ(v, 0ull);
    CHECK(completeJob(b, first.job, Status::Ok) == Status::Ok);
    CHECK(fenceQuery(b, c1, fence1, &v, &err) == Status::Ok);
    CHECK_EQ(v, 1ull);
    CHECK_EQ(b.stats.waitsSatisfied, 1ull);
    CHECK(completeJob(b, first.job, Status::Ok) == Status::StaleHandle);

    // Cancel: queued job cancels and marks its fence broken; running job cannot be cancelled.
    JobDispatch next {};
    CHECK(dispatchOne(b, EngineRCS, 3000, &next) == Status::Ok);
    CHECK(cancelJob(b, c1, next.job) == Status::Busy);
    uint32_t queued = 0;
    SubmitRequest q3 = q; q3.fence = 0; q3.fenceValue = 0; q3.timeoutMs = 50;
    CHECK(submitJob(b, c1, q3, 3001, &queued) == Status::Ok);
    CHECK(cancelJob(b, c1, queued) == Status::Ok);
    CHECK(cancelJob(b, c1, queued) == Status::StaleHandle);
    CHECK(cancelJob(b, c1, next.job) == Status::Busy);
    CHECK(completeJob(b, next.job, Status::Ok) == Status::Ok);
    CHECK_EQ(b.stats.jobsCancelled, 1ull);

    // Failed job sets its fence error and cancels waiters.
    uint32_t jfail = 0;
    SubmitRequest qf = q; qf.fence = fence1; qf.fenceValue = 2; qf.engine = EngineRCS; qf.context = ctx1;
    // fenceSubmittedValue is still 2 from the earlier cancelled? fence1 submitted values: 1 and 2
    CHECK(submitJob(b, c1, qf, 4000, &jfail) == Status::InvalidArgument);
    qf.fenceValue = 5;
    CHECK(submitJob(b, c1, qf, 4000, &jfail) == Status::Ok);
    JobDispatch jf {};
    CHECK(dispatchOne(b, EngineRCS, 4001, &jf) == Status::Ok);
    CHECK(fenceWait(b, c1, fence1, 5, 1000, 4002) == Status::Pending);
    CHECK(completeJob(b, jf.job, Status::InvalidArgument) == Status::Ok);
    CHECK(fenceQuery(b, c1, fence1, &v, &err) == Status::Ok);
    CHECK(err);
    CHECK(fenceSignal(b, c1, fence1, 6) == Status::RecoveryRequired);
    CHECK(fenceWait(b, c1, fence1, 6, 10, 5000) == Status::RecoveryRequired);
    CHECK_EQ(b.stats.jobsFailed, 1ull);
    CHECK_EQ(b.stats.waitsCancelled, 1ull);
    // Submitting against a broken fence is refused until recovery.
    SubmitRequest qb = q; qb.fence = fence1; qb.fenceValue = 7;
    uint32_t jb = 0;
    CHECK(submitJob(b, c1, qb, 5000, &jb) == Status::RecoveryRequired);
    // Releasing a referenced resource is Busy.
    uint32_t busyJob = 0;
    CHECK(submitJob(b, c2, [&] {
        SubmitRequest r {}; r.structBytes = sizeof(SubmitRequest); r.context = ctx2; r.engine = EngineRCS;
        r.srcResource = src2; r.srcBytes = 64; return r; }(), 5000, &busyJob) == Status::Ok);
    CHECK(releaseResource(b, c2, src2) == Status::Busy);
}

static void testRecoveryAndShutdown() {
    Bridge b {};
    CHECK(initBridge(b, acerDevice(), true) == Status::Ok);
    uint32_t c = setupClient(b, EngineAll, 1);
    uint32_t ctx = 0, buf = 0, fence = 0;
    CHECK(createContext(b, c, EngineRCS | EngineVCS, &ctx) == Status::Ok);
    CHECK(createBuffer(b, c, 1u << 20, AddressWindowBase + 0x10000, &buf) == Status::Ok);
    CHECK(createFence(b, c, &fence) == Status::Ok);
    SubmitRequest q {};
    q.structBytes = sizeof(SubmitRequest); q.context = ctx; q.engine = EngineRCS; q.srcResource = buf;
    q.srcBytes = 64; q.fence = fence; q.fenceValue = 1; q.timeoutMs = 100;
    uint32_t j1 = 0, j2 = 0, j3 = 0;
    CHECK(submitJob(b, c, q, 1000, &j1) == Status::Ok);
    SubmitRequest q2 = q; q2.fence = 0; q2.fenceValue = 0; q2.engine = EngineVCS; q2.timeoutMs = 100;
    CHECK(submitJob(b, c, q2, 1001, &j2) == Status::Ok);
    q2.fence = fence; q2.fenceValue = 2;
    // fenceSubmittedValue = 1; value 2 is allowed, but let's queue a second RCS job instead.
    SubmitRequest q3 = q; q3.engine = EngineRCS; q3.fence = 0; q3.fenceValue = 0;
    CHECK(submitJob(b, c, q3, 1002, &j3) == Status::Ok);
    (void)j2;
    JobDispatch d {};
    CHECK(dispatchOne(b, EngineRCS, 1100, &d) == Status::Ok);
    // Before the deadline nothing times out.
    CHECK(tick(b, 1100 + 100ull * 1000000ull - 1) == Status::Ok);
    CHECK_EQ(b.stats.jobsTimedOut, 0ull);
    // First timeout: job and fence are failed, but the bridge stays active.
    CHECK(tick(b, 1100 + 100ull * 1000000ull) == Status::Ok);
    CHECK_EQ(b.stats.jobsTimedOut, 1ull);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateActive));
    uint64_t v = 0; bool err = false;
    CHECK(fenceQuery(b, c, fence, &v, &err) == Status::Ok);
    CHECK(err);
    // The queued job on the same engine can still dispatch.
    JobDispatch d2 {};
    CHECK(dispatchOne(b, EngineRCS, 1100 + 100ull * 1000000ull + 10, &d2) == Status::Ok);
    q2.engine = EngineRCS;
    uint32_t jtimeout = 0;
    SubmitRequest qt = q3; qt.timeoutMs = 10; qt.fence = 0; qt.fenceValue = 0;
    CHECK(submitJob(b, c, qt, 0, &jtimeout) == Status::Ok); // queued behind d2
    // Second consecutive timeout triggers recovery.
    CHECK(tick(b, 1100 + 100ull * 1000000ull + 10 + 100ull * 1000000ull) == Status::Ok);
    CHECK_EQ(b.stats.jobsTimedOut, 2ull);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateRecovering));
    // While recovering every operation is refused and queued work was cancelled/failed.
    uint32_t tmp = 0;
    CHECK(createBuffer(b, c, 64, 0, &tmp) == Status::RecoveryRequired);
    CHECK(dispatchOne(b, EngineRCS, 1, &d2) == Status::RecoveryRequired);
    CHECK(openClient(b, makeAbiHeader(), FeatureBase, EngineRCS, 0, 1, &tmp) == Status::RecoveryRequired);
    CHECK(negotiateAbi(b, makeAbiHeader(), FeatureBase, EngineRCS, nullptr) == Status::InvalidArgument);
    Negotiated n {};
    CHECK(negotiateAbi(b, makeAbiHeader(), FeatureBase, EngineRCS, &n) == Status::RecoveryRequired);
    CHECK(finishRecovery(b, true) == Status::Ok);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateActive));
    CHECK_EQ(b.recoveryEpoch, 1u);
    CHECK_EQ(b.stats.recoveries, 1ull);
    CHECK(finishRecovery(b, true) == Status::InvalidArgument); // not recovering anymore

    // DeviceLost result also enters recovery, and a failed finish latches Failed.
    CHECK(fenceSignal(b, c, fence, 0) == Status::RecoveryRequired);
    uint32_t buf2 = 0, ctx2 = 0;
    CHECK(createBuffer(b, c, 4096, 0, &buf2) == Status::Ok);
    CHECK(createFence(b, c, &ctx2) == Status::Ok); // new fence
    SubmitRequest qd {}; qd.structBytes = sizeof(SubmitRequest); qd.context = ctx; qd.engine = EngineVCS;
    qd.srcResource = buf; qd.srcBytes = 64; qd.fence = ctx2; qd.fenceValue = 1;
    uint32_t jd = 0;
    CHECK(submitJob(b, c, qd, 0, &jd) == Status::Ok);
    JobDispatch dd {};
    CHECK(dispatchOne(b, EngineVCS, 10, &dd) == Status::Ok);
    CHECK(completeJob(b, dd.job, Status::DeviceLost) == Status::Ok);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateRecovering));
    CHECK(finishRecovery(b, false) == Status::Ok);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateFailed));
    CHECK_EQ(b.stats.recoveryAborts, 1ull);
    CHECK(createBuffer(b, c, 64, 0, &tmp) == Status::DeviceLost);
    CHECK(dispatchOne(b, EngineRCS, 20, &d2) == Status::DeviceLost);
    CHECK(closeClient(b, c) == Status::Ok); // closing still releases owned resources
    CHECK(shutdownBridge(b) == Status::Ok);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateDisabled));
    CHECK_EQ(b.activeClients, 0u);
    CHECK(initBridge(b, acerDevice(), true) == Status::Ok);
    CHECK_EQ(b.state, static_cast<uint32_t>(StateActive));
}

static void testZeroCopy() {
    SurfaceDesc s {};
    s.format = static_cast<uint32_t>(SurfaceFormat::NV12);
    s.width = 320; s.height = 240; s.strideBytes = 320;
    s.planeStride[0] = 320; s.planeStride[1] = 320;
    s.planeOffset[1] = 76800; s.sizeBytes = 115200; s.tiling = TilingLinear;
    ZeroCopyPlan p = planZeroCopy(s, s, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::Direct);
    CHECK(p.status == Status::Ok);
    CHECK_EQ(p.srcRequiredBytes, 115200ull);

    SurfaceDesc t = s; t.strideBytes = 960; t.planeStride[0] = 960; t.planeStride[1] = 320; t.planeOffset[1] = 76800 * 3; t.sizeBytes = 115200 * 3;
    p = planZeroCopy(s, t, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::BlitRequired);
    CHECK(p.status == Status::NotSupported);

    t = s; t.tiling = TilingY; t.flags = SurfaceFlagIOSurfaceBacked;
    p = planZeroCopy(s, t, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::BlitRequired);

    t = s; t.format = static_cast<uint32_t>(SurfaceFormat::BGRA8); t.sizeBytes = 320 * 4 * 240; t.strideBytes = 1280; t.planeStride[0] = 1280; t.planeStride[1] = 0; t.planeOffset[1] = 0;
    p = planZeroCopy(s, t, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::ConversionRequired);

    t = s; t.width = 640; t.height = 480; t.strideBytes = 640; t.planeStride[0] = 640; t.planeStride[1] = 640; t.planeOffset[1] = 640 * 480; t.sizeBytes = 640 * 480 * 3 / 2;
    p = planZeroCopy(s, t, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::ConversionRequired);

    t = s; t.flags = SurfaceFlagProtected;
    p = planZeroCopy(s, t, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::Rejected);
    CHECK(p.status == Status::NotSupported);
    p = planZeroCopy(t, s, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::Rejected);

    t = s; t.flags = SurfaceFlagExternal;
    p = planZeroCopy(s, t, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::Rejected);
    CHECK(p.status == Status::InvalidArgument);
    t.flags = SurfaceFlagExternal | SurfaceFlagIOSurfaceBacked;
    p = planZeroCopy(s, t, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::Direct);

    t = s; t.width = 321;
    p = planZeroCopy(s, t, MaxSurfaceDimension, MaxSurfaceBytes);
    CHECK(p.verdict == ZeroCopyVerdict::Rejected);
    CHECK(p.status == Status::InvalidArgument);
    p = planZeroCopy(s, t, MaxSurfaceDimension, 1024);
    CHECK(p.verdict == ZeroCopyVerdict::Rejected);
    CHECK(p.status == Status::Overflow);

    CHECK(std::strcmp(zeroCopyVerdictName(ZeroCopyVerdict::Direct), "direct") == 0);
    CHECK(std::strcmp(zeroCopyVerdictName(ZeroCopyVerdict::BlitRequired), "blit-required") == 0);
    CHECK(std::strcmp(zeroCopyVerdictName(ZeroCopyVerdict::ConversionRequired), "conversion-required") == 0);
    CHECK(std::strcmp(zeroCopyVerdictName(ZeroCopyVerdict::Rejected), "rejected") == 0);
}

static void testMediaPlanner() {
    DeviceCapabilities caps {};
    CHECK(deriveCapabilities(acerDevice(), caps));
    MediaStreamInfo h264 {};
    h264.codec = Codec::H264; h264.width = 320; h264.height = 240; h264.bitDepth = 8; h264.chromaFormat = 1;
    MediaPlan plan = planMediaSession(caps, FeatureBase, EngineAll, h264, MediaDirection::Decode);
    CHECK(plan.admitted);
    CHECK(plan.deny == MediaDeny::None);
    CHECK_EQ(plan.surfaceFormat, static_cast<uint32_t>(SurfaceFormat::NV12));
    CHECK_EQ(plan.engine, static_cast<uint32_t>(EngineVCS));
    CHECK_EQ(plan.yStride, 320u);
    CHECK_EQ(plan.uvOffset, 76800ull);
    CHECK_EQ(plan.frameBytes, 115200ull);
    CHECK_EQ(plan.poolBytes, 115200ull * 4u);
    uint64_t required = 0; uint32_t planes = 0;
    SurfaceDesc desc = planSurfaceDesc(plan);
    CHECK(validateSurface(desc, caps.maxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::Ok);
    CHECK_EQ(required, plan.frameBytes);
    CHECK_EQ(planes, 2u);

    // 10-bit HEVC -> P010; encode uses VECS.
    MediaStreamInfo hevc {};
    hevc.codec = Codec::HEVC; hevc.width = 320; hevc.height = 240; hevc.bitDepth = 10; hevc.chromaFormat = 1;
    plan = planMediaSession(caps, FeatureBase, EngineAll, hevc, MediaDirection::Decode);
    CHECK(plan.admitted);
    CHECK_EQ(plan.surfaceFormat, static_cast<uint32_t>(SurfaceFormat::P010));
    CHECK_EQ(plan.yStride, 640u);
    CHECK_EQ(plan.uvOffset, 153600ull);
    CHECK_EQ(plan.frameBytes, 230400ull);
    desc = planSurfaceDesc(plan);
    CHECK(validateSurface(desc, caps.maxSurfaceDimension, MaxSurfaceBytes, &required, &planes) == Status::Ok);
    CHECK_EQ(required, plan.frameBytes);
    plan = planMediaSession(caps, FeatureBase, EngineAll, hevc, MediaDirection::Encode, 8);
    CHECK(plan.admitted);
    CHECK_EQ(plan.engine, static_cast<uint32_t>(EngineVECS));
    CHECK_EQ(plan.engines, static_cast<uint32_t>(EngineVECS));
    CHECK_EQ(plan.poolBytes, 230400ull * 8u);

    // VP9 and AV1 decode admitted on ADL-P.
    MediaStreamInfo vp9 {}; vp9.codec = Codec::VP9; vp9.width = 1920; vp9.height = 1080; vp9.bitDepth = 8; vp9.chromaFormat = 1;
    plan = planMediaSession(caps, FeatureBase, EngineAll, vp9, MediaDirection::Decode, 4, 32ull * 1024 * 1024);
    CHECK(plan.admitted);
    CHECK_EQ(plan.yStride, 1920u);
    CHECK_EQ(plan.frameBytes, 1920ull * 1080 + 1920ull * 540);
    MediaStreamInfo av1 = vp9; av1.codec = Codec::AV1;
    plan = planMediaSession(caps, FeatureBase, EngineAll, av1, MediaDirection::Decode, 4, 32ull * 1024 * 1024);
    CHECK(plan.admitted);

    // Unaligned widths round stride up to 64.
    MediaStreamInfo odd = h264; odd.width = 322; odd.height = 242;
    plan = planMediaSession(caps, FeatureBase, EngineAll, odd, MediaDirection::Decode);
    CHECK(plan.admitted);
    CHECK_EQ(plan.yStride, 384u); // 322 rounded up to 64
    CHECK_EQ(plan.frameBytes, 384ull * 242 + 384ull * 121);

    // Denials.
    MediaStreamInfo vp8 = h264; vp8.codec = Codec::VP8;
    plan = planMediaSession(caps, FeatureBase, EngineAll, vp8, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::UnsupportedCodec);
    MediaStreamInfo unk = h264; unk.codec = Codec::Unknown;
    plan = planMediaSession(caps, FeatureBase, EngineAll, unk, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::UnknownCodec);
    plan = planMediaSession(caps, 0, EngineAll, h264, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::FeatureNotNegotiated);
    plan = planMediaSession(caps, FeatureBase, EngineAll, unk, MediaDirection::Encode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::UnknownCodec);
    plan = planMediaSession(caps, FeatureBase, EngineAll, vp8, MediaDirection::Encode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::UnsupportedCodec);
    MediaStreamInfo av1e = h264; av1e.codec = Codec::AV1;
    plan = planMediaSession(caps, FeatureBase, EngineAll, av1e, MediaDirection::Encode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::UnsupportedEncode);
    MediaStreamInfo vp9e = h264; vp9e.codec = Codec::VP9;
    plan = planMediaSession(caps, FeatureBase, EngineAll, vp9e, MediaDirection::Encode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::UnsupportedEncode);
    MediaStreamInfo bad = h264; bad.width = 0;
    plan = planMediaSession(caps, FeatureBase, EngineAll, bad, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::InvalidDimensions);
    bad = h264; bad.width = 321;
    plan = planMediaSession(caps, FeatureBase, EngineAll, bad, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::InvalidDimensions);
    bad = h264; bad.height = 8192;
    plan = planMediaSession(caps, FeatureBase, EngineAll, bad, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::Oversize);
    bad = h264; bad.bitDepth = 12;
    plan = planMediaSession(caps, FeatureBase, EngineAll, bad, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::UnsupportedBitDepth);
    bad = h264; bad.chromaFormat = 2;
    plan = planMediaSession(caps, FeatureBase, EngineAll, bad, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::UnsupportedChroma);
    // Encode on a client that only negotiated VCS: VECS is unavailable.
    plan = planMediaSession(caps, FeatureBase, EngineVCS, hevc, MediaDirection::Encode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::EngineUnavailable);
    // Decode on a client that only negotiated VECS: VCS/VCS2 unavailable.
    plan = planMediaSession(caps, FeatureBase, EngineVECS, h264, MediaDirection::Decode);
    CHECK(!plan.admitted && plan.deny == MediaDeny::EngineUnavailable);
    // Quota too small for the pool.
    plan = planMediaSession(caps, FeatureBase, EngineAll, hevc, MediaDirection::Decode, 4, 230400ull * 4 - 1);
    CHECK(!plan.admitted && plan.deny == MediaDeny::QuotaExceeded);
    plan = planMediaSession(caps, FeatureBase, EngineAll, hevc, MediaDirection::Decode, 4, 230400ull * 4);
    CHECK(plan.admitted);
    // VCS2 fallback when VCS is not negotiated.
    plan = planMediaSession(caps, FeatureBase, EngineVCS2, h264, MediaDirection::Decode);
    CHECK(plan.admitted);
    CHECK_EQ(plan.engine, static_cast<uint32_t>(EngineVCS2));
    // Reduced profile (ADL-N) has no VCS2; decode still works through VCS.
    DeviceCapabilities small {};
    DeviceInfo adln = acerDevice(); adln.family = FamilyAlderLakeN; adln.gt = GtAdlnSmall;
    CHECK(deriveCapabilities(adln, small));
    plan = planMediaSession(small, FeatureBase, EngineAll, h264, MediaDirection::Decode);
    CHECK(plan.admitted);
    CHECK_EQ(plan.engine, static_cast<uint32_t>(EngineVCS));
    // zero surfaces is refused.
    plan = planMediaSession(caps, FeatureBase, EngineAll, h264, MediaDirection::Decode, 0);
    CHECK(!plan.admitted);
    CHECK(std::strcmp(mediaDenyName(MediaDeny::UnsupportedEncode), "unsupported-encode") == 0);
    CHECK(std::strcmp(mediaDenyName(MediaDeny::None), "admitted") == 0);
    CHECK(std::strcmp(codecName(Codec::HEVC), "hevc") == 0);
    CHECK(std::strcmp(codecName(Codec::Unknown), "unknown") == 0);
}

int main() {
    testAbiHeader();
    testCapabilities();
    testInitAndNegotiation();
    testClientsAndQuota();
    testResourceValidation();
    testResourcesOwnershipAndWindow();
    testFences();
    testSubmissionAndArbitration();
    testRecoveryAndShutdown();
    testZeroCopy();
    testMediaPlanner();
    if (failures) {
        std::fprintf(stderr, "wexbridge_core: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("wexbridge_core: ok\n");
    return 0;
}
