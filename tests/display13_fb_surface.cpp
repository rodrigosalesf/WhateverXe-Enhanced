#include "kern_display13_fb_memory.hpp"
#include <assert.h>
#include <stdio.h>
#include <cstdlib>
#include <vector>
#undef assert
#define assert(expr) do { if (!(expr)) { \
    if (fputs("WEX_FIXTURE_ASSERT: " #expr "\n", stderr) < 0) std::_Exit(2); \
    std::abort(); \
} } while (0)
using namespace Display13FBMemory;
static const auto memoryLayout=XELPMemory::decode(0x03C1,0x7A800001,0);
template<class T> void put(void *p,size_t off,T v) {memcpy(static_cast<uint8_t *>(p)+off,&v,sizeof(v));}
struct Fixture {
    uint8_t controller[0x1C20] {},fb[0x4B90] {},surface[64] {};
    std::vector<uint64_t> ptes;
    uintptr_t owner {0x123400},mapping {0x345600},memory {0x567800};
    uint64_t reserve {0x06192000},gpu {0x06400000},bytes {50ULL*450*4096};
    bool ownerReady {true},changeRecord {},changeOwner {},shortSegment {},clearGPUScaling {};
    unsigned reads {},physicalCalls {};uint64_t physicalBase {0x180000000ULL};
    bool pagewise {};
    std::vector<uint64_t> physicalPages,physicalSpans,readOffsets;
    Fixture() : ptes(size_t(50)*450) {
        put(controller,0xC0,owner);put(controller,0xD5C,uint32_t(1));
        put(controller,0xD60,reinterpret_cast<uintptr_t>(fb));
        put(fb,0x1D0,reinterpret_cast<uintptr_t>(controller));put(fb,0x4288,uint8_t(0xFF));
        put(fb,0x4348,reinterpret_cast<uintptr_t>(surface));
        put(surface,4,uint32_t(50));put(surface,8,uint32_t(450));
        put(surface,0x10,mapping);put(surface,0x18,memory);put(surface,0x20,gpu);
        put(surface,0x2C,uint32_t(25600));put(surface,0x38,uint32_t(1));put(surface,0x3C,uint32_t(1));
        for(unsigned i=0;i<ptes.size();++i)ptes[i]=(0x180000000ULL+i*4096ULL)|0x99;
    }
    bool memoryReady(uintptr_t map,uintptr_t mem,uintptr_t o,uint64_t n) {
        return ownerReady && map==mapping && mem==memory && o==owner && n<=bytes;
    }
    uint64_t physical(uintptr_t,uint64_t off,uint64_t &span) {
        ++physicalCalls;
        const auto page=off/4096;
        span=shortSegment ? 1 : physicalSpans.empty() ? 4096 : physicalSpans.at(page);
        if(pagewise && span>4096)span=4096;
        return physicalPages.empty() ? physicalBase+off : physicalPages.at(page);
    }
    uint64_t readPTE(uint32_t reg) {
        assert(reg>=0x800000+(gpu>>9));const auto i=((reg-0x800000)*512ULL-gpu)/4096;++reads;
        readOffsets.push_back(i);
        if(i==3 && clearGPUScaling)put(fb,0x4338,0U);
        if(i==3 && changeRecord)put(surface,0x2C,uint32_t(12800));
        if(i==3 && changeOwner)put(controller,0xC0,uintptr_t(0));
        return ptes.at(i);
    }
    SurfaceReadout inspect(uintptr_t logical=0) {return inspectSurface(*this,controller,sizeof(controller),fb,sizeof(fb),owner,reserve,0x100000000ULL,memoryLayout,logical);}
};

