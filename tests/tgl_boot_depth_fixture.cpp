#include <IOKit/graphics/IOGraphicsTypes.h>
#include "kern_tgl_edp_handoff.hpp"
#include "test_check.hpp"
#include <algorithm>
#include <iterator>
#include <type_traits>
#include <fstream>
#include <map>
#include <vector>
#include <sys/mman.h>

static const char *bootArgument = "";
static bool checkKernelArgument(const char *name) { return !strcmp(name,bootArgument); }

// PRODUCTION_STATE
using Compare = bool(*)(void*,void*,void*,void*,const void*,void*);
struct IORegistryEntry {
    static IORegistryEntry *getRegistryRoot() {static IORegistryEntry root; return &root;}
    void setProperty(const char*,void*,size_t) {}
};
static unsigned fault;
struct XE {
    void *tglObservationController;
    Compare orgTGLRetainedMode;
    bool orgTGLReadAUX=true;
    uint32_t (*orgTGLRegisterRead)(void*,uint32_t);
    static unsigned tglPanelDepthPort(void*) { return 0; }
    static unsigned wrapTGLReadAUX(void*,unsigned,void*,unsigned);
    // This fixture exercises boot adoption's publication boundary. The
    // retained-depth suite exercises the actual register transaction.
    static bool prepareDisplay12RGBMode(void*,void*,uint32_t*,bool) {return fault==13;}
    static bool selectTGLBootDepth(bool,void*,void*,void*,void*,const void*,void*);
} self,*callbackXE=&self;
#define FunctionCast(fn,p) (p)
// PRODUCTION_DECISION

