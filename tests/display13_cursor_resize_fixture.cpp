#include "kern_display13_fb_memory.hpp"
#include "kern_display13_dbuf.hpp"
#include "kern_display13_wm.hpp"
#include "kern_sleepable_delay.hpp"
#include "kern_tgl_fb_binding.hpp"
#include "test_check.hpp"
#include <map>
#include <string>
#include <vector>
#include <cstdio>
using IOLock=int;
static unsigned locks;
void IOLockLock(int*){TEST_REQUIRE(!locks);++locks;}
void IOLockUnlock(int*){TEST_REQUIRE(locks);--locks;}
static void *writerAccess;
struct OSObject {unsigned size;OSObject *getMetaClass(){return this;}unsigned getClassSize(){return this==writerAccess?0x68:size;}};
using IOService=OSObject;
struct Map {
 std::map<uint32_t,uint32_t> r;
 std::vector<uint32_t> mmio;
 uintptr_t getVirtualAddress(){return (uintptr_t)mmio.data();}
 unsigned getLength(){return 0x1000000;}
};
using IOMemoryMap=Map;
using mach_vm_address_t=uintptr_t;
using IORecursiveLock=int;
void IORecursiveLockLock(int *lock){TEST_REQUIRE(!*lock);++*lock;}
void IORecursiveLockUnlock(int *lock){TEST_REQUIRE(*lock);--*lock;}
bool adlnWriterMappingBound(){return true;}
struct Display13FBDBUFIO {
 Map *map;
 uint32_t read(uint32_t reg){return map->mmio.empty()?map->r.at(reg):map->mmio.at(reg/4);}
 bool readable(uint32_t reg){return reg<map->getLength();}
 void delayUs(unsigned){}
 void write(uint32_t reg,uint32_t value){
  // Model DBUF slice power acknowledgements.
  map->mmio.at(reg/4)=(value&~(1U<<30))|((value>>1)&(1U<<30));
 }
};
static unsigned selectedPipe;
struct Pipe {IOService *memoryFramebuffer{};uint64_t watermarkClockHz{};Display13WM::Plan wm[2];
 TGLFBBinding::PublishedPath powerPath;
 volatile uintptr_t publishedScanout{};
 Display13WM::Latch wmLatch;bool destroyingPath{};
 bool wmProgramming{},wmCommitting{},wm0Only[2]{};unsigned wmPending{};
 uint32_t wmSurface[2]{};Display13WM::Program wmProgram[2];
};
struct Power {
 Display13Transcoder::Bindings transcoders;uint64_t wmGeometryScratch[64]{};
 void *access{};struct {uint64_t nativeHz(){return 800000000;}} clock;
 int *lock{};IOService *controller{};Map *map{};
 bool engineEnabled{},clockFaulted{},memoryFaulted{},watermarkFaulted{};
 struct {struct {bool faulted{};}state;}bridge;
 Display13DBUF::State dbuf;Display13WM::Latency latency;Pipe pipe[3];
}display13FBPower;
struct IORegistryEntry {
 std::map<std::string,std::vector<uint8_t>> records;
 static IORegistryEntry *getRegistryRoot(){static IORegistryEntry root;return &root;}
 void setProperty(const char *name,const void *p,unsigned size){records[name]=std::vector<uint8_t>((const uint8_t*)p,(const uint8_t*)p+size);}
 void *getProperty(const char *name){return records.count(name)?this:nullptr;}
};
uintptr_t display13FBExpectedOwner(void*){return 0;}
uintptr_t dsiLogicalSurface(const void*){return 0;}
void adlnFault(bool &f,unsigned,unsigned=0){f=true;}
struct XE {
  bool display13FBWatermarkHooksReady=true;void *adlnPlatform{};Display13OutputWiring adlnOutputWiring;
 uintptr_t adlnAdjustPixelClock{},adlnWMWrite32{},adlnWMPrepareTrigger{},adlnWMArmUpdate{};
 bool dsiFirstWakeLatch{};
 uintptr_t orgDisplay13WMArmUpdate{};
 static void wrapDisplay13WMArmUpdate(IOService*);
 static void display13WMArmUpdate(IOService*);
 static Display13WM::Latch adlnVerifyWMLatch(IOService*,uint64_t,uint64_t);
 static void adlnWMEnable(OSObject*,bool,bool);
 static bool dsiSharedWriterStopped(void*,unsigned){return false;}
 static void adlnWMSetup(OSObject*,OSObject*,bool);
}state,*callbackXE=&state;
static bool expectCursor=true;
uint64_t adjust(void*,void*,void*,bool cursor,void*){
 TEST_REQUIRE(cursor==expectCursor);
 return 135255000;
}
template<class T>void put(void *p,unsigned off,T v){memcpy((uint8_t*)p+off,&v,sizeof(v));}

