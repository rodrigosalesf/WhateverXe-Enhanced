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
// Retention must not silently preserve a different native precision or
// rounding policy. These fields are compared, never newly programmed.
constexpr uint32_t RetainedColorMask=PixelTruncate|PipePrecision;
// CMN15F5, confirmed by Innolux Acer datasheet and the actual EDID.
// Unknown, damaged, replaced or different-depth panels get native policy.
inline bool referencePanel(const uint8_t *edid,size_t length) {
    if (TGLPanelDepth::maximum(edid,length)!=6 ||
        edid[8]!=0x0d || edid[9]!=0xae || edid[10]!=0xf5 || edid[11]!=0x15) return false;
    constexpr char model[]="N156HGA-EA3";
    for (unsigned offset=54;offset<=108;offset+=18) {
        if (edid[offset] || edid[offset+1] || edid[offset+2] ||
            (edid[offset+3]!=0xfe && edid[offset+3]!=0xfc) || edid[offset+4]) continue;
        bool match=true;
        for(unsigned i=0;i<sizeof(model)-1;++i)
            if(edid[offset+5+i]!=static_cast<uint8_t>(model[i])) match=false;
        // The 11-character model must terminate with LF and one padding space.
        // A matching prefix of a different or malformed descriptor is not identity.
        if(match && edid[offset+16]==0x0a && edid[offset+17]==0x20) return true;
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
inline unsigned experimentPlan(bool st1,bool round,bool reference,bool display13,bool truncation,uint32_t &plan,bool st2=false,bool st2Round=false) {
    if(!reference || !display13 || plan==UINT32_MAX || (plan&0x08000800U) || (plan&DitherMask)!=Spatial6)return 0;
    // Isolated experimental ST2 with rounding; never override an existing arm.
    if(st2Round && !st1 && !round && !truncation && !st2) {plan=(plan&~(DitherMask|PixelTruncate))|ST2;return 4;}
    if(st1==round)return 0;
    if(st1 && truncation && (plan&PixelTruncate)) {plan=(plan&~DitherMask)|(st2?ST2:ST1);return st2?3:1;}
    if(round && !truncation) {plan&=~PixelTruncate;return 2;}
    return 0;
}
inline bool experimentMatches(unsigned experiment,uint32_t live,uint32_t plan) {
    if(experiment!=1 && experiment!=2 && experiment!=3 && experiment!=4)return false;
    const auto expected=experiment==4 ? ST2 : (experiment==3 ? ST2|PixelTruncate : (experiment==1 ? ST1|PixelTruncate : Spatial6));
    const auto mask=DitherMask|PixelTruncate;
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
