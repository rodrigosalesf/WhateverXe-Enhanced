// wexbridge.cpp - host-side self-test and deterministic simulator for WhateverXeBridge.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// This tool runs only CPU code: the freestanding bridge state machine (Core), the colour
// port (Display), the vendored bitstream inspectors (Media) and the audit table
// (XeGfxAdapter). It never opens a device node, maps memory or touches the GPU. Output is
// deterministic JSON so it can be committed as an evidence artifact.
//
// Subcommands:
//   selftest        run bounded built-in checks, print JSON summary, exit non-zero on failure
//   simulate        print a deterministic arbitration / fence / recovery trace
//   capabilities    print the bridge's capability contract for a PCI profile
//   e2e             run the owner-service loopback proof (submit -> fence -> readback)
//   version         print the bridge identity and ABI version

#include "../Core/WexBridgeCore.hpp"
#include "../Core/WexBridgeZeroCopy.hpp"
#include "../Core/WexBridgeMedia.hpp"
#include "../Core/WexBridgeOwnerService.hpp"
#include "../Display/WexBridgeColour.hpp"
#include "../XeGfxAdapter/WexBridgeXeGfxAdapter.hpp"
#include "../Media/WexBridgeMediaParsers.hpp"
#include "../Media/Fixtures/WexBridgeBitstreamFixtures.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace WB = WexBridge;
namespace F = WexBridgeFixtures;

static int gChecks = 0;
static int gFailures = 0;