struct Display13FBClockIO{Map* m;};
unsigned display13ClockVariant(){return 0;}
namespace Display13Clock{auto read(Display13FBClockIO&,unsigned){return display13FBPower.clock;}}
unsigned long long elapsed=0;
void clock_get_uptime(uint64_t* t){*t=elapsed;}
void absolutetime_to_nanoseconds(uint64_t t,uint64_t* ns){*ns=t*1000;}
unsigned mode;
void IOSleep(unsigned ms){
 elapsed+=ms*1000;
 auto &r=display13FBPower.map->mmio;
 TEST_REQUIRE(locks);
 r[0x71040/4]++;
 if(mode!=2)r[0x70040/4]++;
}
void IODelay(unsigned us){TEST_REQUIRE(locks);elapsed+=us;}
// PRODUCTION_BINDING
void adlnPublishMemory(const char*,unsigned,void*,unsigned,bool=false){}
bool display13TraceEnabled=false;
namespace Display13Color{unsigned observationRegister(unsigned,unsigned r){return r;}}
#define arrsize(a) (sizeof(a)/sizeof(a[0]))
bool dsiModeTarget(IOService*){return false;}
bool dsiPendingTarget(IOService*){return false;}
struct {OSObject *pipe;}dsiPendingBacking;
bool adlnObserveScanoutPixels(unsigned,uint64_t*){return false;}
void native(IOService* fb){
 auto &c=display13FBPower;
 TEST_REQUIRE(!locks);
 auto path=Display13FBMemory::singlePath<void*>(fb);
 TEST_REQUIRE(Display13FBMemory::field<uint32_t>(path,0x35f0)==2);
 put(path,0x35f0,0U);
 if(mode==3)c.map->mmio[0x700AC/4]=0;
 if(mode==4)c.map->mmio[0x70140/4]^=1U;
}
#define FunctionCast(a,b) reinterpret_cast<decltype(&a)>(b)

