#include "kern_display13_fb_memory.hpp"
#include "kern_display13_fb_irq.hpp"
#include "kern_display13_retirement.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
#include <fstream>
#include <iterator>
#include <sys/mman.h>
#include <map>
#include <cstdlib>
#undef assert
#define assert(condition) do { if (!(condition)) { \
 std::fprintf(stderr,"retirement contract failed at %s:%d: %s\n",__FILE__,__LINE__,#condition);std::abort(); \
} } while(false)
using IORecursiveLock=int;using IOLock=int;
using IOSimpleLock=int;
static int controllerMutex,fbMutex,ownerMutex,retireMutex,irqMutex;
static unsigned ctlDepth,fbDepth,ownerDepth,retireDepth,irqDepth;
void IORecursiveLockLock(int *m){
 if(m==&controllerMutex){assert(ctlDepth||!fbDepth);++ctlDepth;}
 else if(m==&retireMutex){assert(ctlDepth&&fbDepth&&!ownerDepth);++retireDepth;}
 else {assert(m==&fbMutex&&ctlDepth&&!ownerDepth);++fbDepth;}
}
void IORecursiveLockUnlock(int *m){auto &depth=m==&controllerMutex?ctlDepth:m==&retireMutex?retireDepth:fbDepth;assert(depth);--depth;}
void IOLockLock(int*){assert(!ownerDepth);++ownerDepth;}void IOLockUnlock(int*){assert(ownerDepth);--ownerDepth;}
bool IOSimpleLockLockDisableInterrupt(int *m){assert(m==&irqMutex&&ownerDepth&&!irqDepth);++irqDepth;return true;}
void IOSimpleLockUnlockEnableInterrupt(int *m,bool saved){assert(m==&irqMutex&&saved&&irqDepth==1);--irqDepth;}
struct OSObject {void **table;unsigned size,refs;OSObject *getMetaClass(){return this;}unsigned getClassSize(){return size;}
 void retain(){++refs;}void release(){assert(refs);--refs;}};
using IOService=OSObject;
struct IORegistryEntry {static IORegistryEntry *getRegistryRoot(){static IORegistryEntry r;return &r;}
 template<class... T>void setProperty(T...) {}};
#define FunctionCast(f,p) reinterpret_cast<decltype(&f)>(p)
#define OSSafeReleaseNULL(p) do{if(p){p->release();p=nullptr;}}while(0)
constexpr uint32_t kIOReturnNotReady=0xe00002d8;
namespace Display13FBTopology {bool multiOutputWiring(unsigned w){return w!=0;}}
namespace TGLFBBinding {enum class Status {Unavailable,Complete};struct Readout {Status status{};unsigned pipe{},ddi{};};}
namespace Display13WM {enum class Status {Unavailable,Complete};}
namespace Display13DBUF {
 enum class Status {Complete,Conflict};struct State {bool faulted{};unsigned selected{},consumers{},unretired{},updating{};};
 static bool refuseDetach;static unsigned detachCalls;
 template<class IO>Status detach(IO&,State&,unsigned){++detachCalls;return refuseDetach?Status::Conflict:Status::Complete;}
 template<class IO>Status stopPipe(IO&,State&,unsigned);
}
struct Pipe {IOService *memoryFramebuffer{};uintptr_t publishedScanout{};bool destroyingPath{};
 uintptr_t scanoutIRQFramebuffer{},scanoutIRQRecord{},scanoutSetupOwner{},scanoutSetupToken{};
 uint64_t scanoutIRQBase{};uint32_t scanoutIRQSlot{};bool scanoutIRQValid{};
 int powerPath{};Display13FBMemory::Readout memory;Display13FBMemory::SurfaceReadout scanout;
 uint64_t watermarkClockHz{};unsigned wmPending{};bool wmProgramming{},wmCommitting{};uintptr_t setupThread{};
 struct Program {Display13WM::Status status{};}wmProgram[2],wmLatch;};
