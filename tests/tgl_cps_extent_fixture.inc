#include "kern_tgl_context_cache.hpp"
#include "test_check.hpp"
#include <strings.h>
#include <initializer_list>
#include <array>
static unsigned released=0;
struct OSObject {void release(){++released;}};
static uintptr_t tglCPSAllocate,tglCPSCPUAddress,tglCPSGPUAddress;
static bool tglContextCacheEnabled;
static uint32_t tglCPSCounts[17]{};
#include "prepare.inc"
alignas(64) static uint8_t page[8192];
alignas(8) static uint8_t buffer[0x48],owner[0x1500],task[0x300],manager[0x100];
static unsigned allocations=0;
static uint64_t reported;
static void *alloc(void *,size_t,unsigned,unsigned){++allocations;memcpy(buffer+0x20,&reported,8);return buffer;}
static void *cpu(void *){return page;}
static uint64_t gpu(void *){return 0x34567000;}
static void put(void *p,size_t off,void *v){memcpy(static_cast<uint8_t *>(p)+off,&v,8);}
int main(){
 void *link[2]={manager,nullptr};put(owner,0x150,task);put(owner,0x1260,manager);put(task,0x10,owner);put(task,0x268,link);put(manager,0x98,manager);
 tglCPSAllocate=reinterpret_cast<uintptr_t>(alloc);tglCPSCPUAddress=reinterpret_cast<uintptr_t>(cpu);tglCPSGPUAddress=reinterpret_cast<uintptr_t>(gpu);
 for(bool cache:{false,true}){
  tglContextCacheEnabled=cache;const size_t extent=cache?8192:4096;
  for(uint64_t size:{uint64_t(0),uint64_t(extent-1),uint64_t(extent),uint64_t(extent+4096)}){
   put(owner,0x13f8,nullptr);memset(page,0xa5,sizeof(page));reported=size;const auto oldReleased=released;
   const bool ok=tglCPSPrepare(owner);TEST_REQUIRE(ok==(size>=extent));
   if(!ok){TEST_REQUIRE(released==oldReleased+1);for(auto b:page)TEST_REQUIRE(b==0xa5);}
   else {TEST_REQUIRE(released==oldReleased);for(size_t i=extent;i<sizeof(page);++i)TEST_REQUIRE(page[i]==0xa5);}
   void *slot=nullptr;memcpy(&slot,owner+0x13f8,8);TEST_REQUIRE(slot==(ok?buffer:nullptr));
  }
 }
}
