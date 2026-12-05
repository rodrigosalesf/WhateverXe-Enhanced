#include "kern_display13_fb_memory.hpp"
#include "test_check.hpp"

int main() {
 using Display13FBMemory::samplePTERegister;
 struct SampleCase {uint64_t gpu,length,expected;bool admitted;};
 constexpr SampleCase cases[] {
  {0,0,0,false},{0,1,0,false},{0,7,0,false},{0,8,0,false},{0,0x800007,0,false},
  {0,0x800008,0x800000,true},{4095,0x800008,0x800000,true},
  {4096,0x80000f,0,false},{4096,0x800010,0x800008,true},
  {UINT32_MAX,0x1000000,0xfffff8,true},{UINT32_MAX,0xffffff,0,false},
  {uint64_t(UINT32_MAX)+1,UINT64_MAX,0,false}
 };
 for(const auto &item:cases) {
  uint64_t reg=99;
  const bool accepted=samplePTERegister(item.gpu,item.length,reg);
  TEST_REQUIRE(accepted==item.admitted);
  TEST_REQUIRE(reg==item.expected);
 }
}