// PRODUCTION_SETUP
alignas(16) static uint8_t ctl[0x1c20],fb[0x4b90],path[0x3730],plane[0x1c8],port[0x580],access[0x68];
alignas(16) static uint8_t platform[Display13FBTopology::Bytes],donorPlatform[Display13FBTopology::Bytes];
static int mutex;
void setup(Map &map,unsigned pipe,uint32_t oldControl,uint32_t width){
 memset(ctl,0,sizeof(ctl));memset(fb,0,sizeof(fb));memset(path,0,sizeof(path));memset(plane,0,sizeof(plane));
 memset(port,0,sizeof(port));memset(access,0,sizeof(access));memset(platform,0,sizeof(platform));memset(donorPlatform,0,sizeof(donorPlatform));
 ((OSObject*)ctl)->size=sizeof(ctl);((OSObject*)fb)->size=sizeof(fb);
 ((OSObject*)path)->size=sizeof(path);((OSObject*)plane)->size=sizeof(plane);
 ((OSObject*)port)->size=sizeof(port);
 selectedPipe=pipe;display13FBPower={};auto &c=display13FBPower;
 c.lock=&mutex;c.controller=(IOService*)ctl;c.map=&map;c.engineEnabled=true;c.dbuf.begun=true;
 c.pipe[pipe].memoryFramebuffer=(IOService*)fb;
 c.access=writerAccess=access;
 // FB index, pipe and physical DDI deliberately differ. Use the donor's
 // object relationships and actual topology adapter before WM preparation.
 const auto fbIndex=(pipe+2)%3,ddi=(pipe+1)%3;
 const uint32_t property[]={1,7,1,2,3};
 state.adlnOutputWiring=TGLHDMIWiring::fromProperty(property,sizeof(property));
 donorPlatform[0x12]=9;const uint32_t panel[]={0,0,0,0,2,0x18};memcpy(donorPlatform+0x20,panel,sizeof(panel));
 for(unsigned d=1;d<9;++d){const uint32_t record[]={d,d+1,1,0,0x400,0x201};memcpy(donorPlatform+0x20+24*d,record,sizeof(record));}
 TEST_REQUIRE(Display13FBTopology::apply(platform,sizeof(platform),donorPlatform,state.adlnOutputWiring));
 state.adlnPlatform=platform;
 put(fb,0x1D0,(void*)ctl);put(fb,0x1DC,fbIndex);put(ctl,0xD5C,3U);put(ctl,0xD60+8*fbIndex,(void*)fb);
 put(ctl,0xC40,(void*)access);put(fb,0x4A40,(void*)access);
 put(path,0x32B0,(void*)fb);put(path,0x32C8,(void*)plane);put(path,0x3640,pipe);put(path,0x3648,(void*)port);
 put(port,0x120,ddi);put(port,0x548,(void*)(platform+0x20+24*ddi));
 put(plane,0x68,(void*)fb);put(plane,0x70,(void*)path);put(plane,0x90,(void*)access);
 put(plane,0x78,pipe);put(plane,0x7C,pipe*5);put(ctl,0xF58+8*(pipe*5),(void*)plane);
 put(plane,0x98,0x70180U+0x1000*pipe);put(plane,0xA0,0x7027CU+0x1000*pipe);put(plane,0xA4,0x7017CU+0x1000*pipe);
 put(fb,0x3FD8,int32_t(-1));put(fb,0x49E8,1U);put(fb,0x49F0,(void*)path);
 const auto binding=adlnInspectPathBinding((IOService*)fb,(OSObject*)path,platform,state.adlnOutputWiring);
 TEST_REQUIRE(binding.status==TGLFBBinding::Status::Complete && binding.framebuffer==fbIndex && binding.pipe==pipe && binding.ddi==ddi);
 TEST_REQUIRE(TGLFBBinding::publish(c.pipe[pipe].powerPath,(uintptr_t)fb,(uintptr_t)path,binding,pipe));
 c.dbuf.pipe[pipe].cursor=pipe?Display13DBUF::Range{2048,2088}:Display13DBUF::Range{0,40};
 c.latency=Display13WM::decodeLatency(0x63503300,0x00909090,30);
 TEST_REQUIRE(c.latency.status==Display13WM::Status::Complete);
 put(plane,0x68,(IOService*)fb);put(plane,0x100,0x94001000U);
 put(fb,0x4278,width);put(path,0x13A,uint16_t(1125));
 map.r={{0x45404,0xFC0F},{0x45004,8},{0x70080+0x1000*pipe,oldControl}};
 state.adlnAdjustPixelClock=(uintptr_t)adjust;IORegistryEntry::getRegistryRoot()->records.clear();
}
static unsigned writes;
static void writer(void*,uint64_t reg,uint32_t v){
 const auto local=reg-4096*selectedPipe;
 TEST_REQUIRE(locks && ((local>=0x70140 && local<=0x70168) || (local>=0x70240 && local<=0x70268)));
 display13FBPower.map->mmio[reg/4]=v;++writes;
}
static void trigger(void *p,uint32_t reg,uint32_t value,uint32_t tag){
 const auto local=reg-4096*selectedPipe;
 TEST_REQUIRE(!locks && p==path && (local==0x70084 || local==0x7019C));
 const auto i=Display13FBMemory::field<uint32_t>(path,0x35f0);
 TEST_REQUIRE(i<2);
 put(p,0x32f0+12*i,reg);put(p,0x32f4+12*i,value);put(p,0x32f8+12*i,tag);put(p,0x35f0,i+1);
}
static void bindWriter(Map &map,int &guard){
  alignas(16) static uint8_t vt[0x138]={};
  display13FBPower.access=writerAccess=access;
  // The donor uses a vtable pointer at offset zero. The fixture models
  // getMetaClass independently of those bytes.
  put(access,0,(void*)vt);put(access,0x50,map.getVirtualAddress());put(access,0x60,map.getLength());
  put(vt,0x130,(uintptr_t)writer);
  state.adlnWMWrite32=(uintptr_t)writer;state.adlnWMPrepareTrigger=(uintptr_t)trigger;
  state.orgDisplay13WMArmUpdate=(uintptr_t)native;
  put(fb,0x4220,&guard);put(plane,0x70,(void*)path);
}
// The donor drops the display owner lock across a primary DBUF update.
// Program a cursor under a different FB mutex during that window.
static void concurrentCursor(){
 for(unsigned p=0;p<3;++p)for(unsigned mask=0;mask<8;++mask){
  Map map;setup(map,p,0x10000027,64);
  auto &c=display13FBPower;c.dbuf.updating=mask;
  map.mmio.resize(0x1000000/4);
  for(auto pair:map.r)map.mmio[pair.first/4]=pair.second;
  map.mmio[(0x7017c+4096*p)/4]=0x270000;
  int guard=0;bindWriter(map,guard);
  writes=0;
  XE::adlnWMEnable((OSObject*)plane,false,true);
  const bool own=mask&(1U<<p);
  TEST_REQUIRE(!guard && !locks && c.dbuf.updating==mask && c.watermarkFaulted==own);
  TEST_REQUIRE(writes==(own?0:9) && c.pipe[p].wmPending==(own?0:2));
  TEST_REQUIRE(Display13FBMemory::field<unsigned>(path,0x35f0)==unsigned(!own));
 }
}
// A full primary + cursor flush on A while B expands its primary across
// two slices. The old B range and its pending extension both stay powered.
// Modes: serial, concurrent, peer-only frame, delayed live, stale WM, self busy.
static void concurrentLatch(){
 // Keep the original fallback and replay the same physical clock as either
 // a 1-PPC or 2-PPC donor rate through the extracted production helper.
 for(unsigned clockSource=0;clockSource<3;++clockSource)for(mode=0;mode<6;mode++){
  Map map;setup(map,0,0x10000027,64);
  put(path,0x118,clockSource ? uint64_t(135255000)/(clockSource==2?2:1) : uint64_t(0));
  put(fb,0x425C,uint8_t(clockSource==2));
  TEST_REQUIRE(display13BasePipePixelHz(fb,path)==(clockSource?135255000U:0U));
  auto &c=display13FBPower;auto &s=c.dbuf;auto &r=map.mmio;
  r.resize(0x1000000/4);
  for(auto pair:map.r)r[pair.first/4]=pair.second;
  r[0x70008/4]=0xC0000000;r[0x70180/4]=0x84000000;r[0x70190/4]=(767<<16)|1023;
  r[0x7019C/4]=r[0x701AC/4]=0x2000000;r[0x70084/4]=r[0x700AC/4]=0x100000;
  r[0x60000/4]=1125U<<16;r[0x6000c/4]=999U<<16;
  r[0x45270/4]=67;
  r[0x4438c/4]=0x1c000700;
  r[0x7027c/4]=0x07ff0028;r[0x7017c/4]=0x270000;
  r[0x45008/4]=r[0x44fe8/4]=0xc0000000;
  s={};Display13FBDBUFIO io{&map};using namespace Display13DBUF;
  TEST_REQUIRE(begin(io,s,0)==Status::Complete);
  TEST_REQUIRE(bindOffPipe(io,s,1)==Status::Complete);
  TEST_REQUIRE(preparePrimary(io,s,40,2047,0)==Status::Complete);
  TEST_REQUIRE(finishPrimary(io,s,0)==Status::Complete);
  TEST_REQUIRE(preparePrimary(io,s,2088,2700,1)==Status::Complete);
  r[0x7127c/4]=0x28c0028;
  TEST_REQUIRE(finishPrimary(io,s,1)==Status::Complete);
  TEST_REQUIRE(preparePrimary(io,s,2088,4095,1)==Status::Complete);
  TEST_REQUIRE(s.updating==2&&s.pipe[1].unretired==4&&s.powered==15&&s.pipe[0].unretired==3);
  if(!mode){
   r[0x7127c/4]=0x07ff0028;
   TEST_REQUIRE(finishPrimary(io,s,1)==Status::Complete);
  }
  int guard=0;bindWriter(map,guard);
  put(plane,0x100,0x84000000U);put(plane,0x10c,0x07ff0028U);put(plane,0x11c,r[0x70190/4]);
  alignas(16) uint8_t scaler[0x58]={};put(scaler,0,0x58U);put(path,0x32c0,(void*)scaler);put(fb,0x4a00,1U);put(fb,0x4a08,(void*)path);
  expectCursor=false;
  XE::adlnWMEnable((OSObject*)plane,false,false);
  expectCursor=true;
  XE::adlnWMEnable((OSObject*)plane,false,true);
  TEST_REQUIRE(!c.watermarkFaulted&&c.pipe[0].wmPending==3);
  if(mode==5)TEST_REQUIRE(preparePrimary(io,s,40,2047,0)==Status::Complete);
  XE::display13WMArmUpdate((IOService*)fb);
  auto &a=c.pipe[0];auto &l=a.wmLatch;
  TEST_REQUIRE(!guard && !locks && !s.faulted && !a.wmProgramming && !a.wmCommitting);
  TEST_REQUIRE(s.powered==15 && s.owned==12 && s.pipe[1].pendingRaw==0xfff0828 && s.pipe[1].unretired==(mode?4:12));
  if(mode<=1)TEST_REQUIRE(!a.wmPending && !s.pipe[0].unretired && a.watermarkClockHz==800000000 && l.status==Display13WM::Status::Complete);
  else TEST_REQUIRE(a.wmPending==3 && s.pipe[0].unretired==3 && !a.watermarkClockHz);
  if(mode==2)TEST_REQUIRE(l.status==Display13WM::Status::CommitTimeout);
  if(mode==3)TEST_REQUIRE(l.check==Display13WM::LatchCheck::AwaitingFlip);
  if(mode==4)TEST_REQUIRE(l.status==Display13WM::Status::Readback);
  if(mode==5)TEST_REQUIRE(l.status==Display13WM::Status::Unavailable && !c.watermarkFaulted);
  if(mode){
   r[0x7127c/4]=0x07ff0028;
   TEST_REQUIRE(finishPrimary(io,s,1)==Status::Complete);
  }
 }
}
int main(){
 concurrentCursor();concurrentLatch();
 const unsigned widths[]={64,128,256},controls[]={0x10000027,0x10000022,0x10000023};
 // Fixed linear RGB reference: 135255000 Hz, htotal 1126, 40 DDB blocks,
 // latencies 3/54/83/102/147/147 us, SAGV 30 us and IPC enabled.
 // These consumer words are independent of the production plan() call.
 const uint32_t expected[][9]={
  {0x8000C006,0x8001C00F,0x80028015,0x8003401B,0,0,0x80000014,0x80010009,0x80000017},
  {0x8000C006,0x8001C00F,0x80028015,0x8003401B,0,0,0x80000014,0x80010009,0x80000017},
  {0x80008006,0x8001C016,0x8002801F,0,0,0,0x80000014,0x8001000D,0x8000001B}
 };
 for(unsigned p=0;p<3;++p)for(unsigned old=0;old<3;++old)for(unsigned next=0;next<3;++next){
  Map map;setup(map,p,controls[old],widths[next]);auto before=map.r;
  XE::adlnWMSetup((OSObject*)plane,(OSObject*)path,true);
  auto &c=display13FBPower;const auto &plan=c.pipe[p].wm[1];
  TEST_REQUIRE(!c.watermarkFaulted && plan.status==Display13WM::Status::Complete && plan.width==widths[next]);
  TEST_REQUIRE(map.r==before); // Preparation does not change CURCNTR to make the check pass.
   for(unsigned level=0;level<6;++level){
    TEST_REQUIRE(plan.normal[level].encoded()==expected[next][level]);
    TEST_REQUIRE(Display13FBMemory::field<uint32_t>(plane,0x1A4+4*level)==expected[next][level]);
   }
   TEST_REQUIRE(!Display13FBMemory::field<uint32_t>(plane,0x1BC) && !Display13FBMemory::field<uint32_t>(plane,0x1C0));
   TEST_REQUIRE(plan.transition.encoded()==expected[next][6] && plan.sagv.encoded()==expected[next][7] && plan.sagvTransition.encoded()==expected[next][8]);
   TEST_REQUIRE(Display13FBMemory::field<uint32_t>(plane,0x1C4)==expected[next][6]);
  // After application the old size must still fail the strict match.
  TEST_REQUIRE(Display13WM::cursorMatches(controls[old],plan.width)==(old==next));
  TEST_REQUIRE(Display13WM::cursorMatches(controls[next],plan.width));
 }
 for(unsigned p=0;p<3;++p)for(unsigned failure=0;failure<8;++failure){
  Map map;setup(map,p,0x10000027,128);
  if(failure==0)put(path,0x3648,(void*)nullptr);
  if(failure==1)put(ctl,0xD60+8*((p+2)%3),(void*)nullptr);
  if(failure==2)put(fb,0x4A40,(void*)nullptr);
  if(failure==3)put(path,0x32C8,(void*)nullptr);
  if(failure==4)put(plane,0x90,(void*)(access+8));
  if(failure==5)put(ctl,0xF58+8*((p*5+1)%15),(void*)plane);
  if(failure==6)put(port,0x548,(void*)nullptr);
  if(failure==7)put(plane,0xA4,0x7017CU+0x1000*((p+1)%3));
  uint8_t unchanged[sizeof(plane)];memcpy(unchanged,plane,sizeof(plane));const auto before=map.r;
  XE::adlnWMSetup((OSObject*)plane,(OSObject*)path,true);
  TEST_REQUIRE(display13FBPower.watermarkFaulted && display13FBPower.pipe[p].wm[1].status!=Display13WM::Status::Complete);
  TEST_REQUIRE(!memcmp(unchanged,plane,sizeof(plane)) && map.r==before && !locks);
 }
 for(unsigned invalid:{0U,32U,512U}){
  Map map;setup(map,0,0x10000027,invalid);XE::adlnWMSetup((OSObject*)plane,(OSObject*)path,true);
  TEST_REQUIRE(display13FBPower.watermarkFaulted);
 }
 Map map;setup(map,0,0x10000027,256);display13FBPower.dbuf.pipe[0].cursor={0,0};
 XE::adlnWMSetup((OSObject*)plane,(OSObject*)path,true);TEST_REQUIRE(display13FBPower.watermarkFaulted);
 TEST_REQUIRE(!locks);puts("production WM concurrent programming and frame retirement passed");
 puts("production cursor WM: 27 size transitions, fixed consumer words, 24 real-binding refusals and invalid input checks passed");
}