// The descriptor contract supplies the physically contiguous length from the
// queried offset. Giving the same inspector one-page extents is an independent
// page-wise reference: it must query every page even if the implementation uses
// larger extents. The oracle still reads every PTE in order and observes the
// same final owner/record checks. No native allocation or DMA is modeled here.
static unsigned comparePagewise(Fixture &f, SurfaceStatus expected) {
    uint8_t controller[sizeof(f.controller)],fb[sizeof(f.fb)],surface[sizeof(f.surface)];
    memcpy(controller,f.controller,sizeof(controller));memcpy(fb,f.fb,sizeof(fb));
    memcpy(surface,f.surface,sizeof(surface));
    f.pagewise=true;f.physicalCalls=f.reads=0;f.readOffsets.clear();
    const auto reference=f.inspect();const auto referenceReads=f.readOffsets;
    const auto referenceCalls=f.physicalCalls;
    memcpy(f.controller,controller,sizeof(controller));memcpy(f.fb,fb,sizeof(fb));
    memcpy(f.surface,surface,sizeof(surface));
    f.pagewise=false;f.physicalCalls=f.reads=0;f.readOffsets.clear();
    const auto candidate=f.inspect();
    static_assert(sizeof(SurfaceReadout)==16*sizeof(uint64_t),"all compared fields are initialized");
    assert(candidate.status==expected && !memcmp(&reference,&candidate,sizeof(candidate)));
    assert(f.readOffsets==referenceReads && f.physicalCalls<=referenceCalls);
    return referenceCalls;
}

static void segments(Fixture &f,unsigned pages,unsigned run) {
    f.bytes=uint64_t(pages)*4096;put(f.surface,0x28,uint32_t(f.bytes));
    f.ptes.resize(pages);f.physicalPages.resize(pages);f.physicalSpans.resize(pages);
    for(unsigned i=0;i<pages;++i) {
        const unsigned start=(i/run)*run,end=start+run<pages ? start+run : pages;
        // Each run is contiguous; the next starts after an unowned gap.
        f.physicalPages[i]=0x180000000ULL+uint64_t(start)*8192+uint64_t(i-start)*4096;
        f.physicalSpans[i]=uint64_t(end-i)*4096;f.ptes[i]=f.physicalPages[i]|0x99;
    }
}

