// Experimental host RPS response policy. No register access in this helper.
#pragma once
#include <stdint.h>
namespace E6RPS {
// Retain donor frequency selection, existing hardware cap interpretation and
// idle behavior. A one-unit increment is 50 MHz, not a forced fixed clock.
// Only a native active request can qualify; no inference from UI or queue IDs.
inline uint32_t encode(uint32_t requested,uint32_t boost,uint32_t caps,bool enabled) {
    const uint32_t lo=(caps>>16)&255U,hi=caps&255U;
    if(!lo || lo>hi || hi>85U)return 0;
    uint32_t f=requested>boost ? requested:boost;
    if(f<lo)f=lo;
    if(f>hi)f=hi;
    // Do not boost idle, malformed native inputs, or reach RP0 ourselves.
    // Existing native demand/boost may still legitimately request RP0.
    if(enabled && requested>lo && requested<=hi &&
       (!boost || (boost>=lo && boost<=hi)) && f+1U<hi) {
        ++f;
        // RP1 is the fused sustained state, not a thermal permission or
        // an independently inferred waiter. Only use an explicit native
        // boost above request; retain V1 for ordinary demand and bad RP1.
        const uint32_t rp1=(caps>>8)&255U;
        // At most one additional unit beyond V1; never reach RP0 ourselves.
        if(boost>requested && rp1>f && rp1<hi && f+1U<hi)++f;
    }
    return (f*3U)<<23;
}
}
