// Experimental host RPS response policy. Read recommendation lazily.
#pragma once
#include <stdint.h>
namespace E6RPS {
constexpr uint32_t RecommendationRegister=0x145EF0;
template<class Read, class ReadV3>
inline uint32_t encodeWithLazyV3(uint32_t requested, uint32_t boost, uint32_t caps, bool enabled,
                                 Read loadRecommendation, ReadV3 loadV3) {
    // An all-ones donor field is not a valid frequency request. Return the
    // existing native-fallback sentinel rather than manufacturing RP0 demand.
    if (requested == UINT32_MAX || boost == UINT32_MAX) return 0;
    const uint32_t lo=(caps>>16)&255U,hi=caps&255U;
    if(!lo || lo>hi || hi>85U)return 0;
    uint32_t f=requested>boost ? requested:boost;
    if(f<lo)f=lo;
    if(f>hi)f=hi;
    if(enabled && requested>lo && requested<=hi &&
       (!boost || (boost>=lo && boost<=hi)) && f+1U<hi) {
        ++f;
        // Gen10+ i915 derives RP1/RPe from GEN10_FREQ_INFO_REC, not CAP[15:8].
        // Read only when a second step could be eligible. Failed/malformed
        // recommendation retains V1, not the unrelated CAP middle byte.
        // Separate opt-in V3 extends the same bounded second step to
        // ordinary valid active demand, with the same RPe and RP0 guard.
        if (f + 1U < hi && (boost > requested || loadV3())) {
            const uint32_t raw=loadRecommendation();
            const uint32_t rpe=(raw>>8)&255U;
            if(raw!=UINT32_MAX && rpe>f && rpe<hi)++f;
        }
    }
    return (f*3U)<<23;
}
template<class Read>
inline uint32_t encodeWithRecommendation(uint32_t requested, uint32_t boost, uint32_t caps, bool enabled,
                                         Read loadRecommendation, bool v3 = false) {
    return encodeWithLazyV3(requested, boost, caps, enabled, loadRecommendation, [v3] { return v3; });
}
// Separate opt-in efficiency experiment: RPe bounds only our added
// response steps, never the native demand/boost. Invalid recommendation
// authorizes no extra boost. At most one extra 50 MHz step, only when
// native boost explicitly exceeds a valid active request. No ordinary-demand
// uplift or recommendation read. V1/V2/V3 and native-only paths unchanged.
template<class Read> inline uint32_t encodeEfficient(uint32_t requested,uint32_t boost,uint32_t caps,Read loadRecommendation) {
    // An all-ones donor field is not a valid frequency request. Return the
    // existing native-fallback sentinel rather than manufacturing RP0 demand.
    if (requested == UINT32_MAX || boost == UINT32_MAX) return 0;
    const uint32_t lo=(caps>>16)&255U,hi=caps&255U;
    if(!lo || lo>hi || hi>85U)return 0;
    uint32_t f=requested>boost?requested:boost;
    if(f<lo)f=lo;
    if(f>hi)f=hi;
    if(requested>lo && requested<=hi && boost>requested && boost<=hi && f+1U<hi) {
        const auto raw=loadRecommendation();
        const uint32_t rpe=(raw>>8)&255U;
        if(raw!=UINT32_MAX && rpe>f && rpe<hi)++f;
    }
    return (f*3U)<<23;
}
inline uint32_t encode(uint32_t requested,uint32_t boost,uint32_t caps,bool enabled) {
    return encodeWithRecommendation(requested,boost,caps,enabled,[]{return UINT32_MAX;});
}
}
