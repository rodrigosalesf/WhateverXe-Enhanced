#include "kern_tgl_context_cache.hpp"
#include "test_check.hpp"
#include <strings.h>
#include <initializer_list>
#include <array>
#include <sys/mman.h>
static unsigned released=0;
struct OSObject {void release(){++released;}};
static uintptr_t tglCPSAllocate,tglCPSCPUAddress,tglCPSGPUAddress;
static bool tglContextCacheEnabled;
static uint32_t tglCPSCounts[17]{};
#include "prepare.inc"
alignas(64) static uint8_t page[8192];
alignas(8) static uint8_t buffer[0x48],owner[0x1500],task[0x300],manager[0x100];
static unsigned allocations=0,cpuReads=0,gpuReads=0;
static void *cpuResult=page;
static uint64_t gpuResult=0x34567000;
static bool allocationFails=false;
static uint64_t reported;
static void *alloc(void *,size_t,unsigned,unsigned){++allocations;if(allocationFails)return nullptr;memcpy(buffer+0x20,&reported,8);return buffer;}
static void *cpu(void *){++cpuReads;return cpuResult;}
static uint64_t gpu(void *){++gpuReads;return gpuResult;}
static void put(void *p,size_t off,void *v){memcpy(static_cast<uint8_t *>(p)+off,&v,8);}
int main(){
 void *link[2]={manager,nullptr};put(owner,0x150,task);put(owner,0x1260,manager);put(task,0x10,owner);put(task,0x268,link);put(manager,0x98,manager);
 tglCPSAllocate=reinterpret_cast<uintptr_t>(alloc);tglCPSCPUAddress=reinterpret_cast<uintptr_t>(cpu);tglCPSGPUAddress=reinterpret_cast<uintptr_t>(gpu);
 for(bool cache:{false,true}){
  tglContextCacheEnabled=cache;const size_t extent=cache?8192:4096;
  for(uint64_t size:{uint64_t(0),uint64_t(extent-1),uint64_t(extent),uint64_t(extent+4096)}){
   put(owner,0x13f8,nullptr);memset(page,0xa5,sizeof(page));reported=size;const auto oldReleased=released,oldCPU=cpuReads,oldGPU=gpuReads,oldAlloc=allocations;
   const bool ok=tglCPSPrepare(owner);TEST_REQUIRE(ok==(size>=extent));
   TEST_REQUIRE(allocations==oldAlloc+1 && cpuReads==oldCPU+unsigned(ok) && gpuReads==oldGPU+unsigned(ok));
   if(!ok){TEST_REQUIRE(released==oldReleased+1);for(auto b:page)TEST_REQUIRE(b==0xa5);}
   else {TEST_REQUIRE(released==oldReleased);for(size_t i=extent;i<sizeof(page);++i)TEST_REQUIRE(page[i]==0xa5);}
   void *slot=nullptr;memcpy(&slot,owner+0x13f8,8);TEST_REQUIRE(slot==(ok?buffer:nullptr));
  }
  // Reject malformed allocations without consulting later native getters.
  for(unsigned bad=0;bad<5;++bad){
   put(owner,0x13f8,nullptr);memset(page,0xa5,sizeof(page));reported=extent;
   allocationFails=bad==0;cpuResult=bad==1?nullptr:bad==2?page+1:page;
   gpuResult=bad==3?0:bad==4?0x100000000ULL:0x34567000;
   const auto oldReleased=released,oldCPU=cpuReads,oldGPU=gpuReads,oldAlloc=allocations;
   const auto oldGPUCount=tglCPSCounts[2],oldPointer=tglCPSCounts[3];
   TEST_REQUIRE(!tglCPSPrepare(owner));
   TEST_REQUIRE(allocations==oldAlloc+1 && released==oldReleased+unsigned(bad!=0));
   TEST_REQUIRE(cpuReads==oldCPU+unsigned(bad!=0) && gpuReads==oldGPU+unsigned(bad>=3));
   TEST_REQUIRE(tglCPSCounts[2]==oldGPUCount && tglCPSCounts[3]==oldPointer);
   void *slot=nullptr;memcpy(&slot,owner+0x13f8,8);TEST_REQUIRE(!slot);
   for(auto b:page)TEST_REQUIRE(b==0xa5);
  }
  // A failed attempt must not poison a subsequent valid allocation. Once
  // published, a read-only backing detects any unintended initialization.
  allocationFails=false;gpuResult=0x34567000;reported=extent;
  auto mapped=mmap(nullptr,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
  TEST_REQUIRE(mapped!=MAP_FAILED);cpuResult=mapped;memset(mapped,0xa5,8192);
  TEST_REQUIRE(tglCPSPrepare(owner));
  std::array<uint8_t,8192> saved{};memcpy(saved.data(),mapped,saved.size());
  TEST_REQUIRE(mprotect(mapped,8192,PROT_READ)==0);
  const auto oldReleased=released,oldCPU=cpuReads,oldGPU=gpuReads,oldAlloc=allocations;
  const auto oldGPUCount=tglCPSCounts[2],oldPointer=tglCPSCounts[3];
  for(unsigned n=0;n<32;++n)TEST_REQUIRE(tglCPSPrepare(owner));
  TEST_REQUIRE(allocations==oldAlloc && released==oldReleased && cpuReads==oldCPU && gpuReads==oldGPU);
  TEST_REQUIRE(tglCPSCounts[2]==oldGPUCount && tglCPSCounts[3]==oldPointer);
  TEST_REQUIRE(!memcmp(mapped,saved.data(),saved.size()));
  // Model the documented native stop: release its sole owning reference
  // and clear the slot. The next start must obtain a fresh allocation.
  reinterpret_cast<OSObject *>(buffer)->release();put(owner,0x13f8,nullptr);
  TEST_REQUIRE(munmap(mapped,8192)==0);cpuResult=page;
  TEST_REQUIRE(tglCPSPrepare(owner));
  TEST_REQUIRE(allocations==oldAlloc+1 && released==oldReleased+1 && cpuReads==oldCPU+1 && gpuReads==oldGPU+1);
  reinterpret_cast<OSObject *>(buffer)->release();put(owner,0x13f8,nullptr);
 }
}