struct Power {int *lock{};IOService *controller{};void *map{};bool memoryFaulted{},clockFaulted{};
 void *firmwareLink{}; Display13FBMemory::Readout firmwarePlane;
 struct Bridge {struct {bool faulted{};}state;unsigned forgotten{};bool forgetBootPath(uintptr_t){++forgotten;return true;}}bridge;
 Pipe pipe[3];Display13DBUF::State dbuf;volatile uint32_t nativeScanoutBlocked{};}display13FBPower;
struct {IORecursiveLock *retireLock{};struct Slot{IOService *framebuffer{};void *buffer{};}slot[3];}display13FBSysMem;
struct {IOSimpleLock *lock{};uintptr_t base{};unsigned admittedPipes{},blockedPipes{},handlers{},softwareHandlers{};
 bool quiescing{};Display13FBIRQ::State state;}display13FBIRQ;
struct IRQRegisters {std::map<uint32_t,uint32_t> values;std::vector<uint32_t>writes;}irqRegisters;
struct Display13FBIRQIO {
 uintptr_t base;
 bool readable(uint32_t reg){return base&&irqRegisters.values.count(reg);}
 uint32_t read(uint32_t reg){assert(irqDepth&&ownerDepth&&readable(reg));return irqRegisters.values.at(reg);}
 void write(uint32_t reg,uint32_t value){
  assert(irqDepth&&ownerDepth&&readable(reg));irqRegisters.writes.push_back(reg);auto &stored=irqRegisters.values.at(reg);
  for(unsigned p=0;p<3;++p){
   if(reg==Display13FBIRQ::PipeIIR(p)){stored&=~value;return;}
   for(unsigned d=0;d<3;++d)if(reg==Display13FBIRQ::DSBInterrupt(p,d)){stored=(value&~15U)|((stored&15U)&~value);return;}
  }
  stored=value;
 }
};
struct Display13FBDBUFIO {void *map;};
namespace Display13DBUF {
 template<class IO>Status stopPipe(IO&,State &s,unsigned pipe){
  assert(ownerDepth&&retireDepth&&!irqDepth&&!(display13FBIRQ.state.active&(1U<<pipe)));
  s.consumers=s.unretired=0;return Status::Complete;
 }
}
void adlnFault(bool &fault,unsigned){fault=true;}
void adlnPublishMemory(const char*,unsigned,void*,size_t){}
void *current_thread(){return reinterpret_cast<void*>(uintptr_t(1));}
bool dsiPendingTarget(IOService*){return false;}
uintptr_t dsiLogicalSurface(IOService*){return 0;}
uintptr_t display13FBExpectedOwner(IOService*){return 0;}
bool adlnSharedBinding(IOService*,void*){return false;}
bool adlnIRQOwner(IOService *c){return c==display13FBPower.controller&&display13FBIRQ.lock==&irqMutex;}
void adlnIRQCache(IOService*,Display13FBIRQIO&){assert(irqDepth&&ownerDepth);}
static unsigned failure,memoryCalls,pathCalls,postCalls,transactionStops,allocCalls,nativeFreeCalls;
static uintptr_t backing=0x1234000;
Display13FBMemory::Readout display13FBInspectMemory(IOService*,bool,unsigned,bool);
struct XE {
 bool display13FramebufferRequested=true;struct Wiring{unsigned value=0x78,dsi=0;operator unsigned()const{return value;}Wiring &operator=(unsigned v){value=v;return *this;}}adlnOutputWiring;void *adlnPlatform{};
 bool display13FBLifecycleHooksReady=true;
 uintptr_t orgAlderLakeNFreePath{},orgDisplay13FreeResources{},orgDisplay13AllocateResources{},orgAlderLakeNScanoutFree{};
 bool disposeDSIPath(IOService*,OSObject*);
 static bool adlnFreeStoppedPipe(IOService*);
 static void wrapAlderLakeNScanoutFree(IOService*);
 static void wrapAlderLakeNFreePath(IOService*,OSObject*);
 static void drainDisplay13TCMode(unsigned ddi) {
  assert(ddi==3 && ctlDepth && !ownerDepth);
  assert(!display13FBPower.pipe[0].memoryFramebuffer && !display13FBPower.pipe[0].publishedScanout);
  assert(display13FBPower.nativeScanoutBlocked==2);
  assert(!display13FBPower.pipe[0].scanoutIRQValid);
  assert(!display13FBPower.pipe[0].scanoutSetupOwner);
  assert(!display13FBPower.pipe[0].scanoutSetupToken);
 }
 static uint32_t releaseDisplay13Path(IOService*,OSObject*),retireDisplay13Paths(void*),wrapDisplay13FreeResources(void*);
 static bool display13RetirementHealthy(),wrapDisplay13AllocateResources(void*),retireDisplay13Controller(void*);
}state,*callbackXE=&state;
template<class T>void put(void*p,unsigned off,T value){memcpy(static_cast<uint8_t*>(p)+off,&value,sizeof(value));}
TGLFBBinding::Readout adlnInspectPathBinding(IOService*f,OSObject*p,void*,unsigned){
 const auto pipe=Display13FBMemory::boundPipe(display13FBPower.pipe,f);
 if(!p||Display13FBMemory::field<void*>(p,0x32b0)!=f)return {};
 return {TGLFBBinding::Status::Complete,pipe,3};
}
bool dsiLifecycleTarget(IOService*,OSObject*){return true;}
// FUNCTIONS
Display13FBMemory::Readout display13FBInspectMemory(IOService *fb,bool,unsigned pipe,bool publish){
 assert(ownerDepth&&retireDepth&&fbDepth&&fb==display13FBPower.pipe[pipe].memoryFramebuffer);
 assert(!publish); // The stopped-free caller must still finalize a failed proof.
 ++memoryCalls;auto &c=display13FBPower;Display13FBMemory::Readout r;
 // Only the GGTT inspection result is modeled; its production finalizer runs below.
 r.status=failure==1?Display13FBMemory::Status::PTE:Display13FBMemory::Status::Complete;
 // INSPECTION_FINALIZER
 finish();return r;
}
alignas(16) static uint8_t ctl[0x1c20],fb[0x4b90],peer[0x4b90],path[0x3730];
static unsigned (*agdc)(void*,void*);
static void *frame=fb;
void nativeScanoutFree(IOService*f){
 // This is only the allocator leaf. The extracted production retirement
 // function must publish refusal and withdraw its proof before calling us.
 assert(ctlDepth&&fbDepth&&retireDepth&&!ownerDepth&&!irqDepth);++nativeFreeCalls;
 assert(display13FBPower.nativeScanoutBlocked==3);
 assert(!display13FBPower.pipe[0].publishedScanout);
 assert(!display13FBPower.pipe[0].scanoutIRQValid);
 if(failure==2)return; // Native callback returned without releasing backing.
 put(f,0x4288,uint8_t(0xff));put(f,0x4348,uintptr_t(0));
}
void nativePath(IOService*f,OSObject*p){
 assert(ctlDepth&&fbDepth&&!ownerDepth);++pathCalls;
 assert(!Display13FBMemory::field<uintptr_t>(f,0x4348));
 assert(display13FBPower.nativeScanoutBlocked==3);
 assert(!display13FBPower.pipe[0].scanoutIRQValid);
 if(failure==4)return; // no progress must terminate the enclosing native loop
 put(f,0x49e8,0U);put(f,0x49f0,static_cast<void*>(nullptr));
 put(p,0x3644,0U);put(p,0x32b0,static_cast<void*>(nullptr));put(p,0x3648,static_cast<void*>(nullptr));
}
unsigned dsiDisposals=0;bool dsiRefuse=false;
bool XE::disposeDSIPath(IOService *f,OSObject *p){
 assert(ctlDepth && fbDepth && !ownerDepth);++dsiDisposals;
 assert(display13FBPower.nativeScanoutBlocked==3);
 assert(!display13FBPower.pipe[0].scanoutIRQValid);
 if(dsiRefuse)return false;
 put(f,0x49e8,0U);put(f,0x49f0,uintptr_t(0));put(p,0x3644,0U);put(p,0x32b0,uintptr_t(0));put(p,0x3648,uintptr_t(0));
 return true;
}
void transactions(void*){assert(ctlDepth&&!fbDepth);++transactionStops;}
void disable(void*f,bool){assert(ctlDepth&&!fbDepth);put(path,0x3644,failure==5?2U:1U);}
void post(void*){assert(ctlDepth&&!fbDepth);++postCalls;}
void zero(void*p,size_t n){memset(p,0,n);}
void property(void*,const char*,const void*,unsigned){++postCalls;}
void syntheticFree(void*f){transactions(f);disable(f,false);if(XE::retireDisplay13Paths(f))return;
 post(f);post(f);post(f);post(f);put(f,0x1e7,uint8_t(0));}
