#include "kern_e6_display_quality.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main() {
    using namespace E6DisplayQuality;
    for (unsigned enabled=0;enabled<2;++enabled)
    for (unsigned internal=0;internal<2;++internal)
    for (unsigned bpc=0;bpc<=16;++bpc)
    for (unsigned code=0;code<8;++code)
    for (unsigned bits=0;bits<256;++bits) {
        const uint32_t before=0x01800100U|bits;
        uint32_t plan=before;
        const bool expected=enabled && internal && bpc==6 && code==2;
        assert(spatialPlan(enabled,internal,bpc,code,plan)==expected);
        assert(plan==(expected ? ((before&~DitherMask)|Spatial6) : before));
        if (expected) {
            const auto once=plan;
            assert(spatialPlan(true,true,6,2,plan) && plan==once);
        }
    }
    for (uint32_t before : {UINT32_MAX,0x08000000U,0x800U}) {
        uint32_t plan=before;
        assert(!spatialPlan(true,true,6,2,plan) && plan==before);
    }
    for (unsigned bits=0;bits<256;++bits) {
        const uint32_t before=0x01000000U|bits;
        auto plan=before;
        const bool expected=(before&0xe0U)==0x40U;
        assert(spatialPlan(true,true,6,2,plan,true)==expected);
        assert(plan==(expected ? ((before&~Display13DitherMask)|0x10U) : before));
        assert(display13Matches(before,plan)==(expected && (before&DitherMask)==Spatial6));
    }
    assert(!display13Matches(UINT32_MAX,0x50));
    assert(!display13Matches(0x50,0x40));
    std::puts("PASS E6 spatial RGB policy and unchanged unrelated bits");
}
