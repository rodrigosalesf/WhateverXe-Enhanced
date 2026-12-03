// Freestanding ABI-shaped fixture for the actual fatal formatter. No donor or SDK.
#ifdef WEX_FATAL_RUNTIME
#include "test_check.hpp"
#include <cstring>
#else
extern "C" int snprintf(char *,__SIZE_TYPE__,const char *,...);
#endif
typedef __UINT32_TYPE__ uint32_t;
// Match the Darwin formatter ABI on Linux too.
using WexWord=unsigned long long;
#define uint64_t WexWord
typedef __UINTPTR_TYPE__ uintptr_t;
typedef __SIZE_TYPE__ size_t;
#ifndef UINT64_MAX
#define UINT64_MAX __UINT64_MAX__
#endif
#define arrsize(x) (sizeof(x)/sizeof((x)[0]))
struct TGLHostRecord {uint64_t q[128]{};volatile uint32_t ready{};};
template<unsigned W>struct Rec {uint64_t q[W]{};volatile uint32_t ready{};};
struct Host {volatile uint32_t maps{},submits{},waits{},csbs{},loads{},irqCount[3]{};Rec<16> map[1024];Rec<64> csb[1024];TGLHostRecord load[128],submit[128];};
extern Host tglHost;
struct Log {struct {struct {char trail[1800],vm[1800],loads[1000],recent[1400];} csb;} bytes;bool claim();};
extern Log tglFatalLogStorage;
struct VM {uint64_t q[2][64];volatile uint32_t ready[2];};extern VM tglVM;
extern void *current_thread();extern void tglCSBFormatRecent(unsigned);
extern void fakePanic(const char *,const char *,...);
#define PANIC(...) fakePanic(__VA_ARGS__)
#include "fatal.inc"
void run(const char *reason,const uint32_t *entry,void *streamer,unsigned engine){tglHostCSBFatal(reason,entry,streamer,engine);}
#ifdef WEX_FATAL_RUNTIME
Host tglHost;
Log tglFatalLogStorage{};
VM tglVM{};
bool Log::claim(){return true;}
void *current_thread(){return reinterpret_cast<void *>(uintptr_t{7});}
void tglCSBFormatRecent(unsigned){}
void fakePanic(const char *,const char *,...){}
int main(){
 auto &r=tglHost.csb[0];r.q[1]=7;r.q[2]=42;
 for(unsigned i=45;i<51;++i)r.q[i]=i;
 __atomic_store_n(&r.ready,1U,__ATOMIC_RELEASE);tglHost.csbs=1;
 const uint32_t entry[2]{};
 run("test",entry,reinterpret_cast<void *>(uintptr_t{42}),0);
 TEST_REQUIRE(std::strstr(tglFatalLogStorage.bytes.csb.trail,"done=0 handler=0 post=0,0,0,0"));
 __atomic_store_n(&r.q[51],1ULL,__ATOMIC_RELEASE);
 run("test",entry,nullptr,0);
 TEST_REQUIRE(std::strstr(tglFatalLogStorage.bytes.csb.trail,"done=1 handler=45 post=2f,30,31,32"));
 puts("PASS CSB fatal formatter: unpublished and published return fields");
}
#endif

#undef uint64_t
