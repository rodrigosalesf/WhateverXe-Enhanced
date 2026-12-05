#include "kern_display13_color.hpp"
#include "test_check.hpp"
#include <array>
#include <assert.h>
#include <stdio.h>
#include <vector>
#include <cstring>
#include <random>
// Bound the residual in integer units of the ideal rational value.
// 1023 is odd, so rounding the normalized endpoint has no half-way ties.
static void checkEndpointPrecision() {
    int64_t previous = -1;
    for (uint32_t input = 0; input <= 1023; ++input) {
        const int64_t output = Display13Color::gamma10MaxToU16(input);
        const int64_t residual = output * 1023 - int64_t(input) * 65536;
        TEST_REQUIRE(residual >= -511 && residual <= 511);
        TEST_REQUIRE(output > previous);
        previous = output;
    }
    TEST_REQUIRE(Display13Color::gamma10MaxToU16(0) == 0);
    TEST_REQUIRE(Display13Color::gamma10MaxToU16(1023) == 65536);
    for (uint32_t invalid : {1024U, 65536U, UINT32_MAX})
        TEST_REQUIRE(Display13Color::gamma10MaxToU16(invalid) == UINT32_MAX);
}

static void checkSubdivision(const std::array<uint32_t, 35> &knots) {
    Display13Color::PreGammaStream stream;
    std::vector<uint32_t> output;
    for (auto knot : knots)
        TEST_REQUIRE(stream.push(knot, [&](uint32_t sample) { output.push_back(sample); }));
    TEST_REQUIRE(stream.complete() && output.size() == 131);
    for (unsigned segment = 0; segment < 32; ++segment) {
        const int64_t start = knots[segment];
        const int64_t slope = int64_t(knots[segment + 1]) - start;
        const size_t offset = segment * 4;
        TEST_REQUIRE(output[offset] == knots[segment]);
        for (unsigned step = 1; step <= 4; ++step) {
            const int64_t sample = output[offset + step];
            const int64_t delta = sample - output[offset + step - 1];
            // Quarter-code units: nearest integer, exact halves round upward.
            const int64_t residual = 4 * (sample - start) - step * slope;
            TEST_REQUIRE(residual >= -1 && residual <= 2);
            if (slope >= 0)
                TEST_REQUIRE(delta >= 0);
            if (slope <= 0)
                TEST_REQUIRE(delta <= 0);
        }
    }
    TEST_REQUIRE(output[128] == knots[32]);
    TEST_REQUIRE(output[129] == knots[33] && output[130] == knots[34]);
}

