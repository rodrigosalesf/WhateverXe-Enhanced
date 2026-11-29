// E6 Display12 donor RGB policy, opt-in. Derived from documented register
// definitions, not copied driver code. See docs/E6-DEVELOPMENT.md.
#ifndef KERN_E6_DISPLAY_QUALITY_HPP
#define KERN_E6_DISPLAY_QUALITY_HPP
#include <stdint.h>
namespace E6DisplayQuality {
constexpr uint32_t DitherMask=0xfcU; // depth [7:5], enable [4], type [3:2]
constexpr uint32_t Spatial6=0x50U;  // 6 bpc, enabled, spatial
constexpr uint32_t Display13DitherMask=0x1cU; // separate output BPC [7:5]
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
inline bool display13Matches(uint32_t live,uint32_t plan) {
    return live!=UINT32_MAX && !(live&0x08000800U) &&
        (live&DitherMask)==Spatial6 && (plan&DitherMask)==Spatial6;
}
}
#endif
