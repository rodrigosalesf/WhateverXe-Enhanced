// Host contract test for WhateverXeBridge/XeGfxAdapter/WexBridgeXeGfxAdapter.hpp.
//
// Contract basis: docs/bridge/UPSTREAM_AUDIT.md and docs/bridge/LICENSE_MATRIX.md, built
// from XeGfx v0.1.5 (rodgod-rr/XeGfx-intel-drivers tag v0.1.5, commit
// ff43e26ab6442dd3bc33af823a4445c8b834def0). The adapter is the machine-checkable record
// of two facts that must not regress by accident:
//   1. code copied into this BSD-3 repository (XeVendoredInBridge/XeAdoptedReference)
//      carries only BSD-2/MIT-compatible terms;
//   2. components that require owning the PCI function or the XeGfx kernel stack are never
//      reported as coexistent with WhateverXe.
// Tested path: production inline tables and helpers. This check does not load XeGfx and
// does not inspect the live system; live read-only evidence is collected by the probe tool.

#include "../WhateverXeBridge/XeGfxAdapter/WexBridgeXeGfxAdapter.hpp"

#include <cstdio>
#include <cstring>

using namespace WexBridge;

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); ++failures; } } while (0)

int main() {
    using namespace XeGfxAdapter;
    CHECK(std::strcmp(AuditedPin.repository, "rodgod-rr/XeGfx-intel-drivers") == 0);
    CHECK(std::strcmp(AuditedPin.tag, "v0.1.5") == 0);
    CHECK_EQ(std::strlen(AuditedPin.commit), static_cast<size_t>(40));
    CHECK(std::strcmp(AuditedPin.commit, "ff43e26ab6442dd3bc33af823a4445c8b834def0") == 0);

    uint32_t count = 0;
    const ComponentInfo *table = componentTable(&count);
    CHECK(table != nullptr);
    CHECK(count >= 12u);
    uint32_t vendored = 0, adopted = 0, blocked = 0, pciOwners = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const ComponentInfo &c = table[i];
        CHECK(c.name != nullptr && c.name[0] != 0);
        CHECK(c.sourcePath != nullptr && c.sourcePath[0] != 0);
        CHECK(c.decision != nullptr && c.decision[0] != 0);
        CHECK(c.license != License::Unknown);

        // Licence invariant: nothing incorporated may be PolyForm or LGPL/GPL.
        if (c.flags & (XeVendoredInBridge | XeAdoptedReference)) {
            CHECK(isLicenseCompatibleWithBridge(c.license));
            CHECK((c.flags & XeNonCommercial) == 0u);
            CHECK((c.flags & XeCoupledLicense) == 0u);
        }
        // Nothing incompatible may claim portability into the bridge.
        if (!isLicenseCompatibleWithBridge(c.license)) {
            CHECK((c.flags & XePortableToBridge) == 0u);
        }
        if (c.flags & XeVendoredInBridge) ++vendored;
        if (c.flags & XeAdoptedReference) ++adopted;
        if (c.license == License::PolyFormNoncommercial || c.license == License::LGPL3) ++blocked;
        if (c.flags & (XeRequiresPciOwnership | XeRequiresXeGfxKext)) ++pciOwners;

        // Coexistence invariant: anything needing the PCI function or XeGfx stack cannot
        // coexist with WhateverXe owning the device.
        if (c.flags & (XeRequiresPciOwnership | XeRequiresXeGfxKext)) CHECK(!isKernelCoexistent(c));
        if (!(c.flags & (XeRequiresPciOwnership | XeRequiresXeGfxKext))) CHECK(isKernelCoexistent(c));
    }
    CHECK_EQ(vendored, 2u);       // video-parsers and preserved video-codecs source
    CHECK_EQ(adopted, 1u);        // display-colour math ported with attribution
    CHECK(blocked >= 4u);         // accel, agdc, metal-plugin, translator, libdrm patch
    CHECK(pciOwners >= 7u);

    // Specific audited facts that the architecture rests on.
    auto find = [&](const char *name) -> const ComponentInfo * {
        for (uint32_t i = 0; i < count; ++i)
            if (std::strcmp(table[i].name, name) == 0) return &table[i];
        return nullptr;
    };
    const ComponentInfo *parsers = find("video-parsers");
    CHECK(parsers && parsers->license == License::BSD2 && (parsers->flags & XeVendoredInBridge) && (parsers->flags & XePortableToBridge));
    const ComponentInfo *colour = find("display-colour");
    CHECK(colour && colour->license == License::BSD2 && (colour->flags & XeAdoptedReference) && (colour->flags & XePortableToBridge));
    const ComponentInfo *gpu = find("gpu-driver");
    CHECK(gpu && (gpu->flags & XeRequiresPciOwnership) && (gpu->flags & XeRequiresXeGfxKext));
    const ComponentInfo *metal = find("metal-plugin");
    CHECK(metal && metal->license == License::PolyFormNoncommercial && (metal->flags & XeNonCommercial));
    const ComponentInfo *translator = find("shader-translator");
    CHECK(translator && translator->license == License::LGPL3 && (translator->flags & XeCoupledLicense));
    const ComponentInfo *video = find("video-codecs");
    CHECK(video && video->license == License::BSD2 && (video->flags & XeRequiresXeGfxKext) &&
          (video->flags & XeVendoredInBridge) && (video->flags & XeUserspaceOnly));
    const ComponentInfo *fb = find("framebuffer-display");
    CHECK(fb && fb->license == License::BSD2 && (fb->flags & XeRequiresDisplayOwnership) &&
          !(fb->flags & XeNonCommercial));
    CHECK(find("firmware") && (find("firmware")->flags & XeFirmwareBlob));

    // Licence predicate coverage.
    CHECK(isLicenseCompatibleWithBridge(License::BSD2));
    CHECK(isLicenseCompatibleWithBridge(License::BSD3));
    CHECK(isLicenseCompatibleWithBridge(License::MIT));
    CHECK(!isLicenseCompatibleWithBridge(License::PolyFormNoncommercial));
    CHECK(!isLicenseCompatibleWithBridge(License::LGPL3));
    CHECK(!isLicenseCompatibleWithBridge(License::Unknown));
    CHECK(!isLicenseCompatibleWithBridge(License::Mixed));
    CHECK(!isLicenseCompatibleWithBridge(License::IntelFirmware));
    CHECK(!isLicenseCompatibleWithBridge(License::Apache2));

    // Runtime coexistence verdicts: only installed-but-unloaded is safe with WhateverXe.
    CHECK(evaluateCoexistence(false, false, true) == Coexistence::None);
    CHECK(evaluateCoexistence(false, true, true) == Coexistence::None);
    CHECK(evaluateCoexistence(true, false, true) == Coexistence::Dormant);
    CHECK(evaluateCoexistence(true, false, false) == Coexistence::Dormant);
    CHECK(evaluateCoexistence(true, true, true) == Coexistence::KernelConflict);
    CHECK(std::strcmp(coexistenceName(Coexistence::None), "none") == 0);
    CHECK(std::strcmp(coexistenceName(Coexistence::Dormant), "dormant") == 0);
    CHECK(std::strcmp(coexistenceName(Coexistence::KernelConflict), "kernel-conflict") == 0);
    CHECK(std::strcmp(coexistenceName(static_cast<Coexistence>(99)), "unknown") == 0);

    const PlatformFacts facts = auditedFacts();
    CHECK(!facts.vp8DecodeVerified);
    CHECK(!facts.av1EncodeSupported);
    CHECK(facts.zeroCopyRequiresXeGfxKext);
    CHECK(!facts.metalPluginUsableInWindowServer);

    if (failures) {
        std::fprintf(stderr, "wexbridge_adapter: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("wexbridge_adapter: ok (%u components)\n", count);
    return 0;
}
