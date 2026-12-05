#include "kern_e6_rps.hpp"
#include "test_check.hpp"
#include <initializer_list>
#include <type_traits>
using RecReader=uint32_t (*)();
using FlagReader=bool (*)();
static_assert(!std::is_invocable_v<decltype(&E6RPS::encodeWithLazyV3<RecReader,FlagReader>),uint32_t,uint32_t,uint32_t,bool,RecReader,FlagReader>);
static_assert(!std::is_invocable_v<decltype(&E6RPS::encodeEfficient<RecReader>),uint32_t,uint32_t,uint32_t,RecReader>);
int main() {
 for(bool enabled:{false,true})for(bool v3:{false,true})
 for(unsigned request=0;request<=26;++request)
 for(unsigned boost=0;boost<=26;++boost) {
  unsigned flags=0,reads=0,legacyReads=0;
  const auto actual=E6RPS::encodeWithLazyV3(request,boost,E6RPS::CapabilityWord{0x00020018U},enabled,
   [&]{++reads;return 20U<<8;},[&]{++flags;return v3;});
  const auto expected=E6RPS::encodeWithRecommendation(request,boost,0x00020018U,enabled,
   [&]{++legacyReads;return 20U<<8;},v3);
  TEST_REQUIRE(actual==expected && reads==legacyReads && flags<=1 && reads<=1);
  unsigned f=request>boost?request:boost;
  if(f<2)f=2;if(f>24)f=24;
  const bool second=enabled && request>2 && request<=24 &&
   (!boost || (boost>=2 && boost<=24)) && f+2<24;
  TEST_REQUIRE(flags==unsigned(second && boost<=request));
  TEST_REQUIRE(reads==unsigned(second && (boost>request || v3)));
 }
 unsigned calls=0;
 TEST_REQUIRE(!E6RPS::encodeWithLazyV3(3,0,E6RPS::CapabilityWord{0},true,[&]{++calls;return 0U;},[&]{++calls;return true;}));
 TEST_REQUIRE(!calls);
}
