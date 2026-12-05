#include "kern_display13_fb_memory.hpp"
#include "test_check.hpp"
#include <initializer_list>
int main() {
 using Display13FBMemory::samplePTERegister;
 uint64_t reg=99;
 for(uint64_t length:{0ULL,1ULL,7ULL,8ULL,0x800007ULL}) {
  TEST_REQUIRE(!samplePTERegister(0,length,reg) && reg==0);
 }
 TEST_REQUIRE(samplePTERegister(0,0x800008,reg) && reg==0x800000);
 TEST_REQUIRE(samplePTERegister(4095,0x800008,reg) && reg==0x800000);
 TEST_REQUIRE(!samplePTERegister(4096,0x80000f,reg) && !reg);
 TEST_REQUIRE(samplePTERegister(4096,0x800010,reg) && reg==0x800008);
 TEST_REQUIRE(samplePTERegister(UINT32_MAX,0x1000000,reg) && reg==0xfffff8);
 TEST_REQUIRE(!samplePTERegister(UINT32_MAX,0xffffff,reg) && !reg);
 TEST_REQUIRE(!samplePTERegister(uint64_t(UINT32_MAX)+1,UINT64_MAX,reg) && !reg);
}