static void testSegmentWalk() {
    Fixture contiguous;segments(contiguous,22500,22500);
    const auto oldCalls=comparePagewise(contiguous,SurfaceStatus::Complete);
    assert(oldCalls==22500 && contiguous.physicalCalls==1 && contiguous.reads==22500);
    for(unsigned i=0;i<contiguous.ptes.size();++i) {
        contiguous.physicalPages[i]+=0x2000000;
        contiguous.ptes[i]=contiguous.physicalPages[i]|0x99;
    }
    comparePagewise(contiguous,SurfaceStatus::Complete);
    assert(contiguous.physicalCalls==1 && contiguous.reads==22500);
    Fixture fragmented;segments(fragmented,128,1);
    assert(comparePagewise(fragmented,SurfaceStatus::Complete)==128);
    assert(fragmented.physicalCalls==128 && fragmented.reads==128);
    Fixture two;segments(two,128,64);
    assert(comparePagewise(two,SurfaceStatus::Complete)==128 && two.physicalCalls==2);
    // The final segment may extend past the inspected surface. Never walk past
    // the owned surface or overflow while using its native contiguous extent.
    Fixture huge;segments(huge,8,8);huge.physicalSpans[0]=UINT64_MAX;
    comparePagewise(huge,SurfaceStatus::Complete);assert(huge.physicalCalls==1 && huge.reads==8);
    for(uint64_t length:{0ULL,1ULL,4095ULL}) {
        Fixture shortSpan;segments(shortSpan,8,8);shortSpan.physicalSpans[0]=length;
        comparePagewise(shortSpan,SurfaceStatus::PTE);assert(shortSpan.physicalCalls==1 && shortSpan.reads==1);
    }
    Fixture boundary;segments(boundary,8,8);boundary.physicalSpans[0]=8191;boundary.physicalSpans[1]=4095;
    comparePagewise(boundary,SurfaceStatus::PTE);assert(boundary.physicalCalls==2 && boundary.reads==2);
    Fixture limit;segments(limit,2,2);
    limit.physicalPages={0x7FFFFFF000ULL,0x8000000000ULL};
    limit.ptes={0x7FFFFFF099ULL,0x8000000099ULL};
    comparePagewise(limit,SurfaceStatus::PTE);assert(limit.reads==2);
    for(uint64_t physical:{uint64_t(0),UINT64_MAX,uint64_t(0x180000001ULL)}) {
        Fixture invalid;segments(invalid,8,8);invalid.physicalPages[0]=physical;
        comparePagewise(invalid,SurfaceStatus::PTE);assert(invalid.reads==1);
    }
    for(unsigned event=0;event<3;++event) {
        Fixture changed;segments(changed,32,32);
        if(event==0)changed.changeRecord=true;
        if(event==1)changed.changeOwner=true;
        if(event==2) {
            put(changed.fb,0x4338,0x20U);put(changed.fb,0x4340,uintptr_t(1));
            changed.clearGPUScaling=true;
        }
        comparePagewise(changed,SurfaceStatus::StateChanged);assert(changed.reads==32);
    }
    unsigned outcomes[4] {};
    uint32_t seed=0x7930A51U;
    for(unsigned sample=0;sample<512;++sample) {
        const auto next=[&]() {seed=seed*1664525U+1013904223U;return seed;};
        const auto pages=1+next()%512,run=1+next()%128;
        const unsigned bad=next()%pages;
        // Enumerate every outcome per layout; the LCG's low bits correlate
        // with a fixed number of draws and must not select the error class.
        for(unsigned kind=0;kind<4;++kind) {
            Fixture f;segments(f,pages,run);
            if(kind==1)f.ptes[bad]^=4096;
            if(kind==2)f.ptes[bad]|=2;
            if(kind==3)f.ptes[bad]&=~1ULL;
            comparePagewise(f,kind ? SurfaceStatus::PTE : SurfaceStatus::Complete);
            assert(f.reads==(kind ? bad+1 : pages));
            ++outcomes[kind];
        }
    }
    for(auto count:outcomes)assert(count==512);
    printf("PASS segment walk: 22500 to 1 descriptor queries, 22500 PTE reads retained; "
           "512 differential layouts, 2048 outcomes (%u valid, %u address, %u local, %u absent) "
           "and boundary/ownership failures\n",outcomes[0],outcomes[1],outcomes[2],outcomes[3]);
}
int main() {
    testSegmentWalk();
    uint64_t sample=UINT64_MAX;
    assert(scanoutSampleOffset(true,60,1920,1080,0,256,256,sample) && sample==(8*60+8)*4096ULL);
    assert(scanoutSampleOffset(true,60,1920,1080,0,960,512,sample) && sample==(16*60+30)*4096ULL);
    assert(scanoutSampleOffset(false,120,1920,1080,0,960,512,sample) && sample==512*7680+960*4);
    assert(scanoutSampleOffset(true,61,1920,1080,32,0,0,sample) && sample==4096);
    assert(!scanoutSampleOffset(true,60,1920,1080,0,257,256,sample));
    assert(!scanoutSampleOffset(true,60,1920,1080,0,256,257,sample));
    assert(!scanoutSampleOffset(true,60,1920,1080,0,1920,256,sample));
    assert(!scanoutSampleOffset(true,60,1920,1080,0,1918,256,sample));
    assert(!scanoutSampleOffset(false,60,1920,1080,0,960,512,sample));
    assert(!scanoutSampleOffset(true,60,1920,1080,1,256,256,sample));
    assert(!scanoutSampleOffset(true,0,1920,1080,0,0,0,sample));

    Fixture f;auto r=f.inspect();assert(r.status==SurfaceStatus::Complete && r.verifiedPages==22500);
    assert(r.gpu==f.gpu && r.bytes==f.bytes && r.pitch==25600);
    // Native GGTT policy permits PAT attributes; the backing identity is exact.
    Fixture native;native.gpu=0x41300000;native.bytes=200ULL*113*4096;native.ptes.resize(size_t(200)*113);
    put(native.surface,4,uint32_t(200));put(native.surface,8,uint32_t(113));
    put(native.surface,0x20,native.gpu);put(native.surface,0x3C,uint32_t(2));
    for(unsigned i=0;i<native.ptes.size();++i)native.ptes[i]=(0x180000000ULL+i*4096ULL)|0x99;
    assert(native.inspect().status==SurfaceStatus::Complete && native.reads==22600);
    Fixture physical;physical.ptes[123]+=4096;assert(physical.inspect().status==SurfaceStatus::PTE);
    Fixture scratch;scratch.ptes[10]=0xdead0001;assert(scratch.inspect().status==SurfaceStatus::PTE);
    Fixture local;local.ptes[10]|=2;assert(local.inspect().status==SurfaceStatus::PTE);
    Fixture invalid;invalid.ptes[10]&=~1ULL;assert(invalid.inspect().status==SurfaceStatus::PTE);
    Fixture stolen;put(stolen.surface,0x20,stolen.reserve-4096);assert(stolen.inspect().status==SurfaceStatus::Range && !stolen.reads);
    Fixture end;put(end.surface,0x20,uint64_t(0x100000000ULL-4096));assert(end.inspect().status==SurfaceStatus::Range);
    Fixture owner;owner.ownerReady=false;assert(owner.inspect().status==SurfaceStatus::Shape && !owner.reads);
    Fixture refs;put(refs.surface,0x38,uint32_t(0));assert(refs.inspect().status==SurfaceStatus::Shape);
    Fixture big;put(big.surface,4,uint32_t(-1));assert(big.inspect().status==SurfaceStatus::Shape);
    Fixture span;span.shortSegment=true;assert(span.inspect().status==SurfaceStatus::PTE);
    Fixture changed;changed.changeRecord=true;assert(changed.inspect().status==SurfaceStatus::StateChanged);
    Fixture changedOwner;changedOwner.changeOwner=true;assert(changedOwner.inspect().status==SurfaceStatus::StateChanged);
    Fixture alternate;put(alternate.fb,0x4340,uintptr_t(1));assert(alternate.inspect().status==SurfaceStatus::Association);
    Fixture scaled;put(scaled.fb,0x4338,0x20U);put(scaled.fb,0x4340,uintptr_t(1));
    assert(scaled.inspect().status==SurfaceStatus::Complete);
    scaled.clearGPUScaling=true;
    assert(scaled.inspect().status==SurfaceStatus::StateChanged);
    assert(scaled.inspect(1).status==SurfaceStatus::Complete); // explicit DSI association
    Fixture noOwner;put(noOwner.controller,0xC0,uintptr_t(0));assert(noOwner.inspect().status==SurfaceStatus::Association);
    assert(!associations(f.controller,sizeof(f.controller),f.fb,sizeof(f.fb),f.owner));
    // Two native FBs share a controller/accelerator, but have distinct
    // memory/map identities, GGTT addresses and physical scatter backing.
    {Fixture a,b;
     put(a.controller,0xD5C,uint32_t(2));put(a.controller,0xD68,reinterpret_cast<uintptr_t>(b.fb));
     put(b.fb,0x1D0,reinterpret_cast<uintptr_t>(a.controller));put(b.fb,0x1DC,uint32_t(1));
     a.reserve=b.reserve=0xE195000;a.gpu=0x41300000;b.gpu=0x48000000;
     b.mapping=0x333000;b.memory=0x444000;b.physicalBase=0x280000000ULL;
     put(a.surface,0x20,a.gpu);put(b.surface,0x20,b.gpu);put(b.surface,0x10,b.mapping);put(b.surface,0x18,b.memory);
     for(unsigned i=0;i<b.ptes.size();++i)b.ptes[i]=(b.physicalBase+4096ULL*i)|0x99;
     const auto first=a.inspect();
     const auto second=inspectSurface(b,a.controller,sizeof(a.controller),b.fb,sizeof(b.fb),b.owner,b.reserve,0x100000000ULL,memoryLayout);
     assert(first.status==SurfaceStatus::Complete && second.status==SurfaceStatus::Complete);
     assert(first.map!=second.map && first.memory!=second.memory && first.gpu+first.bytes<=second.gpu);
     b.ptes.back()=a.ptes.back();
     assert(inspectSurface(b,a.controller,sizeof(a.controller),b.fb,sizeof(b.fb),b.owner,b.reserve,0x100000000ULL,memoryLayout).status==SurfaceStatus::PTE);
     assert(a.inspect().status==SurfaceStatus::Complete);}
    puts("AlderLakeN native accelerator scanout backing fixtures passed");
}
