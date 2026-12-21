// E6 Display12 donor RGB policy, opt-in. Derived from documented register
// definitions, not copied driver code. See docs/E6-DEVELOPMENT.md.
#ifndef KERN_E6_DISPLAY_QUALITY_HPP
#define KERN_E6_DISPLAY_QUALITY_HPP
#include <stdint.h>
#include "kern_tgl_panel_depth.hpp"
namespace E6DisplayQuality {
constexpr uint32_t DitherMask=0xfcU; // depth [7:5], enable [4], type [3:2]
constexpr uint32_t Spatial6=0x50U;  // 6 bpc, enabled, spatial
constexpr uint32_t Display13DitherMask=0x1cU; // separate output BPC [7:5]
constexpr uint32_t PixelTruncate=0x100U; // TGL+ PIPE_MISC bit 8, i915
constexpr uint32_t PipePrecision=0x00800000U; // ICL+ PIPE_MISC bit 23, i915
// The retained pipe must match the requested precision and rounding policy.
constexpr uint32_t RetainedColorMask=PixelTruncate|PipePrecision;
// CMN15F5, confirmed by Innolux Acer datasheet and the actual EDID.
// Unknown, damaged, replaced or different-depth panels get native policy.
inline bool referencePanel(const uint8_t *edid,size_t length) {
    if (!edid || length!=128 || TGLPanelDepth::maximum(edid,length)!=6 ||
        edid[8]!=0x0d || edid[9]!=0xae || edid[10]!=0xf5 || edid[11]!=0x15) return false;
    constexpr char model[]="N156HGA-EA3";
    for (unsigned offset=54;offset<=108;offset+=18) {
        if (edid[offset] || edid[offset+1] || edid[offset+2] ||
            (edid[offset+3]!=0xfe && edid[offset+3]!=0xfc) || edid[offset+4]) continue;
        bool match=true;
        for(unsigned i=0;i<sizeof(model)-1;++i)
            if(edid[offset+5+i]!=static_cast<uint8_t>(model[i])) match=false;
        // Accept LF-terminated and space-padded descriptors for this exact
        // model. Both remaining bytes must be padding or a line terminator.
        const auto first=edid[offset+16], last=edid[offset+17];
        if(match && ((last==0x20 && (first==0x0a || first==0x20)) ||
                     (first==0x20 && last==0x0a))) return true;
    }
    return false;
}
// A/B only: match the Linux end-of-pipe truncation choice. No assertion
// that truncation reduces banding. Never enable it on an unknown panel.
inline bool truncationPlan(bool enabled,bool reference,bool display13,uint32_t &plan) {
    if(!enabled || !reference || !display13 || plan==UINT32_MAX ||
        (plan&0x08000800U) || (plan&DitherMask)!=Spatial6) return false;
    plan|=PixelTruncate;
    return true;
}
// The transport is already negotiated as 6 bpc (stream code 2). Do not
// change link parameters, framebuffer format, gamma or unknown capabilities.
inline bool spatialPlan(bool enabled,bool internal,unsigned advertisedBpc,
                        unsigned streamCode,uint32_t &plan,bool display13=false) {
    if (!enabled || !internal || advertisedBpc!=6 || streamCode!=2 ||
        plan==UINT32_MAX || (plan&0x08000800U)) return false;
    if (display13 && (plan&0xe0U)!=0x40U) return false;
    const auto mask=display13 ? Display13DitherMask : DitherMask;
    plan=(plan&~mask)|(Spatial6&mask);
    return true;
}
// Explicit experimental alternatives on the already qualified 6-bpc path.
// ST1 retains the known truncation baseline; round-up is a separate arm.
// ST2 is an isolated override of ST1, not a verified physical capability.
// No TEMP, live writes, link/format changes or auto-enable.
constexpr uint32_t ST1=0x54U, ST2=0x58U;
inline unsigned experimentPlan(bool st1,bool round,bool reference,bool display13,bool truncation,uint32_t &plan,bool st2=false) {
    if(!reference || !display13 || st1==round || plan==UINT32_MAX || (plan&0x08000800U) || (plan&DitherMask)!=Spatial6)return 0;
    if(st1 && truncation && (plan&PixelTruncate)) {
        // Reproduce the precision bit recorded on the CI258 ST1 pipe.
        // Hold it constant for the explicit ST2 comparison.
        plan=(plan&~Display13DitherMask)|((st2?ST2:ST1)&Display13DitherMask)|PipePrecision;
        return st2?3:1;
    }
    if(round && !truncation) {plan&=~PixelTruncate;return 2;}
    return 0;
}
inline bool experimentMatches(unsigned experiment,uint32_t live,uint32_t plan) {
    if(experiment!=1 && experiment!=2 && experiment!=3)return false;
    const auto expected=experiment==2 ? Spatial6 : (experiment==3 ? ST2 : ST1)|PixelTruncate|PipePrecision;
    const auto mask=DitherMask|PixelTruncate|(experiment==2 ? 0 : PipePrecision);
    return live!=UINT32_MAX && plan!=UINT32_MAX && !((live|plan)&0x08000800U) &&
        !((live^plan)&PipePrecision) && (plan&mask)==expected && (live&mask)==expected;
}
// Validate both sides of the retained native mode contract. Invalid plans
// must not authorize retaining a mode even when live spatial bits match.
inline bool validSpatialRGB(uint32_t value) {
    return value!=UINT32_MAX && !(value&0x08000800U) &&
        (value&DitherMask)==Spatial6;
}
inline bool display13Matches(uint32_t live,uint32_t plan,bool truncation=false) {
    return validSpatialRGB(live) && validSpatialRGB(plan) &&
        !((live^plan)&RetainedColorMask) &&
        (!truncation || ((live&plan&PixelTruncate)!=0));
}
}
#endif
