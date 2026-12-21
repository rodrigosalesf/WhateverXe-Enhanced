#include <IOKit/graphics/IOGraphicsTypes.h>
#include "kern_tgl_edp_handoff.hpp"
#include "kern_e6_display_quality.hpp"
#include "test_check.hpp"
#include <algorithm>
#include <iterator>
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
static uintptr_t caller = 1;
struct XE {
    void *tglObservationController;
    void *tglPlatformCopy {};
    uintptr_t tglRetainedModeCaller = 1;
    Compare orgTGLRetainedMode;
    bool orgTGLReadAUX=true;
    uint32_t (*orgTGLRegisterRead)(void*,uint32_t);
    void (*orgTGLRegisterWrite)(void*,uint32_t,uint32_t);
    static unsigned tglPanelDepthPort(void*) { return 0; }
    static unsigned wrapTGLReadAUX(void*,unsigned,void*,unsigned);
    // Port discovery is a boundary: this fixture supplies an admitted DDI A.
    // The real prepare/retained wrappers own plan and live-register decisions.
    bool tglDPSSTMode(unsigned,unsigned) const {return false;}
    bool e6SpatialDither(void*,unsigned ddi,unsigned code,uint32_t &plan) {
        return E6DisplayQuality::spatialPlan(fault==13,ddi==0,6,code,plan,false);
    }
    static bool prepareDisplay12RGBMode(void*,void*,uint32_t*,bool);
    static bool keepTGLBootLink(void*,void*,void*,void*,const void*,void*);
    static bool wrapTGLRetainedMode(void*,void*,void*,void*,const void*,void*);
} self,*callbackXE=&self;
#define FunctionCast(fn,p) (p)
#define __builtin_return_address(n) caller
// PRODUCTION_DECISION
// PRODUCTION_RETAINED

