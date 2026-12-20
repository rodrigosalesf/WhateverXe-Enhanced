#include "kern_e6_display_quality.hpp"
#include "kern_e6_rps.hpp"
#include "test_check.hpp"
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
        TEST_REQUIRE(spatialPlan(enabled,internal,bpc,code,plan)==expected);
        TEST_REQUIRE(plan==(expected ? ((before&~DitherMask)|Spatial6) : before));
        if (expected) {
            const auto once=plan;
            TEST_REQUIRE(spatialPlan(true,true,6,2,plan) && plan==once);
        }
    }
    for (uint32_t before : {UINT32_MAX,0x08000000U,0x800U}) {
        uint32_t plan=before;
        TEST_REQUIRE(!spatialPlan(true,true,6,2,plan) && plan==before);
    }
    for (unsigned bits=0;bits<256;++bits) {
        const uint32_t before=0x01000000U|bits;
        auto plan=before;
        const bool expected=(before&0xe0U)==0x40U;
        TEST_REQUIRE(spatialPlan(true,true,6,2,plan,true)==expected);
        TEST_REQUIRE(plan==(expected ? ((before&~Display13DitherMask)|0x10U) : before));
        TEST_REQUIRE(display13Matches(before,plan)==(expected && (before&DitherMask)==Spatial6));
    }
    // Exercise exact readback/plan pairs, including a positive control.
    struct MatchCase { uint32_t readback, plan; bool expected; };
    const MatchCase cases[] = {
        {UINT32_MAX, 0x50U, false},
        {0x50U, 0x40U, false},
        {0x50U, 0x50U, true}
    };
    for (const auto &item : cases)
        TEST_REQUIRE(display13Matches(item.readback,item.plan)==item.expected);
    // Both plan and readback must be SDR RGB spatial-6. Preserve unrelated
    // flags; invalid words or YUV on either side may not retain the mode.
    for (uint32_t invalid : {UINT32_MAX,0x08000050U,0x850U,0x54U,0x40U}) {
        TEST_REQUIRE(!display13Matches(0x01800150U,invalid));
        TEST_REQUIRE(!display13Matches(invalid,0x01800150U));
        TEST_REQUIRE(!display13Matches(0x01800150U,invalid,true));
    }
    TEST_REQUIRE(display13Matches(0x01800150U,0x01800150U,true));
    TEST_REQUIRE(!display13Matches(0x01800050U,0x01800150U,true));
    // Native retained mode must preserve precision and rounding even when
    // the user did not request a new rounding policy. No mode change if
    // exact native values already match; unrelated fields stay untouched.
    for (uint32_t plan : {0x01000050U,0x01000150U,0x01800050U,0x01800150U}) {
        TEST_REQUIRE(display13Matches(plan,plan));
        TEST_REQUIRE(display13Matches(plan^0x10000U,plan));
        TEST_REQUIRE(!display13Matches(plan^0x800000U,plan));
        TEST_REQUIRE(!display13Matches(plan^0x100U,plan));
        TEST_REQUIRE(!display13Matches(plan^0x800100U,plan));
    }
    for (unsigned experiment=1;experiment<=3;++experiment) {
        const uint32_t arm=experiment==1?0x154U:experiment==2?0x50U:0x158U;
        const uint32_t plan=0x01800000U|arm;
        TEST_REQUIRE(experimentMatches(experiment,plan,plan));
        TEST_REQUIRE(!experimentMatches(experiment,plan^0x800000U,plan));
        TEST_REQUIRE(!experimentMatches(experiment,plan,plan^0x800000U));
        TEST_REQUIRE(experimentMatches(experiment,plan^0x10000U,plan));
        if (experiment!=2)
            TEST_REQUIRE(!experimentMatches(experiment,plan^0x800000U,plan^0x800000U));
    }
    // Synthetic base block with the reference panel's identity and depth.
    uint8_t edid[128]={0x00,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x0d,0xae,0xf5,0x15};
    edid[18]=1;edid[19]=4;edid[20]=0x95;edid[75]=0xfe;
    const char model[]="N156HGA-EA3";
    for(unsigned i=0;i<sizeof(model)-1;++i)edid[77+i]=model[i];
    edid[88]=10;edid[89]=32;
    const auto checksum=[&] {unsigned sum=0;for(unsigned i=0;i<127;++i)sum+=edid[i];edid[127]=uint8_t(0U-sum);};
    checksum();TEST_REQUIRE(referencePanel(edid,128));
    TEST_REQUIRE(!referencePanel(nullptr,128) && !referencePanel(edid,127));
    edid[10]^=1;checksum();TEST_REQUIRE(!referencePanel(edid,128));edid[10]^=1;
    edid[77]='X';checksum();TEST_REQUIRE(!referencePanel(edid,128));edid[77]='N';
    edid[20]=0xa5;checksum();TEST_REQUIRE(!referencePanel(edid,128));edid[20]=0x95;
    checksum();edid[127]^=1;TEST_REQUIRE(!referencePanel(edid,128));
    // Exact model identity: all 65,536 two-byte terminators, valid checksum.
    for(unsigned a=0;a<256;++a)for(unsigned b=0;b<256;++b) {
        edid[88]=static_cast<uint8_t>(a);edid[89]=static_cast<uint8_t>(b);
        const bool exactModel=(a==10 && b==32) || (a==32 && (b==32 || b==10));
        checksum();TEST_REQUIRE(referencePanel(edid,128)==exactModel);
    }
    edid[88]=10;edid[89]=32;checksum();
    TEST_REQUIRE(referencePanel(edid,128) && !referencePanel(edid,129));
    // CI258 reported 0x01800154. A later native plan with bit 23 clear
    // used to program 0x01000154 and reject the good retained CI258 pipe.
    uint32_t hybrid=0x01000150;
    TEST_REQUIRE(experimentPlan(true,false,true,true,true,hybrid)==1);
    TEST_REQUIRE(hybrid==0x01800154 && experimentMatches(1,0x01800154,hybrid));
    hybrid=0x01000150;
    TEST_REQUIRE(experimentPlan(true,false,true,true,true,hybrid,true)==3);
    TEST_REQUIRE(hybrid==0x01800158 && experimentMatches(3,0x01800158,hybrid));
    uint32_t rounded=0x01000150;
    TEST_REQUIRE(experimentPlan(false,true,true,true,false,rounded)==2 && rounded==0x01000050);
    for(unsigned enabled=0;enabled<2;++enabled)
    for(unsigned reference=0;reference<2;++reference)
    for(unsigned d13=0;d13<2;++d13) {
        uint32_t plan=0x01800050;
        const bool expected=enabled && reference && d13;
        TEST_REQUIRE(truncationPlan(enabled,reference,d13,plan)==expected);
        TEST_REQUIRE(plan==(expected?0x01800150U:0x01800050U));
        TEST_REQUIRE(display13Matches(0x01800050,plan,true)==false);
        TEST_REQUIRE(display13Matches(0x01800150,plan,true)==expected);
    }
    // Exhaustively compare legacy encode and bounded experimental response
    // across representative cap ranges, idle, native boost, and invalid inputs.
    for (uint32_t lo=1;lo<=85;++lo)
    for (uint32_t hi=lo;hi<=85;++hi)
    for (uint32_t request=0;request<=86;++request)
    for (uint32_t boost : {0U,lo,hi,86U}) {
        const uint32_t caps=(lo<<16)|hi;
        uint32_t f=request>boost?request:boost;
        if(f<lo)f=lo;
        if(f>hi)f=hi;
        const uint32_t legacy=(f*3U)<<23;
        TEST_REQUIRE(E6RPS::encode(request,boost,caps,false)==legacy);
        const uint32_t experimental=E6RPS::encode(request,boost,caps,true);
        const bool eligible=request>lo && request<=hi &&
            (!boost || (boost>=lo && boost<=hi)) && f+1U<hi;
        TEST_REQUIRE(experimental==(eligible?((f+1U)*3U)<<23:legacy));
        TEST_REQUIRE(experimental>=legacy && experimental<=((hi*3U)<<23));
    }
    for (uint32_t caps : {0U,UINT32_MAX,0x000A0009U,0x00010056U}) {
        TEST_REQUIRE(E6RPS::encode(10,0,caps,false)==0);
        TEST_REQUIRE(E6RPS::encode(10,0,caps,true)==0);
    }
    // An all-ones request or boost must not become a synthetic RP0.
    // Zero delegates to the existing native callback in tglHostPMNotify.
    // All valid demand, including genuine RP0 and idle, remains unchanged.
    for (uint32_t request : {0U, 3U, 24U, UINT32_MAX}) {
        for (uint32_t boost : {0U, 4U, 24U, UINT32_MAX}) {
            if (request != UINT32_MAX && boost != UINT32_MAX) continue;
            unsigned reads = 0;
            auto recommendation = [&] { ++reads; return 0x600U; };
            for (bool enabled : {false, true}) {
                for (bool v3 : {false, true}) {
                    const auto result = E6RPS::encodeWithRecommendation(
                        request, boost, 0x020618U, enabled, recommendation, v3);
                    TEST_REQUIRE(result == 0);
                }
            }
            const auto efficient = E6RPS::encodeEfficient(
                request, boost, 0x020618U, recommendation);
            TEST_REQUIRE(efficient == 0);
            TEST_REQUIRE(reads == 0);
        }
    }
    // Physical Acer CAP fixture: RPN=2, RP0=24. Its middle byte is
    // not Gen10+ RPe. The separate REC value here is synthetic.
    constexpr uint32_t acerCaps=0x020618;
    auto units=[](uint32_t f){return (f*3U)<<23;};
    TEST_REQUIRE(E6RPS::encode(3,4,acerCaps,true)==units(5));
    TEST_REQUIRE(E6RPS::encodeWithRecommendation(3,4,acerCaps,true,[]{return 0x600U;})==units(6));
    TEST_REQUIRE(E6RPS::encodeWithRecommendation(3,4,0x020018,true,[]{return 0x600U;})==units(6));
    TEST_REQUIRE(E6RPS::encodeWithRecommendation(3,4,acerCaps,true,[]{return UINT32_MAX;})==units(5));
    TEST_REQUIRE(E6RPS::encode(3,4,acerCaps,false)==units(4));
    TEST_REQUIRE(E6RPS::encode(3,0,acerCaps,true)==units(4));
    TEST_REQUIRE(E6RPS::encode(2,4,acerCaps,true)==units(4));
    TEST_REQUIRE(E6RPS::encode(24,24,acerCaps,true)==units(24));
    // Distinguish CAP[15:8] from REC[15:8], independently vary both.
    // Preserve V1 and legacy, only read REC on a qualifying second step.
    for(uint32_t mid=0;mid<=255;++mid)
    for(uint32_t rec=0;rec<=255;++rec)
    for(uint32_t req=0;req<=25;++req)
    for(uint32_t boost=0;boost<=25;++boost) {
        const uint32_t caps=0x020018U|(mid<<8);
        uint32_t f=req>boost?req:boost;
        if(f<2)f=2;
        if(f>24)f=24;
        const bool eligible=req>2 && req<=24 && (!boost || (boost>=2 && boost<=24)) && f+1<24;
        const uint32_t v1=f+unsigned(eligible);
        const bool needsRead=eligible && boost>req && v1+1<24;
        unsigned calls=0;
        const auto v2=E6RPS::encodeWithRecommendation(req,boost,caps,true,[&]{++calls;return rec<<8;});
        TEST_REQUIRE(v2==units(v1+unsigned(needsRead && rec>v1 && rec<24)));
        TEST_REQUIRE(calls==unsigned(needsRead));
        TEST_REQUIRE(E6RPS::encode(req,boost,caps,true)==units(v1));
        TEST_REQUIRE(E6RPS::encode(req,boost,caps,false)==units(f));
    }
    unsigned reads=0;
    const auto disabled=E6RPS::encodeWithRecommendation(3,4,acerCaps,false,[&]{++reads;return 0x600U;});
    TEST_REQUIRE(disabled==units(4));
    const auto invalidCaps=E6RPS::encodeWithRecommendation(3,4,UINT32_MAX,true,[&]{++reads;return 0x600U;});
    TEST_REQUIRE(invalidCaps==0);
    TEST_REQUIRE(!reads);
    // Exhaustive low-word and flag comparison against an independent oracle.
    for(unsigned flags=0;flags<32;++flags)for(unsigned bits=0;bits<512;++bits) {
        const bool st1=flags&1,round=flags&2,reference=flags&4,d13=flags&8,trunc=flags&16;
        const uint32_t orig=0x01800000U|bits;
        uint32_t plan=orig,after=orig;unsigned expected=0;
        if(reference && d13 && st1!=round && (orig&0xfc)==0x50) {
            if(st1 && trunc && (orig&0x100)) {expected=1;after=orig|4;}
            else if(round && !trunc) {expected=2;after=orig&~0x100U;}
        }
        TEST_REQUIRE(experimentPlan(st1,round,reference,d13,trunc,plan)==expected && plan==after);
        for(unsigned live=0;live<512;++live)
            TEST_REQUIRE(experimentMatches(expected,0x01800000U|live,plan)==
                   bool(expected && (live&0x1fc)==(after&0x1fc)));
    }
    for(auto invalid:{UINT32_MAX,0x08000150U,0x950U}) {
        auto plan=invalid;
        TEST_REQUIRE(!experimentPlan(true,false,true,true,true,plan) && plan==invalid);
        TEST_REQUIRE(!experimentMatches(1,invalid,0x154));
    }
    for(unsigned rec=0;rec<256;++rec)for(unsigned req=0;req<=25;++req)
    for(unsigned boost=0;boost<=25;++boost) {
        auto run=[&](bool enabled,bool v3) {
            unsigned calls=0;
            const auto result=E6RPS::encodeWithRecommendation(req,boost,acerCaps,enabled,[&]{++calls;return rec<<8;},v3);
            unsigned f=req>boost?req:boost;
            if(f<2)f=2;
            if(f>24)f=24;
            const bool eligible=enabled && req>2 && req<=24 && (!boost || (boost>=2 && boost<=24)) && f+1<24;
            if(eligible)++f;
            const bool read=eligible && (boost>req || v3) && f+1<24;
            if(read && rec>f && rec<24)++f;
            TEST_REQUIRE(calls==unsigned(read) && result==units(f));return result;
        };
        const auto base=run(false,false),v2=run(true,false),v3=run(true,true);
        TEST_REQUIRE(run(false,true)==base && v3>=v2 && v3-v2<=units(1));
    }
    // Efficient response: native demand is never reduced. Only optional
    // step requires an explicit native boost, remains below RP0 and <= RPe.
    // Ordinary demand and invalid REC preserve native demand.
    for(unsigned req=0;req<=25;++req)for(unsigned boost=0;boost<=25;++boost)
    for(unsigned rec=0;rec<256;++rec) {
        unsigned calls=0;
        const auto result=E6RPS::encodeEfficient(req,boost,acerCaps,[&]{++calls;return rec<<8;});
        unsigned native=req>boost?req:boost;
        if(native<2)native=2;
        if(native>24)native=24;
        const bool eligible=req>2 && req<=24 && boost>req && boost<=24 && native+1<24;
        unsigned expected=native;
        if(eligible && rec>native && rec<24)++expected;
        TEST_REQUIRE(result==units(expected) && calls==unsigned(eligible));
    }
    const auto unavailable=E6RPS::encodeEfficient(3,4,acerCaps,[]{return UINT32_MAX;});
    TEST_REQUIRE(unavailable==units(4));
    reads=0;
    const auto ordinary=E6RPS::encodeEfficient(3,0,acerCaps,[&]{++reads;return 0x600U;});
    const auto equalBoost=E6RPS::encodeEfficient(3,3,acerCaps,[&]{++reads;return 0x600U;});
    TEST_REQUIRE(ordinary==units(3));
    TEST_REQUIRE(equalBoost==units(3));
    TEST_REQUIRE(!reads);
    TEST_REQUIRE(E6RPS::encodeEfficient(3,4,acerCaps,[]{return 0x600U;})==units(5));
    TEST_REQUIRE(E6RPS::encodeEfficient(3,4,acerCaps,[]{return 0x400U;})==units(4));
    // ST2 must preserve all existing arms unless ST1 itself is eligible.
    for(unsigned flags=0;flags<32;++flags)for(unsigned bits=0;bits<512;++bits) {
        const bool st1=flags&1,round=flags&2,reference=flags&4,d13=flags&8,trunc=flags&16;
        const auto orig=0x01800000U|bits;
        auto old=orig,trial=orig;
        const auto base=experimentPlan(st1,round,reference,d13,trunc,old);
        const auto selected=experimentPlan(st1,round,reference,d13,trunc,trial,true);
        TEST_REQUIRE(selected==(base==1?3:base));
        TEST_REQUIRE(trial==(base==1?((old&~0xcU)|8U):old));
        if(selected==3) {
            TEST_REQUIRE(experimentMatches(3,trial,trial));
            TEST_REQUIRE(!experimentMatches(3,old,trial));
            TEST_REQUIRE(!experimentMatches(1,trial,trial));
            TEST_REQUIRE(!experimentMatches(3,trial&~0x100U,trial));
            TEST_REQUIRE(!experimentMatches(3,UINT32_MAX,trial));
        }
    }
    std::puts("PASS E6 spatial RGB, truncation, isolated visual trials and bounded RPS V3");
}
