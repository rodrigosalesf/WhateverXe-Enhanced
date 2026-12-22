// WexBridgeXeGfxAdapter.hpp - audit-derived map of XeGfx components and the coexistence
// verdict used by the bridge. No XeGfx code is included here; the table records facts
// (paths, commits, licenses, coupling) gathered in docs/bridge/UPSTREAM_AUDIT.md.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors

#ifndef WEXBRIDGE_XEGFX_ADAPTER_HPP
#define WEXBRIDGE_XEGFX_ADAPTER_HPP

#include "../Core/WexBridgeAbi.hpp"

namespace WexBridge {
namespace XeGfxAdapter {

// Reference source pinned for the audit: rodgod-rr/XeGfx-intel-drivers tag v0.1.5
// (peeled commit ff43e26ab6442dd3bc33af823a4445c8b834def0), main cf98f0c (docs only after tag).
struct SourcePin {
    const char *repository;
    const char *tag;
    const char *commit;
};

constexpr SourcePin AuditedPin {
    "rodgod-rr/XeGfx-intel-drivers",
    "v0.1.5",
    "ff43e26ab6442dd3bc33af823a4445c8b834def0",
};

enum class License : uint32_t {
    Unknown,
    BSD2,
    BSD3,
    MIT,
    LGPL3,
    PolyFormNoncommercial,
    IntelFirmware,
    Apache2,
    Mixed,
};

enum XeGfxFlag : uint32_t {
    XeRequiresPciOwnership   = 1u << 0, // takes the PCI function / i915 probe
    XeRequiresDisplayOwnership = 1u << 1,
    XeRequiresXeGfxKext      = 1u << 2, // only works on top of XeGfx.kext (i915 on LinuxKPI)
    XeUserspaceOnly          = 1u << 3,
    XePortableToBridge       = 1u << 4, // self-contained source, license-compatible
    XeVendoredInBridge       = 1u << 5, // already copied into WhateverXeBridge with attribution
    XeNonCommercial          = 1u << 6, // cannot be incorporated into this BSD-3 repository
    XeCoupledLicense         = 1u << 7, // LGPL/GPL-family: separate-work conditions apply
    XeFirmwareBlob           = 1u << 8,
    XeAdoptedReference       = 1u << 9, // math/logic reimplemented or ported with attribution
};

struct ComponentInfo {
    const char *name;
    const char *sourcePath;
    License license;
    uint32_t flags;
    const char *decision;
};

// One row per audited component. Paths are relative to the XeGfx v0.1.5 tree.
inline const ComponentInfo *componentTable(uint32_t *count) {
    static const ComponentInfo table[] = {
        { "gpu-driver", "shim/, xkpi/, kexts/XeGfx (built by build/build_xegfx.sh)",
          License::Mixed, XeRequiresPciOwnership | XeRequiresDisplayOwnership | XeRequiresXeGfxKext,
          "blocked: i915 takes the PCI function and rewrites GGTT; cannot run under WhateverXe ownership" },
        { "accelerator", "kexts/XeGfxAccel/accel/nvrm-accel.cpp",
          License::PolyFormNoncommercial, XeRequiresXeGfxKext | XeNonCommercial,
          "blocked: non-commercial license and ANV/libdrm transport dependency; not incorporated" },
        { "framebuffer-display", "kexts/XeGfxIntelFB/intelfb.cpp",
          License::BSD2, XeRequiresDisplayOwnership,
          "blocked: BSD-2/BSD-3 (corrected audit, not PolyForm) but competes for display/framebuffer ownership; not copied, used as reference only" },
        { "agdc", "kexts/XeGfxAGDC/nvrm-agdc.cpp",
          License::PolyFormNoncommercial, XeRequiresXeGfxKext | XeNonCommercial,
          "blocked: non-commercial license; WhateverXe display policy remains authoritative" },
        { "metal-plugin", "plugin/NVMTLDevice.m",
          License::PolyFormNoncommercial, XeRequiresXeGfxKext | XeNonCommercial,
          "blocked: non-commercial license and depends on translator+ANV+libdrm+XeGfx; XeGfx KNOWN-ISSUES records that the ad-hoc signed plugin does not load under full AMFI" },
        { "shader-translator", "translator/",
          License::LGPL3, XeRequiresXeGfxKext | XeCoupledLicense,
          "blocked: LGPL-3.0 separate library; not incorporated into BSD-3 sources" },
        { "anv-vulkan", "userland/patches/mesa-*.patch + package/patches/",
          License::MIT, XeRequiresXeGfxKext,
          "blocked: Mesa ANV reaches the GPU only through libdrm shim and XeGfx.kext DRM nodes" },
        { "libdrm-shim", "userland/patches/libdrm-*.patch",
          License::Mixed, XeRequiresXeGfxKext | XeNonCommercial,
          "blocked: NullMoth libdrm-macos patch is PolyForm; depends on XeGfx node ioctls" },
        { "video-codecs", "video/src/xe*dec.c, xeenc.c, video/vt/",
          License::BSD2, XeRequiresXeGfxKext | XeUserspaceOnly | XeVendoredInBridge,
          "source vendored unmodified in XeGfxAdapter/Backend/XeGfxVideo (XeGfx BSD-2 own code; MIT/WebKit notices preserved); blocked for execution: Vulkan Video through ANV/XeGfx" },
        { "video-parsers", "video/src/{h264,hevc,vp9,av1}parse.{c,h}",
          License::BSD2, XeUserspaceOnly | XePortableToBridge | XeVendoredInBridge,
          "adopted: pure C bitstream readers vendored unmodified in Media/XeGfxParsers" },
        { "display-colour", "kexts/XeGfxIntelFB/xefb_colour.h",
          License::BSD2, XePortableToBridge | XeAdoptedReference,
          "adopted: pure colour-stage math ported to Display/WexBridgeColour.hpp with attribution" },
        { "firmware", "package/kexts/XeGfx.kext/Contents/Resources/*_guc_*, *_huc",
          License::IntelFirmware, XeFirmwareBlob | XeRequiresXeGfxKext,
          "not redistributed here; firmware loading belongs to the owner driver" },
        { "diagnostics", "tools/xgprobe.c, tools/test_xefb_colour.c",
          License::BSD2, XeUserspaceOnly,
          "reference: probe behaviour and colour test vectors informed host tests" },
    };
    if (count) *count = static_cast<uint32_t>(sizeof(table) / sizeof(table[0]));
    return table;
}

inline bool isLicenseCompatibleWithBridge(License l) {
    return l == License::BSD2 || l == License::BSD3 || l == License::MIT;
}

inline bool isKernelCoexistent(const ComponentInfo &c) {
    if (c.flags & (XeRequiresPciOwnership | XeRequiresXeGfxKext)) return false;
    return true;
}

// Runtime coexistence verdict for the bridge negotiation. XeGfx installed-but-dormant is the
// only state observed to be safe; loading both kernel drivers is never admitted because
// XeGfxResident/i915 and Apple's TGL driver would both drive the same PCI function.
enum class Coexistence : uint32_t {
    None = 0,           // XeGfx not installed
    Dormant = 1,        // installed, not loaded: safe, bridge may proceed
    KernelConflict = 2, // XeGfx kernel side loaded alongside WhateverXe: refuse bridge activation
};

inline Coexistence evaluateCoexistence(bool xeGfxInstalled, bool xeGfxLoaded, bool whateverXeLoaded) {
    if (!xeGfxInstalled) return Coexistence::None;
    if (!xeGfxLoaded) return Coexistence::Dormant;
    return whateverXeLoaded ? Coexistence::KernelConflict : Coexistence::Dormant;
}

inline const char *coexistenceName(Coexistence c) {
    switch (c) {
        case Coexistence::None: return "none";
        case Coexistence::Dormant: return "dormant";
        case Coexistence::KernelConflict: return "kernel-conflict";
    }
    return "unknown";
}

// Static facts used by the media planner so that no codec is advertised beyond what the
// audit established. XeGfx v0.1.5 README documents H.264/HEVC/VP9/AV1 decode and H.264/HEVC
// encode only; VP8 decode and AV1 encode are therefore not advertised. XeGfx zero-copy scanout
// is part of the XeGfx kernel/display stack, and the Metal plugin has no WindowServer path
// under full AMFI without XeGfxAccel (KNOWN-ISSUES.md, v0.1.5).
struct PlatformFacts {
    bool vp8DecodeVerified;
    bool av1EncodeSupported;
    bool zeroCopyRequiresXeGfxKext;
    bool metalPluginUsableInWindowServer;
};

constexpr PlatformFacts auditedFacts() {
    return PlatformFacts { false, false, true, false };
}

} // namespace XeGfxAdapter
} // namespace WexBridge

#endif // WEXBRIDGE_XEGFX_ADAPTER_HPP