static std::map<uint32_t,uint32_t> registers;
static std::vector<std::pair<uint32_t,uint32_t>> registerWrites;
static uint32_t reg(void*,uint32_t r) {return registers.at(r);}
static void writeReg(void*,uint32_t r,uint32_t value) {
    registerWrites.emplace_back(r,value);registers.at(r)=value;
}
static bool boundedCompare(void*,void*,void *path,void *request,const void*,void*) {
    using Display13FBMemory::field;
    const auto mode=static_cast<uint32_t *>(request);
    // The CPU-only comparator models the donor's link, raster and dither
    // target decision. The optional original donor still owns native proof.
    if(fault==3 || mode[1]!=field<uint32_t>(path,0x12c) ||
       ((mode[12]^field<uint32_t>(path,0x158))&0xe0U))return true;
    for(unsigned i=4;i<=10;++i)if(mode[i]!=field<uint32_t>(path,0x128+4*i))return true;
    return false;
}
unsigned XE::wrapTGLReadAUX(void*,unsigned r,void *data,unsigned len) {
    auto out=static_cast<uint8_t*>(data); memset(out,0,len);
    switch(r) {
        case 0: out[0]=0x14;break;
        case 0x60: out[0]=1;break;
        case 0x160: out[0]=fault==2;break;
        case 0x100: out[0]=fault==14?0x0a:0x14;out[1]=fault==14?0x81:0x84;break;
        case 0x202: out[0]=0x77;out[1]=fault==1?0x07:0x77;out[2]=1;break;
        case 0x10a: break;
        default: TEST_REQUIRE(false);
    }
    return 0;
}
static unsigned noMode(void*,int,void*,void*) {return 1;}
static bool noSDP(void*,void*,const void*) {return false;}
template<class T> void put(void *ptr,unsigned offset,T value) {
    memcpy(static_cast<char*>(ptr)+offset,&value,sizeof(value));
}
void redirect(uint8_t *p,uintptr_t dest) {
    p[0]=0x48;p[1]=0xb8;put(p,2,dest);p[10]=0xff;p[11]=0xe0;
}
int main(int argc,char **argv) {
    uint8_t *donor=nullptr;
    if(argc==2) {
        constexpr std::size_t capacity=0x400000;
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
        redirect(donor+0x30de2,reinterpret_cast<uintptr_t>(noMode));
        redirect(donor+0x4eefc,reinterpret_cast<uintptr_t>(noSDP));
    }
    for(fault=0;fault<=14;++fault) {
        // Actual TL156MDMP01 DDI and PIPE values. Rate, timings, precision
        // bounds and lane status are compatible synthetic inputs.
        registers={{0x45404,5},{0x70008,0xc0000000},{0x60400,0x8a230006},{0x60404,0},
            {0x64000,0x80000006},{0x46140,0x10000000},{0x60540,0x80040300},
            {0x78000,0},{0x78004,0},{0x164280,0},{0x46010,0xcc000000},{0x51004,0},
            {0x164284,337|(16384<<10)},{0x164288,(2<<2)|(1<<6)},
            {0x6001c,3199U<<16|1999U},{0x60030,27},{0x60034,40},
            {0x60040,6},{0x60044,5},{0x70030,fault==13?0x01000040U:0x01000050U},{0x60410,1}};
        registerWrites.clear();
        for(unsigned i=0;i<6;++i)registers[0x60000+4*i]=0x10203040+i;
        const bool l13=fault==14; // L13's observed HBR code and single lane.
        if(l13) {
            registers[0x60400]&=~6U;registers[0x64000]&=~6U;
            registers[0x164288]=(2<<2)|(2<<6);
            registers[0x60030]=3;registers[0x60034]=4;
            registers[0x60040]=1;registers[0x60044]=3;
        }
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
        self.orgTGLRegisterWrite=writeReg;
        self.orgTGLRetainedMode=donor ? reinterpret_cast<Compare>(donor+0x4f044) :
            boundedCompare;
        if(donor)put(donor,0x138c50+0x120,uintptr_t(fault==3));
        IODetailedTimingInformationV2 timing{}; timing.pixelEncoding=1;timing.bitsPerColorComponent=2;
        timing.pixelClock=l13?90000000:648000000;timing.dynamicRange=fault==4?2:1;
        plan[1]=boot.firmware.func;plan[12]=0x01000050;plan[3]=1;
        memcpy(plan+4,boot.firmware.timings,24);plan[10]=boot.firmware.source;
        memcpy(path+0x128,plan,sizeof(plan));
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
        plan[1]=l13?0x8a030000:0x8a030006;plan[12]=0x01800010;plan[3]=0x21;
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
        uint32_t old[60];memcpy(old,plan,sizeof(plan));
        TEST_REQUIRE(self.orgTGLRetainedMode(ctl,fb,path,plan,&timing,nullptr));
        bool full=!XE::keepTGLBootLink(ctl,fb,path,plan,&timing,nullptr);
        bool eligible=fault==0 || fault==7 || l13;
        TEST_REQUIRE(full!=eligible);
        if(full) {
            if(fault==13)old[3]=0x21; // original 8 bpc, not the rejected 6-bpc plan
            TEST_REQUIRE(!memcmp(old,plan,sizeof(plan)));continue;
        }
        TEST_REQUIRE(plan[1]==(l13?0x8a230000:0x8a230006) && plan[12]==0x01800050 && plan[3]==1);
        TEST_REQUIRE(plan[14]==(l13?1U:6U) && plan[15]==(l13?3U:5U) &&
               plan[16]==(l13?3U:27U) && plan[17]==(l13?4U:40U));
        memcpy(plan,old,sizeof(plan));
        TEST_REQUIRE(XE::keepTGLBootLink(ctl,fb,path,plan,&timing,nullptr));
        TEST_REQUIRE(Display13FBMemory::field<uint64_t>(fb,0x4358)==(l13?270000000:540000000));
        if(fault==0)invalidateTGLBootPanels();else timing.pixelClock += 1000000;
        memcpy(plan,old,sizeof(plan));
        TEST_REQUIRE(!XE::keepTGLBootLink(ctl,fb,path,plan,&timing,nullptr) && !memcmp(old,plan,sizeof(plan)));
    }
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
    self.orgTGLRegisterWrite=writeReg;
    self.orgTGLRetainedMode=donor ? reinterpret_cast<Compare>(donor+0x4f044) : boundedCompare;
    if(donor)put(donor,0x138c50+0x120,uintptr_t(0));

    uint32_t existing[60]{},desired[60]{},returned[60]{};
    existing[1]=registers.at(0x60400); existing[3]=0x21; existing[12]=0x01000010;
    memcpy(existing+4,raster,sizeof(raster)); existing[10]=registers.at(0x6001c);
    existing[14]=3; existing[15]=5; existing[16]=18; existing[17]=40;
    memcpy(path+0x128,existing,sizeof(existing));
    memcpy(desired,existing,sizeof(desired));
    desired[1]=0x8a130006; desired[3]=0x41; desired[12]=0x01800030;
    desired[16]=9; desired[17]=16;  // 9.72 Gbit/s of 17.28 Gbit/s payload.
    for (unsigned attempt=0; attempt<2; ++attempt) {
        memcpy(returned,desired,sizeof(returned));
        registerWrites.clear();const auto live=registers;
        bool full=XE::wrapTGLRetainedMode(ctl,fb,path,returned,&timing,nullptr);
        TEST_REQUIRE(full && registerWrites.empty() && registers==live);
        TEST_REQUIRE(!memcmp(returned,desired,sizeof(returned)));
    }

    // A stale but disabled dither target may have been copied from the GOP.
    // It can differ from the donor plan even when both links are RGB8.
    existing[12]=0x01000040;
    memcpy(path+0x128,existing,sizeof(existing));
    desired[1]=existing[1];
    timing.bitsPerColorComponent=2;
    registers[0x70030]=0x01000050;
    bootArgument="-wex-tgl-edp-keep";
    captureTGLBootPanels([](auto r){return reg(nullptr,r);});
    registers[0x70030]=existing[12];

    memcpy(returned,desired,sizeof(returned));
    TEST_REQUIRE(self.orgTGLRetainedMode(ctl,fb,path,returned,&timing,nullptr));
    registerWrites.clear();auto live=registers;
    TEST_REQUIRE(!XE::wrapTGLRetainedMode(ctl,fb,path,returned,&timing,nullptr));
    TEST_REQUIRE(returned[1]==existing[1] && returned[12]==0x01800040 && returned[16]==18);
    TEST_REQUIRE(Display13FBMemory::field<uint64_t>(fb,0x4358)==540000000);
    TEST_REQUIRE(registerWrites.empty() && registers==live);

    // Change only the inactive dither target on the live stream. The donor
    // compares against the old target, while the partial copy must use RGB8.
    registers[0x70030]=0x01000000;
    memcpy(returned,desired,sizeof(returned));
    live=registers;
    TEST_REQUIRE(!XE::wrapTGLRetainedMode(ctl,fb,path,returned,&timing,nullptr));
    TEST_REQUIRE(returned[12]==0x01800000 && returned[16]==18);
    TEST_REQUIRE(Display13FBMemory::field<uint64_t>(fb,0x4358)==540000000);
    TEST_REQUIRE(registerWrites.empty() && registers==live);

    // Logical mode information can change while the owned pipe and raster
    // stay constant. A changed raster must still go to the full modeset.
    put(fb,0x4250,0x80002000U);
    ++timing.horizontalScaledInset;
    memcpy(returned,desired,sizeof(returned));
    TEST_REQUIRE(!XE::wrapTGLRetainedMode(ctl,fb,path,returned,&timing,nullptr));
    TEST_REQUIRE(registerWrites.empty() && registers==live);

    // An ordinary native partial result still reaches the real retained
    // consumer: repair only a stale RGB8 notification, never live dithering
    // or the port clock already owned by that native path.
    put(fb,0x4250,0U);--timing.horizontalScaledInset;
    const uint64_t linkClock=123456789;put(fb,0x4358,linkClock);
    registers[0x60410]=1;memcpy(returned,existing,sizeof(returned));
    TEST_REQUIRE(!XE::wrapTGLRetainedMode(ctl,fb,path,returned,&timing,nullptr));
    TEST_REQUIRE(registerWrites.size()==1 && registerWrites[0].first==0x60410 && registerWrites[0].second==0x21);
    TEST_REQUIRE(registers==live && returned[3]==0x21 && returned[12]==existing[12]);
    TEST_REQUIRE(Display13FBMemory::field<uint64_t>(fb,0x4358)==linkClock);

    ++desired[4];
    memcpy(returned,desired,sizeof(returned));
    registerWrites.clear();
    TEST_REQUIRE(XE::wrapTGLRetainedMode(ctl,fb,path,returned,&timing,nullptr));
    TEST_REQUIRE(!memcmp(returned,desired,sizeof(returned)));
    TEST_REQUIRE(Display13FBMemory::field<uint64_t>(fb,0x4358)==linkClock);
    TEST_REQUIRE(registerWrites.empty() && registers==live);
    std::puts("production retained wrapper: full/partial RGB depth, live dither and link-clock ownership passed");
}