static std::map<uint32_t,uint32_t> registers;
static uint32_t reg(void*,uint32_t r) {return registers.at(r);}
unsigned XE::wrapTGLReadAUX(void*,unsigned r,void *data,unsigned len) {
    const unsigned expected = r==0x100 || r==0x202 ? 3U : 1U;
    if (!data || len!=expected) return 1;
    auto out=static_cast<uint8_t*>(data); memset(out,0,len);
    switch(r) {
        case 0: out[0]=0x14;break;
        case 0x60: out[0]=1;break;
        case 0x160: out[0]=fault==2;break;
        case 0x100: out[0]=20;out[1]=0x84;break;
        case 0x202: out[0]=0x77;out[1]=fault==1?0x07:0x77;out[2]=1;break;
        case 0x10a: break;
        default: TEST_REQUIRE(false);
    }
    return 0;
}
static unsigned noMode(void*,int,void*,void*) {return 1;}
static bool noSDP(void*,void*,const void*) {return false;}
template<class T> bool fits(size_t capacity,size_t offset) {
    return offset<=capacity && sizeof(T)<=capacity-offset;
}
template<class T> bool tryPut(uint8_t *ptr,size_t capacity,size_t offset,T value) {
    static_assert(std::is_trivially_copyable<T>::value,"native byte representation required");
    if(!ptr || !fits<T>(capacity,offset))return false;
    const auto bytes=reinterpret_cast<const uint8_t *>(&value);
    std::copy_n(bytes,sizeof(value),ptr+offset);
    return true;
}
template<class T> void put(uint8_t *ptr,size_t capacity,size_t offset,T value) {
    TEST_REQUIRE(tryPut(ptr,capacity,offset,value));
}
template<size_t N,class T> void put(uint8_t (&ptr)[N],size_t offset,T value) {
    put(ptr,N,offset,value);
}
template<size_t N,class T,size_t M> bool tryCopyAt(uint8_t (&dest)[N],size_t offset,const T (&source)[M]) {
    static_assert(std::is_trivially_copyable<T>::value,"native byte representation required");
    if(offset>N || sizeof(source)>N-offset)return false;
    const auto bytes=reinterpret_cast<const uint8_t *>(&source);
    std::copy_n(bytes,sizeof(source),dest+offset);
    return true;
}
template<size_t N,class T,size_t M> void copyAt(uint8_t (&dest)[N],size_t offset,const T (&source)[M]) {
    TEST_REQUIRE(tryCopyAt(dest,offset,source));
}
constexpr size_t DonorCapacity=0x400000;
void redirect(uint8_t *base,size_t capacity,size_t offset,uintptr_t dest) {
    constexpr size_t instructionBytes=12;
    static_assert(sizeof(dest)==8,"x86-64 trampoline immediate");
    TEST_REQUIRE(base && offset<=capacity && instructionBytes<=capacity-offset);
    auto p=base+offset;
    p[0]=0x48;p[1]=0xb8;put(p,instructionBytes,2,dest);p[10]=0xff;p[11]=0xe0;
}
int main(int argc,char **argv) {
    // Capacity checks reject overflows without overflowing the check itself.
    TEST_REQUIRE(fits<uint32_t>(8,4) && !fits<uint32_t>(8,5));
    TEST_REQUIRE(!fits<uint32_t>(8,SIZE_MAX) && !fits<uint32_t>(0,0));
    uint8_t copyGuard[8]{0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa};
    const uint8_t unchanged[8]{0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa,0xaa};
    const uint32_t words[2]{0x12345678,0x87654321};
    TEST_REQUIRE(!tryPut(copyGuard,sizeof(copyGuard),5,words[0]));
    TEST_REQUIRE(!tryPut(copyGuard,sizeof(copyGuard),SIZE_MAX,words[0]));
    TEST_REQUIRE(!tryPut(nullptr,sizeof(copyGuard),0,words[0]));
    TEST_REQUIRE(!tryCopyAt(copyGuard,1,words));
    TEST_REQUIRE(!tryCopyAt(copyGuard,SIZE_MAX,words));
    TEST_REQUIRE(!memcmp(copyGuard,unchanged,sizeof(copyGuard)));
    TEST_REQUIRE(tryPut(copyGuard,sizeof(copyGuard),4,words[0]));
    TEST_REQUIRE(!memcmp(copyGuard+4,words,sizeof(words[0])));
    TEST_REQUIRE(tryCopyAt(copyGuard,0,words));
    TEST_REQUIRE(!memcmp(copyGuard,words,sizeof(copyGuard)));
    uint8_t auxGuard[3]{0xaa,0xbb,0xcc};
    TEST_REQUIRE(XE::wrapTGLReadAUX(nullptr,0x202,auxGuard,2)!=0);
    TEST_REQUIRE(auxGuard[0]==0xaa && auxGuard[1]==0xbb && auxGuard[2]==0xcc);
    TEST_REQUIRE(XE::wrapTGLReadAUX(nullptr,0,nullptr,1)!=0);
    // Invalid pipe/depth must fail without touching MMIO or changing the plan.
    Display13Handoff::Stream invalidStream {};
    TEST_REQUIRE(!TGLEDPHandoff::capture([](uint32_t)->uint32_t {
        TEST_REQUIRE(false && "invalid pipe must not read MMIO");return 0;
    },4,invalidStream));
    TGLEDPHandoff::DepthFormat format {};
    TEST_REQUIRE(TGLEDPHandoff::depthFormat(0,format) && format.bpc==8 && format.encoding==2 && format.msa==0x20);
    TEST_REQUIRE(TGLEDPHandoff::depthFormat(1,format) && format.bpc==10 && format.encoding==4 && format.msa==0x40);
    TEST_REQUIRE(TGLEDPHandoff::depthFormat(2,format) && format.bpc==6 && format.encoding==1 && format.msa==0);
    for(unsigned code=3;code<8;++code)TEST_REQUIRE(!TGLEDPHandoff::depthFormat(code,format));
    uint32_t invalidPlan[60] {}, beforePlan[60] {};
    const Display13Handoff::Receiver invalidSink {};
    TEST_REQUIRE(!TGLEDPHandoff::propose(invalidStream,invalidSink,nullptr,invalidPlan));
    TEST_REQUIRE(!memcmp(invalidPlan,beforePlan,sizeof(invalidPlan)));
    uint8_t *donor=nullptr;
    if(argc==2) {
        constexpr std::size_t capacity=DonorCapacity;
        // The last explicit native entry is at 0x4f044. Donor data stores
        // may legitimately occupy the zero-filled mapped tail, not file bytes.
        // The launcher separately authenticates the complete original layout.
        constexpr std::streamoff minimum=0x4f045;
        std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
        TEST_REQUIRE(f.is_open());
        const std::streamoff length=f.tellg();
        TEST_REQUIRE(length>=minimum && length<static_cast<std::streamoff>(capacity));
        TEST_REQUIRE(bool(f.seekg(0)));
        donor=static_cast<uint8_t*>(mmap(nullptr,capacity,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_ANON|MAP_PRIVATE,-1,0));
        TEST_REQUIRE(donor!=MAP_FAILED);
        // This host-only fixture deliberately retains writable donor data.
        TEST_REQUIRE(bool(f.read(reinterpret_cast<char*>(donor),length)));
        TEST_REQUIRE(f.peek()==std::char_traits<char>::eof() && !f.bad());
        redirect(donor,capacity,0x30de2,reinterpret_cast<uintptr_t>(noMode));
        redirect(donor,capacity,0x4eefc,reinterpret_cast<uintptr_t>(noSDP));
    }
    for(fault=0;fault<14;++fault) {
        // Actual TL156MDMP01 DDI and PIPE values. Rate, timings, precision
        // bounds and lane status are compatible synthetic inputs.
        registers={{0x45404,5},{0x70008,0xc0000000},{0x60400,0x8a230006},{0x60404,0},
            {0x64000,0x80000006},{0x46140,0x10000000},{0x60540,0x80040300},
            {0x78000,0},{0x78004,0},{0x164280,0},{0x46010,0xcc000000},{0x51004,0},
            {0x164284,337|(16384<<10)},{0x164288,(2<<2)|(1<<6)},
            {0x6001c,3199U<<16|1999U},{0x60030,27},{0x60034,40},
            {0x60040,6},{0x60044,5},{0x70030,0x01000050},{0x60410,1}};
        for(unsigned i=0;i<6;++i)registers[0x60000+4*i]=0x10203040+i;
        auto &boot=tglBootPanels[0];boot={};
        // Capture under the same boot policy as the framebuffer entry.
        bootArgument="-wex-tgl-edp-keep";
        captureTGLBootPanels([](auto r){return reg(nullptr,r);});
        TEST_REQUIRE(boot.phase==Available);
        uint32_t plan[60]{};
        alignas(8) uint8_t ctl[0x1000]{},fb[0x4400]{},path[0x3660]{},port[0x600]{},cfg[16]{};
        put(fb,0x1d0,ctl+0);put(ctl,0xc40,ctl+0);put(path,0x3644,2U);
        put(path,0x3648,port+0);put(port,0x548,cfg+0);
        self.tglObservationController=ctl;self.orgTGLRegisterRead=reg;
        self.orgTGLRetainedMode=donor ? reinterpret_cast<Compare>(donor+0x4f044) :
            +[](void*,void*,void *p,void *request,const void*,void*) {
                return fault==3 || static_cast<uint32_t*>(request)[1]!=Display13FBMemory::field<uint32_t>(p,0x12c);
            };
        if(donor)put(donor,DonorCapacity,0x138c50+0x120,uintptr_t(fault==3));
        IODetailedTimingInformationV2 timing{}; timing.pixelEncoding=1;timing.bitsPerColorComponent=2;
        timing.pixelClock=648000000;timing.dynamicRange=fault==4?2:1;
        plan[1]=boot.firmware.func;plan[12]=0x01000050;plan[3]=1;
        static_assert(4*sizeof(uint32_t)+sizeof(boot.firmware.timings)<=sizeof(plan));
        std::copy(std::begin(boot.firmware.timings),std::end(boot.firmware.timings),plan+4);plan[10]=boot.firmware.source;
        copyAt(path,0x128,plan);
        if(fault==0) {
            auto rgbTiming=timing;rgbTiming.bitsPerColorComponent=1;
            const Display13Handoff::Receiver sink{540000,4,true,false};
            auto stream=boot.firmware;
            uint32_t candidate[60];std::copy(std::begin(plan),std::end(plan),std::begin(candidate));
            TEST_REQUIRE(Display13Handoff::normalize(stream,sink,&rgbTiming,candidate));
            for(unsigned corrupt=0;corrupt<6;++corrupt) {
                stream=boot.firmware;std::copy(std::begin(plan),std::end(plan),std::begin(candidate));
                if(corrupt==0)stream.linkM|=0x01000000U;
                if(corrupt==1)stream.linkN|=0x01000000U;
                if(corrupt==2)stream.dataM|=0x80000000U;
                if(corrupt==3)stream.dataN|=0x01000000U;
                if(corrupt==4)stream.pipeMisc|=0x800U;
                if(corrupt==5)candidate[12]|=0x08000000U;
                uint32_t before[60];std::copy(std::begin(candidate),std::end(candidate),std::begin(before));
                TEST_REQUIRE(!Display13Handoff::normalize(stream,sink,&rgbTiming,candidate));
                TEST_REQUIRE(!memcmp(before,candidate,sizeof(before)));
            }
            Display13Handoff::RGBStreamDepth depth{};
            TEST_REQUIRE(!Display13Handoff::RGBStreamDepth::requested(nullptr,0,depth));
        }
        plan[1]=0x8a030006;plan[12]=0x01800010;plan[3]=0x21;
        if(fault==5)plan[4]++;
        if(fault==6)registers[0x60040]++;
        if(fault==7)timing.pixelClock--;
        if(fault==8) {
            timing.minPixelClock=324000000;timing.maxPixelClock=700000000;
            timing.pixelClock/=2;
        }
        if(fault==9) {registers[0x60400]|=0xe;registers[0x64000]|=0xe;}
        if(fault==10)timing.dscCompressedBitsPerPixel=128;
        if(fault==11)timing.verticalBlankingExtension=100;
        if(fault==12)plan[3]|=0x4000;
        if(fault==13)plan[3]=1;
        uint32_t old[60];std::copy(std::begin(plan),std::end(plan),std::begin(old));
        TEST_REQUIRE(self.orgTGLRetainedMode(ctl,fb,path,plan,&timing,nullptr));
        bool full=XE::selectTGLBootDepth(true,ctl,fb,path,plan,&timing,nullptr);
        bool eligible=fault==0 || fault==7;
        TEST_REQUIRE(full!=eligible);
        if(full) {
            if(fault==13)old[3]=0x21; // original 8 bpc, not the rejected 6-bpc plan
            TEST_REQUIRE(!memcmp(old,plan,sizeof(plan)));continue;
        }
        TEST_REQUIRE(plan[1]==0x8a230006 && plan[12]==0x01800050 && plan[3]==1);
        TEST_REQUIRE(plan[14]==6 && plan[15]==5 && plan[16]==27 && plan[17]==40);
        std::copy(std::begin(old),std::end(old),std::begin(plan));
        TEST_REQUIRE(!XE::selectTGLBootDepth(true,ctl,fb,path,plan,&timing,nullptr));
        TEST_REQUIRE(Display13FBMemory::field<uint64_t>(fb,0x4358)==540000000);
        if(fault==0)invalidateTGLBootPanels();else put(fb,0x4250,1U);
        std::copy(std::begin(old),std::end(old),std::begin(plan));
        TEST_REQUIRE(XE::selectTGLBootDepth(true,ctl,fb,path,plan,&timing,nullptr) && !memcmp(old,plan,sizeof(plan)));
    }
    if (!donor) return 0;
    fault=0;
    // Model an ordinary running 8-bpc GOP at 2560x1440@80, 4 lanes of HBR2.
    registers={{0x45404,5},{0x70008,0xc0000000},{0x60400,0x8a030006},{0x60404,0},
      {0x64000,0x80000006},{0x46140,0x10000000},{0x60540,0x80040300},
      {0x78000,0},{0x78004,0},{0x164280,0},{0x46010,0xcc000000},{0x51004,0},
      {0x164284,337|(16384<<10)},{0x164288,(2<<2)|(1<<6)},
      {0x6001c,2559U<<16|1439U},{0x60030,18},{0x60034,40},
      {0x60040,3},{0x60044,5},{0x70030,0x01000010},{0x60410,0x21}};
    const uint32_t raster[] = {2699U<<16|2559U,2699U<<16|2559U,2639U<<16|2599U,
                               1499U<<16|1439U,1499U<<16|1439U,1450U<<16|1444U};
    for (unsigned i=0; i<6; ++i) registers[0x60000+4*i]=raster[i];
    tglBootPanels[0]={};
    bootArgument="";
    captureTGLBootPanels([](uint32_t)->uint32_t {TEST_REQUIRE(false && "default handoff read MMIO");return 0;});
    IODetailedTimingInformationV2 timing{};
    timing.horizontalActive=2560; timing.horizontalBlanking=140;
    timing.horizontalSyncOffset=40; timing.horizontalSyncPulseWidth=40;
    timing.verticalActive=1440; timing.verticalBlanking=60;
    timing.verticalSyncOffset=5; timing.verticalSyncPulseWidth=6;
    timing.pixelClock=324000000; timing.pixelEncoding=1; timing.dynamicRange=1;
    timing.bitsPerColorComponent=4;  // RGB 10 bpc

    alignas(8) uint8_t ctl[0x1000]{},fb[0x4400]{},path[0x3660]{},port[0x600]{},cfg[16]{};
    put(fb,0x1d0,ctl+0); put(ctl,0xc40,ctl+0); put(path,0x3644,2U);
    put(path,0x3648,port+0); put(port,0x548,cfg+0);
    self.tglObservationController=ctl; self.orgTGLRegisterRead=reg;
    self.orgTGLRetainedMode=reinterpret_cast<Compare>(donor+0x4f044);
    put(donor,DonorCapacity,0x138c50+0x120,uintptr_t(0));

    uint32_t existing[60]{},desired[60]{},returned[60]{};
    existing[1]=registers.at(0x60400); existing[3]=0x21; existing[12]=0x01000010;
    static_assert(4*sizeof(uint32_t)+sizeof(raster)<=sizeof(existing));
    std::copy(std::begin(raster),std::end(raster),existing+4); existing[10]=registers.at(0x6001c);
    existing[14]=3; existing[15]=5; existing[16]=18; existing[17]=40;
    copyAt(path,0x128,existing);
    std::copy(std::begin(existing),std::end(existing),std::begin(desired));
    desired[1]=0x8a130006; desired[3]=0x41; desired[12]=0x01800030;
    desired[16]=9; desired[17]=16;  // 9.72 Gbit/s of 17.28 Gbit/s payload.
    for (unsigned attempt=0; attempt<2; ++attempt) {
        std::copy(std::begin(desired),std::end(desired),std::begin(returned));
        bool full=self.orgTGLRetainedMode(ctl,fb,path,returned,&timing,nullptr);
        TEST_REQUIRE(full && XE::selectTGLBootDepth(full,ctl,fb,path,returned,&timing,nullptr));
        TEST_REQUIRE(!memcmp(returned,desired,sizeof(returned)));
    }
}