unsigned syntheticAGDC(void*,void*){return XE::wrapDisplay13FreeResources(frame);}
bool allocate(void*){++allocCalls;return true;}
void hook(uint8_t*p,uintptr_t target){p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}
void call(uint8_t*m,unsigned at,unsigned target){assert(m[at]==0xe8);const int32_t d=target-(at+5);memcpy(m+at+1,&d,4);}
void setup(uintptr_t native){
 memset(ctl,0,sizeof(ctl));memset(fb,0,sizeof(fb));memset(peer,0,sizeof(peer));memset(path,0,sizeof(path));
 static void *table[82]{};table[0x288/8]=(void*)property;
 for(auto p:{ctl,fb,peer,path}){auto o=reinterpret_cast<OSObject*>(p);o->table=table;o->size=p==ctl?sizeof(ctl):p==path?sizeof(path):sizeof(fb);o->refs=1;}
 put(ctl,0x9b8,&controllerMutex);put(ctl,0xd5c,1U);put(ctl,0xd60,frame);
 put(ctl,0xDF5,uint8_t(3));put(ctl,0xDF4,uint8_t(0));put(ctl,0xDF0,0U);
 put(fb,0x1d0,static_cast<void*>(ctl));put(fb,0x4220,&fbMutex);put(fb,0x3fd8,int32_t(-1));
 put(fb,0x1e7,uint8_t(1));put(fb,0x49e8,failure==6?3U:1U);put(fb,0x49f0,static_cast<void*>(path));
 put(fb,0x4288,uint8_t(0xff));put(fb,0x4348,backing);
 put(path,0x32b0,frame);put(path,0x3648,static_cast<void*>(peer));put(path,0x3644,2U);
 display13FBPower={};auto &c=display13FBPower;c.lock=&ownerMutex;c.controller=reinterpret_cast<IOService*>(ctl);
 c.firmwareLink=peer;c.firmwarePlane.status=Display13FBMemory::Status::Complete;
 c.pipe[0].memoryFramebuffer=reinterpret_cast<IOService*>(fb);c.pipe[0].memoryFramebuffer->retain();c.pipe[0].publishedScanout=backing;
 c.pipe[0].scanout.status=Display13FBMemory::SurfaceStatus::Complete;c.pipe[0].scanout.record=backing;c.pipe[0].scanout.gpu=0x100000;
 put(fb,0x4330,uint32_t(c.pipe[0].scanout.gpu));
 c.pipe[1].memoryFramebuffer=reinterpret_cast<IOService*>(peer);c.pipe[1].publishedScanout=0x5678000;c.pipe[1].wmPending=7;
 c.pipe[1].scanoutIRQFramebuffer=reinterpret_cast<uintptr_t>(peer);c.pipe[1].scanoutIRQRecord=0x5678000;
 c.pipe[1].scanoutIRQBase=0x200000;c.pipe[1].scanoutIRQSlot=1;
 c.pipe[1].scanoutSetupOwner=reinterpret_cast<uintptr_t>(peer);c.pipe[1].scanoutSetupToken=0x1234;
 c.nativeScanoutBlocked=2; // Independent retained peer must never be cleared.
 display13FBSysMem={};display13FBSysMem.retireLock=&retireMutex;
 display13FBIRQ={};display13FBIRQ.admittedPipes=3;display13FBIRQ.lock=&irqMutex;display13FBIRQ.base=1;
 display13FBIRQ.state.begun=display13FBIRQ.state.enabled=true;
 display13FBIRQ.state.active=display13FBIRQ.state.configured=3;
 irqRegisters={};auto &registers=irqRegisters.values;
 registers[Display13FBIRQ::Driver]=0xFC0F;registers[Display13FBIRQ::Master]=Display13FBIRQ::Enable;
 for(unsigned p=0;p<3;++p){
  registers[0x70008+p*0x1000]=p==1?Display13FBIRQ::Enable:0;
  registers[0x60400+p*0x1000]=registers[0x70080+p*0x1000]=0;
  registers[Display13FBIRQ::PipeIIR(p)]=p==1?8U:0U;
  registers[Display13FBIRQ::PipeIIR(p)+4]=Display13FBIRQ::PipeOwned&~4U;
  registers[Display13FBIRQ::PipeIIR(p)-4]=~(Display13FBIRQ::PipeOwned&~4U);
  for(unsigned n=0;n<5;++n)registers[0x70180+p*0x1000+n*0x100]=0;
  for(unsigned d=0;d<3;++d){registers[Display13FBIRQ::DSBControl(p,d)]=0;registers[Display13FBIRQ::DSBInterrupt(p,d)]=0xF0000|(p==1?1U:0U);}
 }
 Display13DBUF::refuseDetach=failure==3;Display13DBUF::detachCalls=0;
 state={};state.orgAlderLakeNFreePath=(uintptr_t)nativePath;state.orgDisplay13FreeResources=native;
 state.orgDisplay13AllocateResources=(uintptr_t)allocate;
 state.orgAlderLakeNScanoutFree=(uintptr_t)nativeScanoutFree;
 memoryCalls=pathCalls=postCalls=transactionStops=allocCalls=nativeFreeCalls=0;
 IOLockLock(c.lock);
 display13FBUpdateScanoutProof(0,backing,Display13FBScanoutProof::Publish);
 IOLockUnlock(c.lock);
 assert(c.pipe[0].scanoutIRQValid && c.pipe[0].scanoutIRQFramebuffer==reinterpret_cast<uintptr_t>(fb));
 assert(c.pipe[0].scanoutIRQRecord==backing && c.pipe[0].scanoutIRQBase==0x100000 && c.pipe[0].scanoutIRQSlot==0xFF);
}
int main(int argc,char**argv){
 uint8_t *image=nullptr;size_t bytes=0;uintptr_t native=(uintptr_t)syntheticFree;agdc=syntheticAGDC;
 if(argc==2){
  std::ifstream file(argv[1],std::ios::binary);std::vector<uint8_t>b((std::istreambuf_iterator<char>(file)),{});
  const auto cave=unsigned((b.size()+4095)&~4095ULL);bytes=cave+4096;
  image=(uint8_t*)mmap(nullptr,bytes,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANON,-1,0);assert(image!=MAP_FAILED);memcpy(image,b.data(),b.size());
  using namespace Display13Retirement;
  assert(!memcmp(image+Loop,Before,sizeof(Before)));assert(!memcmp(image+ReleaseCall,ReleaseBefore,sizeof(ReleaseBefore)));
  uint8_t patched[sizeof(Before)];patch(patched,(uintptr_t)XE::retireDisplay13Paths);memcpy(image+Loop,patched,sizeof(patched));
  memcpy(image+ReleaseCall,ReleaseAfter,sizeof(ReleaseAfter));
  // NATIVE_HOOKS
  hook(image+cave,(uintptr_t)XE::wrapDisplay13FreeResources);call(image,ReleaseCall,cave);
  hook(image+cave+32,(uintptr_t)zero);call(image,0x67f5e,cave+32);
  native=(uintptr_t)(image+0x67e8e);agdc=(decltype(agdc))(image+0x6ba08);
 }
 for(failure=0;failure<7;++failure){
  setup(native);const auto peerBefore=display13FBPower.pipe[1];unsigned handle=1;
  auto result=agdc(ctl,&handle);assert(result==(failure?kIOReturnNotReady:0U));
  assert(!ctlDepth&&!fbDepth&&!ownerDepth&&!retireDepth&&!irqDepth&&transactionStops==1);
  assert(display13FBPower.pipe[1].memoryFramebuffer==peerBefore.memoryFramebuffer&&display13FBPower.pipe[1].publishedScanout==peerBefore.publishedScanout&&display13FBPower.pipe[1].wmPending==7);
  const auto &peerAfter=display13FBPower.pipe[1];
  assert(peerAfter.scanoutIRQFramebuffer==peerBefore.scanoutIRQFramebuffer && peerAfter.scanoutIRQRecord==peerBefore.scanoutIRQRecord);
  assert(peerAfter.scanoutIRQBase==peerBefore.scanoutIRQBase && peerAfter.scanoutIRQSlot==peerBefore.scanoutIRQSlot);
  assert(peerAfter.scanoutIRQValid==peerBefore.scanoutIRQValid && peerAfter.scanoutSetupOwner==peerBefore.scanoutSetupOwner && peerAfter.scanoutSetupToken==peerBefore.scanoutSetupToken);
  // Inspection failure withdraws proof even with publish=false, without
  // releasing the retained backing or reaching the native allocator/path.
  if(failure==1){
   assert(memoryCalls==1 && nativeFreeCalls==0 && pathCalls==0);
   assert(display13FBPower.nativeScanoutBlocked==3);
   assert(!display13FBPower.pipe[0].publishedScanout && !display13FBPower.pipe[0].scanoutIRQValid);
   assert(display13FBPower.pipe[0].memoryFramebuffer==reinterpret_cast<IOService*>(fb));
   assert(display13FBIRQ.admittedPipes&1U);
  }
  // Native allocator no-progress is separate: its callback ran after withdrawal.
  if(failure==2)assert(memoryCalls==1 && nativeFreeCalls==1 && pathCalls==0);
  // DDB refusal and absent path progress keep refusal; completed retirement clears A.
  static constexpr unsigned expectedBlocked[]={2,3,3,3,3,2,2};
  assert(display13FBPower.nativeScanoutBlocked==expectedBlocked[failure]);
  if(failure<=4)assert(!display13FBPower.pipe[0].scanoutIRQValid);
  if(failure){
   assert(!postCalls&&Display13FBMemory::field<unsigned>(fb,0x49e8)==(failure==6?3U:1U));
   assert(Display13FBMemory::field<void*>(path,0x32b0)==fb&&Display13FBMemory::field<void*>(path,0x3648)==peer);
   assert(!XE::wrapDisplay13AllocateResources(fb)&&!allocCalls);
   assert(!XE::retireDisplay13Controller(ctl));
   if(failure<=2)assert(Display13FBMemory::field<uintptr_t>(fb,0x4348)==backing&&!pathCalls);
   if(failure==3)assert(!Display13FBMemory::field<uintptr_t>(fb,0x4348)&&!pathCalls); // partial backing release
  }else{
   assert(!display13FBPower.firmwareLink && display13FBPower.firmwarePlane.status==Display13FBMemory::Status::Unavailable);
   assert(postCalls==4&&pathCalls==1&&!Display13FBMemory::field<unsigned>(fb,0x49e8));
   assert(!display13FBPower.pipe[0].memoryFramebuffer&&!(display13FBIRQ.admittedPipes&1));
   assert(XE::wrapDisplay13AllocateResources(fb)&&allocCalls==1);
  }
 }
 // Final retirement ends the old setup authority. A later allocation can use
 // the same framebuffer address; its distinct stack token must survive End
 // from the still-active old setup frame. Allocation itself is modeled here.
 for(bool sameFramebuffer:{false,true}) {
  failure=0;setup(native);uint64_t oldRecord[2]{},newRecord[2]{};
  const auto oldOwner=reinterpret_cast<uintptr_t>(fb);
  const auto oldToken=reinterpret_cast<uintptr_t>(oldRecord),newToken=reinterpret_cast<uintptr_t>(newRecord);
  IOLockLock(display13FBPower.lock);
  assert(display13FBUpdateScanoutProof(0,oldOwner,Display13FBScanoutProof::BeginSetup,nullptr,oldToken)==reinterpret_cast<IOService*>(fb));
  IOLockUnlock(display13FBPower.lock);
  assert(!XE::wrapDisplay13FreeResources(fb));
  assert(!display13FBPower.pipe[0].scanoutIRQValid && !display13FBPower.pipe[0].scanoutSetupOwner && !display13FBPower.pipe[0].scanoutSetupToken);
  alignas(16) uint8_t replacement[sizeof(fb)]{};
  auto next=reinterpret_cast<IOService*>(sameFramebuffer?fb:replacement);
  if(!sameFramebuffer){next->size=sizeof(replacement);next->refs=1;}
  next->retain();put(next,0x4288,uint8_t(0xFF));put(next,0x4348,uintptr_t(0x3334000));put(next,0x4330,uint32_t(0x500000));
  IOLockLock(display13FBPower.lock);auto &p=display13FBPower.pipe[0];
  p.memoryFramebuffer=next;p.scanout.status=Display13FBMemory::SurfaceStatus::Complete;p.scanout.record=0x3334000;p.scanout.gpu=0x500000;
  assert(display13FBUpdateScanoutProof(0,reinterpret_cast<uintptr_t>(next),Display13FBScanoutProof::BeginSetup,nullptr,newToken)==next);
  display13FBUpdateScanoutProof(0,p.scanout.record,Display13FBScanoutProof::Publish);
  assert(p.scanoutIRQValid && p.scanoutIRQFramebuffer==reinterpret_cast<uintptr_t>(next) && p.scanoutIRQRecord==0x3334000);
  display13FBUpdateScanoutProof(0,oldOwner,Display13FBScanoutProof::EndSetup,nullptr,oldToken);
  assert(p.scanoutSetupOwner==reinterpret_cast<uintptr_t>(next) && p.scanoutSetupToken==newToken);
  display13FBUpdateScanoutProof(0,reinterpret_cast<uintptr_t>(next),Display13FBScanoutProof::EndSetup,nullptr,newToken);
  assert(!p.scanoutSetupOwner && !p.scanoutSetupToken);
  assert(display13FBUpdateScanoutProof(0,0,Display13FBScanoutProof::Retire)==next);
  assert(!p.scanoutIRQValid && !p.memoryFramebuffer && !(display13FBIRQ.admittedPipes&1));
  IOLockUnlock(display13FBPower.lock);next->release();
 }
 failure=0;setup(native);
 // Unretired peer ownership prevents pool destruction even after this path
 // completes. Clear only that synthetic peer for the empty-controller case.
 assert(!XE::retireDisplay13Controller(ctl));assert(pathCalls==1);
 display13FBPower.pipe[1]={};assert(XE::retireDisplay13Controller(ctl));assert(pathCalls==1);
 // DSI selected at the real release boundary must never fall through to the
 // normal audio/DDI cleanup body, including when its dedicated disposal fails.
 setup(native);state.adlnOutputWiring.dsi=1;dsiRefuse=true;dsiDisposals=0;
 assert(XE::wrapDisplay13FreeResources(fb)==kIOReturnNotReady && dsiDisposals==1 && !pathCalls && !postCalls);
 assert(Display13FBMemory::field<void*>(path,0x32b0)==fb && display13FBPower.pipe[0].memoryFramebuffer==reinterpret_cast<IOService*>(fb));
 assert(display13FBPower.nativeScanoutBlocked==3);
 assert(!display13FBPower.pipe[0].scanoutIRQValid);
 setup(native);state.adlnOutputWiring.dsi=1;dsiRefuse=false;dsiDisposals=0;
 assert(!XE::wrapDisplay13FreeResources(fb) && dsiDisposals==1 && !pathCalls && postCalls==4);
 assert(!display13FBPower.pipe[0].memoryFramebuffer);
 assert(display13FBPower.nativeScanoutBlocked==2);
 assert(!display13FBPower.pipe[0].scanoutIRQValid);
 setup(native);state.display13FramebufferRequested=false;display13FBPower.memoryFaulted=true;
 assert(XE::display13RetirementHealthy()&&XE::retireDisplay13Controller(nullptr)); // other backends unchanged
 if(image)munmap(image,bytes);
 puts("PASS production adlnFreeStoppedPipe: refusal published before allocator/path disposal, actual IRQ parking, retained peer, partial failures and final identity clear");
 puts("PASS scanout IRQ proof: real publication invalidated before allocator/disposal, final retirement ends setup authority, old tokens cannot end replacement or same-FB setup");
 puts("PASS D13 production path/loop/return: memory refusal, native allocator no-progress, DDB refusal after partial release, no path progress, active path, excess count, AGDC error, allocation/pool blocking, peer preservation and success");
}