int main() {
 // Same owner claim/retirement primitives as the synchronous wrapper.
 uintptr_t owner=0;
 assert(!Display13Color::ownsUpload(owner,0));
 assert(!Display13Color::ownsUpload(owner,1));
 assert(__sync_bool_compare_and_swap(&owner,0,1));
 assert(Display13Color::ownsUpload(owner,1));
 assert(!Display13Color::ownsUpload(owner,2));
 __sync_lock_test_and_set(&owner,0);
 assert(!Display13Color::ownsUpload(owner,1));
 // The GMBus observer uses a volatile CPU owner; compare the previous
 // atomic add-zero result for valid identities, reject the empty owner.
 volatile uintptr_t observed=0;
 for(uintptr_t id:{uintptr_t(1),uintptr_t(2),UINTPTR_MAX}) {
  assert(!Display13Color::ownsUpload(observed,id));
  assert(__sync_bool_compare_and_swap(&observed,0,id));
  for(uintptr_t peer:{uintptr_t(1),uintptr_t(2),UINTPTR_MAX})
   assert(Display13Color::ownsUpload(observed,peer)==(__sync_fetch_and_add(&observed,0)==peer));
  assert(!Display13Color::ownsUpload(observed,0));
  __sync_lock_test_and_set(&observed,0);
  assert(!Display13Color::ownsUpload(observed,id));
 }
 assert(!Display13Color::ownsUpload(observed,0));
 // Reuse dirty CPU receipt storage; compare against clear-on-claim for
 // every possible partial/full upload length and the first overflow.
 std::mt19937 rng(0x46a3);
 uint32_t previous[1024],baseline[1024];
 for(unsigned i=0;i<1024;++i)previous[i]=rng();
 const unsigned indices[]{0,1,63,64,127,128,254,255,256,257,511,512,767,768,1022,1023,1024,UINT32_MAX};
 for(unsigned count=0;count<=1025;++count) {
  memset(baseline,0,sizeof(baseline));
  for(unsigned i=0;i<count && i<1024;++i)baseline[i]=previous[i]=rng();
  for(auto i:indices)
   assert(Display13Color::receiptWord(previous,count,i)==(i<1024?baseline[i]:0));
 }
 uint32_t preWords[35];for(auto &v:preWords)v=0xdeadbeef;
 for(unsigned count=0;count<=35;++count)
  for(unsigned index=0;index<36;++index)
   assert(Display13Color::receiptWord(preWords,count,index)==(index<count?0xdeadbeefU:0U));
 assert(Display13Color::observationRegister(1,0x49010)==0x49110);
 assert(Display13Color::observationRegister(1,0x4A480)==0x4AC80);
 assert(Display13Color::observationRegister(1,0x70180)==0x71180);
 assert(!Display13Color::observationRegister(1,0x4A404) && !Display13Color::observationRegister(1,0x4A488));
 assert(!Display13Color::observationRegister(3,0x70180));

 for(unsigned pipe=0;pipe<3;++pipe) {
  const auto post=Display13Color::postIndex(pipe),pre=Display13Color::preIndex(pipe);
  assert(Display13Color::registerPair(pipe,pre,pre+4,true));
  assert(Display13Color::registerPair(pipe,post,post+4,false));
  for(unsigned peer=0;peer<3;++peer)if(peer!=pipe) {
   assert(!Display13Color::registerPair(pipe,Display13Color::preIndex(peer),Display13Color::preIndex(peer)+4,true));
   assert(Display13Color::maxChannel(post,Display13Color::postIndex(peer)+0x20)==6);
  }
  for(unsigned j=0;j<6;++j)assert(Display13Color::maxChannel(post,post+(j<3 ? 0x20 : 0x30)+4*(j%3))==j);
  assert(Display13Color::maxChannel(post,post+0x2C)==6 && Display13Color::maxChannel(post,post+0x21)==6);
  assert(!Display13Color::registerPair(pipe,pre,pre+8,true));
 }
 // Compare arithmetic endpoint dispatch with the original six comparisons,
 // including noncanonical index values and 64-bit register boundary cases.
 for(uint32_t index:{0U,0x4a400U,0x4ac00U,0x4b400U,UINT32_MAX}) {
  for(unsigned offset=0;offset<128;++offset) {
   const uint64_t reg=uint64_t(index)+offset;
   unsigned expected=6;
   for(unsigned group=0;group<2;++group)for(unsigned ch=0;ch<3;++ch)
    if(reg==uint64_t(index)+(group?0x30:0x20)+4*ch)expected=group*3+ch;
   assert(Display13Color::maxChannel(index,reg)==expected);
  }
  assert(Display13Color::maxChannel(index,UINT64_MAX)==6);
  if(index)assert(Display13Color::maxChannel(index,index-1)==6);
 }
 // Exhaustive low MMIO address domain against independent per-pipe oracle.
 unsigned preCount=0,postCount=0,endpointCount=0;
 for(uint64_t reg=0;reg<0x200000;++reg) {
  bool pre=false,post=false,endpoint=false;
  for(unsigned p=0;p<3;++p) {
   pre|=reg==Display13Color::preIndex(p) || reg==Display13Color::preIndex(p)+4;
   post|=reg==Display13Color::postIndex(p) || reg==Display13Color::postIndex(p)+4;
   for(unsigned i=0;i<6;++i)
    endpoint|=reg==Display13Color::postIndex(p)+(i<3?0x20:0x30)+4*(i%3);
  }
  assert(Display13Color::preGammaRegister(reg)==pre);
  assert(Display13Color::postGammaRegister(reg)==post);
  assert(Display13Color::gammaEndpointRegister(reg)==endpoint);
  preCount+=pre;postCount+=post;endpointCount+=endpoint;
 }
 assert(preCount==6 && postCount==6 && endpointCount==18);
 const uint64_t invalidRegisters[]={UINT64_MAX,0x10004A484ULL,0x10004A400ULL,0x10004A420ULL};
 for(auto reg:invalidRegisters)
  assert(!Display13Color::preGammaRegister(reg) && !Display13Color::postGammaRegister(reg) &&
         !Display13Color::gammaEndpointRegister(reg));
 assert(!Display13Color::registerPair(3,0,4,true) && !Display13Color::postIndex(3));
 // A count of 1024 writes alone is not proof of one matching table.
 using Display13Color::gammaEndpointEligible;
 for(unsigned j=0;j<6;++j)assert(gammaEndpointEligible(j,true,true,1,1024,1024,0,0,0));
 assert(!gammaEndpointEligible(6,true,true,1,1024,1024,0,0,0));
 assert(!gammaEndpointEligible(0,false,true,1,1024,1024,0,0,0));
 assert(!gammaEndpointEligible(0,true,false,1,1024,1024,0,0,0));
 for(unsigned n:{0U,2U})assert(!gammaEndpointEligible(0,true,true,n,1024,1024,0,0,0));
 for(unsigned n:{0U,1023U,1025U}) {
  assert(!gammaEndpointEligible(0,true,true,1,n,1024,0,0,0));
  assert(!gammaEndpointEligible(0,true,true,1,1024,n,0,0,0));
 }
 assert(!gammaEndpointEligible(0,true,true,1,1024,1024,1,0,0));
 assert(!gammaEndpointEligible(0,true,true,1,1024,1023,0,1,0));
 assert(!gammaEndpointEligible(0,true,true,1,1024,1024,0,0,1));
 checkEndpointPrecision();
 // Each adjacent pair covers one directed segment, including plateaus,
 // all quarter-code fractions, 3.16 boundaries and full-width extremes.
 constexpr uint32_t levels[] = {0, 1, 2, 3, 65535, 65536, 0x7ffff, UINT32_MAX};
 for (auto low : levels) {
     for (auto high : levels) {
         std::array<uint32_t, 35> knots {};
         for (unsigned i = 0; i < 33; ++i)
             knots[i] = i % 2 == 0 ? low : high;
         knots[33] = 0x34567;
         knots[34] = 0x72345;
         checkSubdivision(knots);
     }
 }
 Display13Color::PreGammaStream stream;std::vector<uint32_t> out;
 for(unsigned i=0;i<33;++i)assert(stream.push(i*2048,[&](uint32_t v){out.push_back(v);}));
 assert(stream.push(3*65536,[&](uint32_t v){out.push_back(v);}));
 assert(stream.push(7*65536,[&](uint32_t v){out.push_back(v);}));
 assert(stream.complete() && out.size()==131);
 for(unsigned i=0;i<129;++i)assert(out[i]==i*512);
 assert(out[129]==3*65536 && out[130]==7*65536);
 assert(!stream.push(0,[&](uint32_t v){out.push_back(v);}) && out.size()==131);
 Display13Color::PreGammaStream custom;out.clear();
 for(unsigned i=0;i<35;++i)assert(custom.push(i<33 ? i*i*61 : i==33 ? 65536 : 196608,[&](uint32_t v){out.push_back(v);}));
 assert(custom.complete());for(unsigned i=0;i<33;++i)assert(out[i*4]==i*i*61);
 for(unsigned i=1;i<129;++i)assert(out[i]>=out[i-1]);
 Display13Color::PreGammaStream descending;out.clear();
 for(unsigned i=0;i<35;++i)assert(descending.push(i&1 ? UINT32_MAX : 0,[&](uint32_t v){out.push_back(v);}));
 assert(descending.complete() && out[1]==1073741824 && out[2]==2147483648 && out[3]==3221225471 && out[4]==UINT32_MAX);
 puts("AlderLakeN Display13 pre-CSC fixtures passed: 35-to-131 knots, exact unity, donor/custom knots, extended range, descending/overflow and overrun rejection");
}