#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailures; \
    std::fprintf(stderr, "check failed at line %d: %s\n", __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++gChecks; auto _a = (a); auto _b = (b); if (!(_a == _b)) { ++gFailures; \
    std::fprintf(stderr, "check failed at line %d: %s == %s\n", __LINE__, #a, #b); } } while (0)

static WB::DeviceInfo acerDevice() {
    WB::DeviceInfo d {};
    d.vendorId = 0x8086;
    d.deviceId = 0x46A3;
    d.revision = 0x0C;
    d.subsystemVendor = 0x1025;
    d.subsystemId = 0x1616;
    d.family = WB::FamilyAlderLakeP;
    d.display = WB::DisplayXeLPD;
    d.gt = WB::GtAdlpMobile;
    d.bar0Bytes = 16u * 1024 * 1024;
    return d;
}

static const char *codecNameForBit(uint64_t bit) {
    switch (bit) {
        case WB::CodecH264: return "h264";
        case WB::CodecHEVC: return "hevc";
        case WB::CodecVP9: return "vp9";
        case WB::CodecAV1: return "av1";
        case WB::CodecVP8: return "vp8";
    }
    return "unknown";
}

static const char *familyName(uint32_t f) {
    switch (f) {
        case WB::FamilyTigerLake: return "tigerlake";
        case WB::FamilyAlderLakeN: return "alderlake-n";
        case WB::FamilyRocketLake: return "rocketlake";
        case WB::FamilyAlderLakeS: return "alderlake-s";
        case WB::FamilyAlderLakeP: return "alderlake-p";
        case WB::FamilyRaptorLakeS: return "raptorlake-s";
        case WB::FamilyRaptorLakeP: return "raptorlake-p";
    }
    return "unknown";
}

static const char *displayName(uint32_t d) {
    switch (d) {
        case WB::DisplayXeD: return "xe-d";
        case WB::DisplayXeLPD: return "xe-lpd";
    }
    return "unknown";
}

static const char *gtName(uint32_t g) {
    switch (g) {
        case WB::GtTglGt1: return "tgl-gt1";
        case WB::GtTglGt2: return "tgl-gt2";
        case WB::GtTglG4: return "tgl-g4";
        case WB::GtAdlnSmall: return "adln-small";
        case WB::GtAdlsSmall: return "adls-small";
        case WB::GtAdlpMobile: return "adlp-mobile";
    }
    return "unknown";
}

static int cmdCapabilities(int argc, char **argv) {
    WB::DeviceInfo d = acerDevice();
    for (int i = 2; i < argc; ++i) {
        const char *a = argv[i];
        const char *v = (i + 1 < argc) ? argv[++i] : nullptr;
        if (!v) { std::fprintf(stderr, "missing value for %s\n", a); return 2; }
        if (std::strcmp(a, "--device-id") == 0) d.deviceId = static_cast<uint32_t>(std::strtoul(v, nullptr, 0));
        else if (std::strcmp(a, "--revision") == 0) d.revision = static_cast<uint32_t>(std::strtoul(v, nullptr, 0));
        else if (std::strcmp(a, "--family") == 0) {
            if (std::strcmp(v, "tgl") == 0) d.family = WB::FamilyTigerLake;
            else if (std::strcmp(v, "adln") == 0) d.family = WB::FamilyAlderLakeN;
            else if (std::strcmp(v, "adls") == 0) d.family = WB::FamilyAlderLakeS;
            else if (std::strcmp(v, "adlp") == 0) d.family = WB::FamilyAlderLakeP;
            else if (std::strcmp(v, "rpls") == 0) d.family = WB::FamilyRaptorLakeS;
            else if (std::strcmp(v, "rplp") == 0) d.family = WB::FamilyRaptorLakeP;
            else { std::fprintf(stderr, "unknown family %s\n", v); return 2; }
        } else if (std::strcmp(a, "--display") == 0) {
            if (std::strcmp(v, "xed") == 0) d.display = WB::DisplayXeD;
            else if (std::strcmp(v, "xelpd") == 0) d.display = WB::DisplayXeLPD;
            else { std::fprintf(stderr, "unknown display %s\n", v); return 2; }
        } else if (std::strcmp(a, "--gt") == 0) {
            if (std::strcmp(v, "adlp") == 0) d.gt = WB::GtAdlpMobile;
            else if (std::strcmp(v, "adln") == 0) d.gt = WB::GtAdlnSmall;
            else if (std::strcmp(v, "adls") == 0) d.gt = WB::GtAdlsSmall;
            else if (std::strcmp(v, "tglgt2") == 0) d.gt = WB::GtTglGt2;
            else if (std::strcmp(v, "tglgt1") == 0) d.gt = WB::GtTglGt1;
            else if (std::strcmp(v, "tglg4") == 0) d.gt = WB::GtTglG4;
            else { std::fprintf(stderr, "unknown gt %s\n", v); return 2; }
        } else { std::fprintf(stderr, "unknown option %s\n", a); return 2; }
    }
    WB::DeviceCapabilities caps {};
    const bool ok = WB::deriveCapabilities(d, caps);
    std::printf("{\n");
    std::printf("  \"identity\": \"%s\",\n", WB::BridgeIdentifier);
    std::printf("  \"abi\": \"%u.%u.%u\",\n", WB::AbiMajor, WB::AbiMinor, WB::AbiPatch);
    std::printf("  \"admitted\": %s,\n", ok ? "true" : "false");
    std::printf("  \"pci\": { \"vendor\": %u, \"device\": %u, \"revision\": %u },\n",
                d.vendorId, d.deviceId, d.revision);
    if (!ok) {
        std::printf("  \"reason\": \"identity is not an audited Gen12 profile\"\n}\n");
        return 0;
    }
    std::printf("  \"family\": \"%s\",\n", familyName(caps.family));
    std::printf("  \"display\": \"%s\",\n", displayName(caps.display));
    std::printf("  \"gt\": \"%s\",\n", gtName(caps.gt));
    std::printf("  \"engines\": [");
    bool first = true;
    for (uint32_t eng : { WB::EngineRCS, WB::EngineCCS, WB::EngineVCS, WB::EngineVCS2, WB::EngineBCS, WB::EngineVECS }) {
        if (!(caps.engines & eng)) continue;
        if (!first) std::printf(", ");
        first = false;
        std::printf("\"%s\"", WB::engineName(eng));
    }
    std::printf("],\n");
    std::printf("  \"surface_alignment\": %u,\n", caps.surfaceAlignment);
    std::printf("  \"max_surface_dimension\": %u,\n", caps.maxSurfaceDimension);
    std::printf("  \"max_media_dimension\": %u,\n", caps.maxMediaDimension);
    std::printf("  \"hardware_submission\": false,\n");
    std::printf("  \"kernel_coexistence_with_xegfx\": false,\n");
    std::printf("  \"decode_codecs\": [");
    first = true;
    for (uint64_t c : { WB::CodecH264, WB::CodecHEVC, WB::CodecVP9, WB::CodecAV1, WB::CodecVP8 }) {
        if (!(caps.decodeCodecs & c)) continue;
        if (!first) std::printf(", ");
        first = false;
        std::printf("\"%s\"", codecNameForBit(c));
    }
    std::printf("],\n");
    std::printf("  \"encode_codecs\": [");
    first = true;
    for (uint64_t c : { WB::CodecH264, WB::CodecHEVC, WB::CodecVP9, WB::CodecAV1, WB::CodecVP8 }) {
        if (!(caps.encodeCodecs & c)) continue;
        if (!first) std::printf(", ");
        first = false;
        std::printf("\"%s\"", codecNameForBit(c));
    }
    std::printf("]\n}\n");
    return 0;
}

static int cmdSelftest() {
    // Capability contract.
    WB::DeviceCapabilities caps {};
    CHECK(WB::deriveCapabilities(acerDevice(), caps));
    CHECK(caps.engines == WB::EngineAll);
    CHECK(caps.features == WB::FeatureBase);
    CHECK((caps.features & WB::FeatureNeverAdvertised) == 0u);
    CHECK(caps.encodeCodecs == static_cast<uint64_t>(WB::CodecH264 | WB::CodecHEVC));
    CHECK((caps.decodeCodecs & WB::CodecVP8) == 0u);
    WB::DeviceInfo bad = acerDevice(); bad.deviceId = 0xFFFF;
    WB::DeviceCapabilities tmp {};
    CHECK(!WB::deriveCapabilities(bad, tmp));

    // ABI + client/fence/job lifecycle.
    WB::Bridge b {};
    const WB::AbiHeader h = WB::makeAbiHeader();
    CHECK(WB::validateAbiHeader(h) == WB::Status::Ok);
    CHECK(WB::initBridge(b, acerDevice(), false) == WB::Status::Inactive);
    CHECK(WB::initBridge(b, acerDevice(), true) == WB::Status::Ok);
    uint32_t c1 = 0, c2 = 0;
    CHECK(WB::openClient(b, h, WB::FeatureBase, WB::EngineAll, 0, 1, &c1) == WB::Status::Ok);
    CHECK(WB::openClient(b, h, WB::FeatureBase, WB::EngineAll, 0, 2, &c2) == WB::Status::Ok);
    uint32_t ctx = 0, fence = 0, src = 0, dst = 0;
    CHECK(WB::createContext(b, c1, WB::EngineAll, &ctx) == WB::Status::Ok);
    CHECK(WB::createFence(b, c1, &fence) == WB::Status::Ok);
    CHECK(WB::createBuffer(b, c1, 1u << 20, WB::AddressWindowBase + 0x10000, &src) == WB::Status::Ok);
    CHECK(WB::createBuffer(b, c1, 1u << 20, WB::AddressWindowBase + 0x300000, &dst) == WB::Status::Ok);
    uint32_t other = 0;
    CHECK(WB::createBuffer(b, c2, 64, WB::AddressWindowBase + 0x500000, &other) == WB::Status::Ok);
    CHECK(WB::fenceSignal(b, c1, fence, 1) == WB::Status::Ok);
    CHECK(WB::fenceSignal(b, c1, fence, 1) == WB::Status::InvalidArgument);
    CHECK(WB::fenceWait(b, c1, fence, 1, 100, 1000) == WB::Status::Ok);
    CHECK(WB::fenceWait(b, c1, fence, 2, 100, 1000) == WB::Status::Pending);
    CHECK(WB::fenceSignal(b, c1, fence, 2) == WB::Status::Ok);

    WB::SubmitRequest q {};
    q.structBytes = sizeof(q);
    q.context = ctx;
    q.engine = WB::EngineRCS;
    q.srcResource = src;
    q.dstResource = dst;
    q.fence = fence;
    q.fenceValue = 3;
    q.srcBytes = 4096;
    q.dstBytes = 4096;
    uint32_t job = 0;
    CHECK(WB::submitJob(b, c1, q, 2000, &job) == WB::Status::Ok);
    WB::JobDispatch disp {};
    CHECK(WB::dispatchOne(b, WB::EngineRCS, 2001, &disp) == WB::Status::Ok);
    CHECK(disp.client == c1 && disp.fenceValue == 3);
    CHECK(WB::completeJob(b, disp.job, WB::Status::Ok) == WB::Status::Ok);
    uint64_t fv = 0; bool ferr = true;
    CHECK(WB::fenceQuery(b, c1, fence, &fv, &ferr) == WB::Status::Ok);
    CHECK(fv == 3 && !ferr);
    CHECK(WB::shutdownBridge(b) == WB::Status::Ok);

    // Zero-copy planner.
    WB::SurfaceDesc s {};
    s.format = static_cast<uint32_t>(WB::SurfaceFormat::NV12);
    s.width = 320; s.height = 240; s.strideBytes = 320;
    s.planeStride[0] = 320; s.planeStride[1] = 320;
    s.planeOffset[1] = 76800; s.sizeBytes = 115200;
    CHECK(WB::planZeroCopy(s, s, WB::MaxSurfaceDimension, WB::MaxSurfaceBytes).verdict == WB::ZeroCopyVerdict::Direct);
    WB::SurfaceDesc prot = s; prot.flags = WB::SurfaceFlagProtected;
    CHECK(WB::planZeroCopy(s, prot, WB::MaxSurfaceDimension, WB::MaxSurfaceBytes).verdict == WB::ZeroCopyVerdict::Rejected);

    // Colour port differential vs XeGfx vectors.
    CHECK(WB::Colour::cscCoeff(0x3f800000u) == 0x7800u);
    CHECK(WB::Colour::cscOffset(0x3f000000u) == 0x800u);
    uint32_t off2 = 0xbf000000u;
    CHECK(WB::Colour::cscOffset(off2) == 0x1800u);
    CHECK(WB::Colour::fix(0x7f800000u, 16) == (1ll << 40));
    uint32_t mat[12] = { 0 };
    mat[0] = mat[5] = mat[10] = 0x3f800000u;
    CHECK(WB::Colour::cscIdentity(mat));
    WB::Colour::StageMeta meta {};
    meta.matrix[0] = meta.matrix[5] = meta.matrix[10] = 0x3f800000u;
    CHECK(WB::Colour::validateStageMeta(meta) == WB::Status::Ok);

    // Vendored parser plumbing on real ffmpeg fixtures.
    WB::MediaStreamInfo h264 {};
    CHECK(WB::inspectH264AnnexB(F::H264Sample, F::H264SampleSize, &h264) == WB::Status::Ok);
    CHECK(h264.width == 320 && h264.height == 240 && h264.bitDepth == 8 && h264.keyframe && h264.profile == 100);
    WB::MediaStreamInfo hevc {};
    CHECK(WB::inspectHevcAnnexB(F::HevcSample, F::HevcSampleSize, &hevc) == WB::Status::Ok);
    CHECK(hevc.width == 320 && hevc.height == 240 && hevc.bitDepth == 10 && hevc.keyframe);
    WB::MediaStreamInfo vp9 {};
    CHECK(WB::inspectIvfFirstFrame(F::Vp9IvfSample, F::Vp9IvfSampleSize, &vp9) == WB::Status::Ok);
    CHECK(vp9.codec == WB::Codec::VP9 && vp9.width == 320 && vp9.bitDepth == 8 && vp9.keyframe);
    WB::MediaStreamInfo av1 {};
    CHECK(WB::inspectIvfFirstFrame(F::Av1IvfSample, F::Av1IvfSampleSize, &av1) == WB::Status::Ok);
    CHECK(av1.codec == WB::Codec::AV1 && av1.width == 320 && av1.keyframe);
    WB::MediaStreamInfo badStream {};
    CHECK(WB::inspectH264AnnexB(F::H264Sample, 8, &badStream) != WB::Status::Ok);

    // Media admission + zero-copy layout agreement.
    WB::MediaPlan plan = WB::planMediaSession(caps, WB::FeatureBase, WB::EngineAll, hevc, WB::MediaDirection::Encode, 4, 16u << 20);
    CHECK(plan.admitted);
    CHECK(plan.surfaceFormat == static_cast<uint32_t>(WB::SurfaceFormat::P010));
    CHECK(plan.engine == WB::EngineVECS);
    CHECK(plan.frameBytes == 640ull * 240 + 640ull * 120);
    WB::SurfaceDesc planned = WB::planSurfaceDesc(plan);
    uint64_t req = 0; uint32_t planes = 0;
    CHECK(WB::validateSurface(planned, caps.maxSurfaceDimension, WB::MaxSurfaceBytes, &req, &planes) == WB::Status::Ok);
    CHECK(req == plan.frameBytes && planes == 2);
    CHECK(WB::planZeroCopy(planned, planned, caps.maxSurfaceDimension, WB::MaxSurfaceBytes).verdict == WB::ZeroCopyVerdict::Direct);
    WB::MediaStreamInfo av1Enc = av1;
    WB::MediaPlan denied = WB::planMediaSession(caps, WB::FeatureBase, WB::EngineAll, av1Enc, WB::MediaDirection::Encode);
    CHECK(!denied.admitted && denied.deny == WB::MediaDeny::UnsupportedEncode);

    // Adapter audit table invariants.
    uint32_t count = 0;
    const auto *table = WB::XeGfxAdapter::componentTable(&count);
    CHECK(table != nullptr && count == 13u);
    for (uint32_t i = 0; i < count; ++i) {
        const auto &c = table[i];
        if (c.flags & (WB::XeGfxAdapter::XeVendoredInBridge | WB::XeGfxAdapter::XeAdoptedReference))
            CHECK(WB::XeGfxAdapter::isLicenseCompatibleWithBridge(c.license));
        if (c.flags & (WB::XeGfxAdapter::XeRequiresPciOwnership | WB::XeGfxAdapter::XeRequiresXeGfxKext))
            CHECK(!WB::XeGfxAdapter::isKernelCoexistent(c));
    }
    CHECK(WB::XeGfxAdapter::evaluateCoexistence(true, true, true) == WB::XeGfxAdapter::Coexistence::KernelConflict);
    CHECK(WB::XeGfxAdapter::evaluateCoexistence(true, false, true) == WB::XeGfxAdapter::Coexistence::Dormant);

    const bool ok = gFailures == 0;
    std::printf("{\n");
    std::printf("  \"tool\": \"wexbridge selftest\",\n");
    std::printf("  \"identity\": \"%s\",\n", WB::BridgeIdentifier);
    std::printf("  \"abi\": \"%u.%u.%u\",\n", WB::AbiMajor, WB::AbiMinor, WB::AbiPatch);
    std::printf("  \"checks\": %d,\n", gChecks);
    std::printf("  \"failures\": %d,\n", gFailures);
    std::printf("  \"status\": \"%s\",\n", ok ? "passed" : "failed");
    std::printf("  \"hardware_dispatch\": false\n");
    std::printf("}\n");
    return ok ? 0 : 1;
}

static int cmdSimulate() {
    WB::Bridge b {};
    WB::DeviceInfo dev = acerDevice();
    const WB::Status init = WB::initBridge(b, dev, true, 0);
    std::printf("{\n");
    std::printf("  \"trace\": \"wexbridge-simulate-v1\",\n");
    std::printf("  \"deterministic\": true,\n");
    std::printf("  \"hardware_dispatch\": false,\n");
    std::printf("  \"events\": [\n");
    std::printf("    {\"step\": 0, \"event\": \"init\", \"status\": \"%s\", \"state\": \"%s\", \"family\": \"%s\", \"engines\": %u, \"features\": %llu},\n",
                WB::statusName(init), WB::bridgeStateName(b.state), familyName(b.caps.family), b.caps.engines,
                static_cast<unsigned long long>(b.caps.features));
    if (init != WB::Status::Ok) { std::printf("  ]\n}\n"); return 1; }
    const WB::AbiHeader h = WB::makeAbiHeader();
    uint32_t a = 0, c = 0;
    WB::openClient(b, h, WB::FeatureBase, WB::EngineAll, 0, 100, &a);
    WB::openClient(b, h, WB::FeatureBase, WB::EngineAll, 0, 101, &c);
    uint32_t actx = 0, cctx = 0, af = 0, cf = 0, abuf = 0, cbuf = 0;
    WB::createContext(b, a, WB::EngineRCS | WB::EngineVCS, &actx);
    WB::createContext(b, c, WB::EngineRCS, &cctx);
    WB::createFence(b, a, &af);
    WB::createFence(b, c, &cf);
    WB::createBuffer(b, a, 1u << 20, WB::AddressWindowBase + 0x10000, &abuf);
    WB::createBuffer(b, c, 1u << 20, WB::AddressWindowBase + 0x300000, &cbuf);
    std::printf("    {\"step\": 1, \"event\": \"clients_open\", \"count\": %u, \"client_a\": %u, \"client_b\": %u},\n", b.activeClients, a, c);

    WB::SubmitRequest qa {};
    qa.structBytes = sizeof(qa); qa.context = actx; qa.engine = WB::EngineRCS;
    qa.srcResource = abuf; qa.srcBytes = 4096; qa.fence = af; qa.fenceValue = 1;
    WB::SubmitRequest qc = qa; qc.context = cctx; qc.srcResource = cbuf; qc.fence = cf;
    uint32_t ja1 = 0, ja2 = 0, jc1 = 0;
    WB::submitJob(b, a, qa, 1000, &ja1);
    qa.fenceValue = 2;
    WB::submitJob(b, a, qa, 1001, &ja2);
    WB::submitJob(b, c, qc, 1002, &jc1);
    std::printf("    {\"step\": 2, \"event\": \"submit\", \"jobs\": [{\"client\": %u, \"job\": %u, \"fenceValue\": 1}, {\"client\": %u, \"job\": %u, \"fenceValue\": 2}, {\"client\": %u, \"job\": %u, \"fenceValue\": 1}]},\n", a, ja1, a, ja2, c, jc1);

    WB::JobDispatch d {};
    uint64_t now = 1100;
    for (int i = 0; i < 3; ++i) {
        const WB::Status st = WB::dispatchOne(b, WB::EngineRCS, now++, &d);
        std::printf("    {\"step\": 3, \"event\": \"dispatch\", \"round\": %d, \"status\": \"%s\", \"client\": %u, \"engine\": \"%s\", \"fenceValue\": %llu, \"srcGpuAddress\": %llu},\n",
                    i, WB::statusName(st), d.client, WB::engineName(d.engine),
                    static_cast<unsigned long long>(d.fenceValue), static_cast<unsigned long long>(d.srcGpuAddress));
        WB::completeJob(b, d.job, WB::Status::Ok);
    }
    uint64_t av = 0, cv = 0; bool ae = false, ce = false;
    WB::fenceQuery(b, a, af, &av, &ae);
    WB::fenceQuery(b, c, cf, &cv, &ce);
    std::printf("    {\"step\": 4, \"event\": \"fences\", \"clientAResult\": {\"value\": %llu, \"error\": %s}, \"clientCValue\": %llu, \"jobsCompleted\": %llu},\n",
                static_cast<unsigned long long>(av), ae ? "true" : "false",
                static_cast<unsigned long long>(cv), static_cast<unsigned long long>(b.stats.jobsCompleted));

    // Timeout -> fence poisoning -> second timeout -> recovery -> epoch bump.
    uint32_t tf = 0, tjob1 = 0, tjob2 = 0;
    WB::createFence(b, a, &tf);
    WB::SubmitRequest qt = qa;
    qt.context = actx; qt.engine = WB::EngineVCS; qt.srcResource = abuf; qt.srcBytes = 64;
    qt.fence = tf; qt.fenceValue = 1; qt.timeoutMs = 50;
    WB::submitJob(b, a, qt, 2000, &tjob1);
    WB::JobDispatch td {};
    WB::dispatchOne(b, WB::EngineVCS, 2010, &td);
    WB::tick(b, 2010 + 50ull * 1000000ull);
    uint64_t tv = 0; bool te = false;
    WB::fenceQuery(b, a, tf, &tv, &te);
    std::printf("    {\"step\": 5, \"event\": \"timeout\", \"attempt\": 1, \"state\": \"%s\", \"fenceError\": %s, \"jobsTimedOut\": %llu},\n",
                WB::bridgeStateName(b.state), te ? "true" : "false", static_cast<unsigned long long>(b.stats.jobsTimedOut));
    qt.fence = 0; qt.fenceValue = 0; qt.timeoutMs = 50; qt.engine = WB::EngineRCS;
    WB::submitJob(b, a, qt, 3000, &tjob2);
    WB::JobDispatch td2 {};
    WB::dispatchOne(b, WB::EngineRCS, 3010, &td2);
    WB::tick(b, 3010 + 50ull * 1000000ull);
    std::printf("    {\"step\": 6, \"event\": \"timeout\", \"attempt\": 2, \"state\": \"%s\", \"jobsTimedOut\": %llu},\n",
                WB::bridgeStateName(b.state), static_cast<unsigned long long>(b.stats.jobsTimedOut));
    const WB::Status rec = WB::finishRecovery(b, true);
    std::printf("    {\"step\": 7, \"event\": \"recovery\", \"status\": \"%s\", \"state\": \"%s\", \"recoveryEpoch\": %u, \"recoveries\": %llu},\n",
                WB::statusName(rec), WB::bridgeStateName(b.state), b.recoveryEpoch,
                static_cast<unsigned long long>(b.stats.recoveries));
    std::printf("    {\"step\": 8, \"event\": \"summary\", \"jobsSubmitted\": %llu, \"jobsCompleted\": %llu, \"jobsFailed\": %llu, \"jobsTimedOut\": %llu, \"waitsSatisfied\": %llu, \"recoveries\": %llu}\n",
                static_cast<unsigned long long>(b.stats.jobsSubmitted), static_cast<unsigned long long>(b.stats.jobsCompleted),
                static_cast<unsigned long long>(b.stats.jobsFailed), static_cast<unsigned long long>(b.stats.jobsTimedOut),
                static_cast<unsigned long long>(b.stats.waitsSatisfied), static_cast<unsigned long long>(b.stats.recoveries));
    std::printf("  ]\n}\n");
    return 0;
}

// --- e2e: owner-service loopback proof ---------------------------------------------------------

// Host allocator for the loopback backend. Owner storage only; the pointer never leaves the
// service, and the tool reports how much of it was live at each step.
static uint64_t gE2eLiveBytes = 0;

static void *e2eAllocate(void *, uint64_t bytes) {
    void *p = std::calloc(1, bytes);
    if (p) gE2eLiveBytes += bytes;
    return p;
}

static void e2eRelease(void *, void *pointer, uint64_t bytes) {
    if (!pointer) return;
    gE2eLiveBytes -= bytes;
    std::free(pointer);
}

static const WB::OwnerBackend kE2eLoopback = {
    "loopback", 0u, WB::ownerLoopbackExecute, e2eAllocate, e2eRelease, nullptr
};

// Runs the full contract path through the production owner service and prints a
// deterministic JSON trace. Exits non-zero if any step deviates from the contract.
static int cmdE2e() {
    WB::OwnerService service {};
    const WB::Status initSt = WB::ownerInit(service, acerDevice(), true, &kE2eLoopback, nullptr, 1000);
    if (initSt != WB::Status::Ok) {
        std::fprintf(stderr, "e2e: ownerInit failed: %s\n", WB::statusName(initSt));
        return 1;
    }

    int steps = 0;
    // STEP prints one JSON trace entry; the format string is always a literal at the call
    // site, so the trace stays deterministic and greppable.
#define STEP(...) do { \
        std::printf("    {\"step\": %d, ", ++steps); \
        std::printf(__VA_ARGS__); \
        std::printf("},\n"); \
    } while (0)

    WB::OwnerResponse res {};
    WB::OwnerRequest req {};

    // Query first: the contract is inspectable before any session exists.
    req = WB::ownerMakeRequest(WB::OwnerQuery);
    WB::Status st = WB::ownerHandle(service, req, res, 1000);
    if (st != WB::Status::Ok || res.hardwareDispatch != 0u) {
        std::fprintf(stderr, "e2e: query failed (%s) or claimed hardware dispatch\n", WB::statusName(st));
        return 1;
    }
    std::printf("{\n  \"tool\": \"wexbridge e2e\",\n  \"abi\": \"%u.%u.%u\",\n", WB::AbiMajor, WB::AbiMinor, WB::AbiPatch);
    std::printf("  \"steps\": [\n");
    STEP("\"event\": \"query\", \"status\": \"%s\", \"state\": \"%s\", \"backend\": \"%s\", \"hardwareDispatch\": %u, \"engines\": %u",
         WB::statusName(st), WB::bridgeStateName(res.state), res.backend, res.hardwareDispatch, res.engines);

    // Open a session and allocate the working set.
    req = WB::ownerMakeRequest(WB::OwnerOpen);
    req.args.open.features = WB::FeatureBase;
    req.args.open.engines = WB::EngineAll;
    st = WB::ownerHandle(service, req, res, 1000);
    const uint32_t client = res.handle;
    if (st != WB::Status::Ok || !client) {
        std::fprintf(stderr, "e2e: open failed: %s\n", WB::statusName(st));
        return 1;
    }
    STEP("\"event\": \"open\", \"status\": \"%s\", \"client\": %u, \"features\": %llu, \"quota\": %llu",
         WB::statusName(st), client,
         static_cast<unsigned long long>(res.value), static_cast<unsigned long long>(res.u64[0]));

    auto create = [&](uint32_t kind, uint64_t size, uint32_t engines) -> uint32_t {
        WB::OwnerRequest r = WB::ownerMakeRequest(WB::OwnerCreateResource, client);
        r.args.create.kind = kind;
        r.args.create.sizeBytes = size;
        r.args.create.engines = engines;
        WB::OwnerResponse out {};
        const WB::Status s = WB::ownerHandle(service, r, out, 1000);
        if (s != WB::Status::Ok) {
            std::fprintf(stderr, "e2e: create kind=%u failed: %s\n", kind, WB::statusName(s));
            std::exit(1);
        }
        return out.handle;
    };

    const uint32_t context = create(static_cast<uint32_t>(WB::ResourceKind::Context), 0, WB::EngineBCS);
    const uint32_t src = create(static_cast<uint32_t>(WB::ResourceKind::Buffer), 4096, 0);
    const uint32_t dst = create(static_cast<uint32_t>(WB::ResourceKind::Buffer), 4096, 0);
    const uint32_t fence = create(static_cast<uint32_t>(WB::ResourceKind::Fence), 0, 0);
    STEP("\"event\": \"create\", \"context\": %u, \"src\": %u, \"dst\": %u, \"fence\": %u, \"ownerLiveBytes\": %llu",
         context, src, dst, fence, static_cast<unsigned long long>(gE2eLiveBytes));

    // Upload a recognisable pattern into the source buffer.
    req = WB::ownerMakeRequest(WB::OwnerUpload, client);
    req.args.io.resource = src;
    req.args.io.bytes = 64;
    req.payloadBytes = 64;
    for (uint32_t i = 0; i < 64; ++i) req.payload[i] = static_cast<uint8_t>(i ^ 0x5A);
    st = WB::ownerHandle(service, req, res, 1000);
    STEP("\"event\": \"upload\", \"status\": \"%s\", \"bytes\": %llu", WB::statusName(st),
         static_cast<unsigned long long>(res.value));
    if (st != WB::Status::Ok) return 1;

    // Fence must be unsatisfied before the job runs.
    req = WB::ownerMakeRequest(WB::OwnerWaitFence, client);
    req.args.fence.resource = fence;
    req.args.fence.value = 1;
    st = WB::ownerHandle(service, req, res, 1000);
    const bool pendingBefore = (st == WB::Status::Pending);
    STEP("\"event\": \"wait-before\", \"status\": \"%s\", \"fenceValue\": %llu", WB::statusName(st),
         static_cast<unsigned long long>(res.value));
    if (!pendingBefore) return 1;

    // Submit the bounded copy job.
    req = WB::ownerMakeRequest(WB::OwnerSubmit, client);
    req.args.submit.context = context;
    req.args.submit.engine = WB::EngineBCS;
    req.args.submit.srcResource = src;
    req.args.submit.dstResource = dst;
    req.args.submit.fence = fence;
    req.args.submit.srcBytes = 64;
    req.args.submit.dstBytes = 64;
    req.args.submit.fenceValue = 1;
    st = WB::ownerHandle(service, req, res, 1000);
    const uint32_t job = res.handle;
    STEP("\"event\": \"submit\", \"status\": \"%s\", \"job\": %u, \"engine\": \"blitter\"", WB::statusName(st), job);
    if (st != WB::Status::Ok) return 1;

    // Pump the engine: the loopback backend runs the validated transfer.
    req = WB::ownerMakeRequest(WB::OwnerPump, client);
    req.args.pump.engine = WB::EngineBCS;
    st = WB::ownerHandle(service, req, res, 1000);
    STEP("\"event\": \"pump\", \"status\": \"%s\", \"dispatched\": %llu, \"backendBytes\": %llu, \"backend\": \"%s\", \"hardwareDispatch\": %u",
         WB::statusName(st), static_cast<unsigned long long>(res.u64[0]),
         static_cast<unsigned long long>(res.u64[2]), res.backend, res.hardwareDispatch);
    if (st != WB::Status::Ok || res.u64[0] != 1u || res.hardwareDispatch != 0u) return 1;

    // The fence is satisfied and the bytes arrived.
    req = WB::ownerMakeRequest(WB::OwnerWaitFence, client);
    req.args.fence.resource = fence;
    req.args.fence.value = 1;
    st = WB::ownerHandle(service, req, res, 1000);
    STEP("\"event\": \"wait-after\", \"status\": \"%s\", \"fenceValue\": %llu", WB::statusName(st),
         static_cast<unsigned long long>(res.value));
    if (st != WB::Status::Ok || res.value < 1u) return 1;

    req = WB::ownerMakeRequest(WB::OwnerDownload, client);
    req.args.io.resource = dst;
    req.args.io.bytes = 64;
    st = WB::ownerHandle(service, req, res, 1000);
    bool matched = (st == WB::Status::Ok && res.payloadBytes == 64u);
    for (uint32_t i = 0; matched && i < 64; ++i)
        if (res.payload[i] != static_cast<uint8_t>(i ^ 0x5A)) matched = false;
    STEP("\"event\": \"readback\", \"status\": \"%s\", \"bytes\": %llu, \"patternMatched\": %s",
         WB::statusName(st), static_cast<unsigned long long>(res.payloadBytes), matched ? "true" : "false");
    if (!matched) return 1;

    // Close the session: owner storage must go back to zero.
    req = WB::ownerMakeRequest(WB::OwnerClose, client);
    st = WB::ownerHandle(service, req, res, 1000);
    STEP("\"event\": \"close\", \"status\": \"%s\", \"ownerLiveBytes\": %llu", WB::statusName(st),
         static_cast<unsigned long long>(gE2eLiveBytes));
    if (st != WB::Status::Ok || gE2eLiveBytes != 0u) return 1;

    WB::ownerShutdown(service);
    ++steps;
    std::printf("    {\"step\": %d, \"event\": \"summary\", \"result\": \"pass\", \"checks\": %d, \"failures\": 0}\n",
                steps, steps);
    std::printf("  ],\n  \"result\": \"pass\"\n}\n");
#undef STEP
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s selftest | simulate | capabilities [options] | e2e | version\n", argv[0]);
        return 2;
    }
    const char *cmd = argv[1];
    if (std::strcmp(cmd, "selftest") == 0) return cmdSelftest();
    if (std::strcmp(cmd, "simulate") == 0) return cmdSimulate();
    if (std::strcmp(cmd, "capabilities") == 0) return cmdCapabilities(argc, argv);
    if (std::strcmp(cmd, "e2e") == 0) return cmdE2e();
    if (std::strcmp(cmd, "version") == 0) {
        std::printf("%s ABI %u.%u.%u (host tool; no hardware backend)\n",
                    WB::BridgeIdentifier, WB::AbiMajor, WB::AbiMinor, WB::AbiPatch);
        return 0;
    }
    std::fprintf(stderr, "unknown subcommand: %s\n", cmd);
    return 2;
}
