#include "kern_display13_fb_sysmem.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
#include <algorithm>
using namespace Display13FBSysMem;
constexpr uint64_t Scratch=0x200000001ULL;
struct IO {
    Display13FBMemory::PoolLayout layout;
    std::vector<uint64_t> ptes,physicalPages,workspace;
    unsigned slot,reads {},writes {},physicalCalls {},loseOwnerReadAfter {UINT32_MAX};
    bool owned {true},active {};
    uint64_t ownedEnd {0xE195000};
    unsigned badPhysical {UINT32_MAX},shortPhysical {UINT32_MAX},rejectWrite {UINT32_MAX},loseOwnerAfter {UINT32_MAX};
    unsigned changePhysicalAfter {UINT32_MAX},foreignAfter {UINT32_MAX},startConsumerAfter {UINT32_MAX};
    unsigned runPages {1},tail {};
    unsigned rejectWriteAgain {UINT32_MAX};
    uint64_t unknownOnRejectedWrite {};
    IO(unsigned selected=1) : ptes(0x4000),physicalPages(0x4000),workspace(0x4000),slot(selected) {
        layout.valid=true;layout.count=3;layout.nativePrefix=0x6195000;layout.fixedPoolEnd=0xE195000;
        layout.slots[0]={1,0,0,0x4000000,0x4000,0x7A800000,0};
        for(unsigned s=1;s<3;++s) {
            const uint32_t base=0x6195000+(s-1)*0x4000000;
            layout.slots[s]={0,base,base/4096,0x4000000,0x4000,0,0};
        }
        // Scatter pages deliberately, rather than assuming contiguous RAM.
        for(unsigned i=0;i<physicalPages.size();++i)physicalPages[i]=0x100000000ULL+uint64_t(i)*8192;
    }
    unsigned index(uint32_t address) {
        const auto start=reg(layout.slots[slot],0);assert(address>=start && !((address-start)&7));
        const auto i=(address-start)/8;assert(i<ptes.size());return i;
    }
    uint64_t readPTE(uint32_t address) {++reads;return ptes[index(address)];}
    void writePTE(uint32_t address,uint64_t value) {
        const auto i=index(address);++writes;
        if(writes!=rejectWrite && writes!=rejectWriteAgain)ptes[i]=value;
        else if(unknownOnRejectedWrite)ptes[i]=unknownOnRejectedWrite;
        if(writes==foreignAfter)ptes[3]=0x300000001ULL;
    }
    uint64_t physical(uint64_t offset,uint64_t &span) {
        const auto i=offset/4096;assert(i<physicalPages.size());++physicalCalls;
        span=i==shortPhysical ? 2048 : uint64_t(runPages)*4096+tail;
        return i==badPhysical ? 0 : physicalPages[i]+(physicalCalls>changePhysicalAfter ? 0x10000000 : 0);
    }
    bool ownsWindow(unsigned selected,const Display13FBMemory::Pool &p) {
        return owned && selected==slot && Display13FBMemory::same(p,layout.slots[slot]) &&
            uint64_t(p.base)+p.bytes<=ownedEnd && writes<loseOwnerAfter && reads<loseOwnerReadAfter;
    }
    bool consumersStopped(unsigned,const Display13FBMemory::Pool &) {return !active && writes<startConsumerAfter;}
    Result map() {return install(*this,layout,slot,workspace.data(),workspace.size(),Scratch);}
    void publish() {layout.slots[slot].state=3;layout.slots[slot].descriptor=0x123400;}
    Result unmap() {return remove(*this,layout,slot,workspace.data(),workspace.size(),Scratch);}
};
static void runs(IO &io,unsigned length) {
    io.runPages=length;
    for(unsigned i=0;i<io.physicalPages.size();++i)
        io.physicalPages[i]=0x100000000ULL+4096ULL*(i+i/length);
}
int main() {
    // Scratch must survive the descriptor it replaces. A matching readback
    // cannot prove detachment if any wired page aliases the scratch page.
    for(unsigned i : {0U,8191U,16383U}) {
        IO io;
        io.physicalPages[i]=Scratch & ~1ULL;
        auto a=io.map();
        assert(a.status==Status::Physical && a.firstBadPage==i && !a.mustRetainBacking && !io.writes);
        IO live;
        assert(live.map().status==Status::Complete);
        live.publish();live.writes=0;
        auto b=remove(live,live.layout,live.slot,live.workspace.data(),live.workspace.size(),live.physicalPages[i]|1);
        assert(b.status==Status::Physical && b.firstBadPage==i && b.mustRetainBacking && !live.writes);
    }
    // A later write can disturb a previously posted entry. The native
    // descriptor must stay pinned even when the final posting read succeeds.
    for(unsigned slot : {1U,2U}) {
        IO io(slot);assert(io.map().status==Status::Complete);io.publish();io.writes=0;
        io.foreignAfter=0x4000;
        const auto r=io.unmap();
        assert(r.status==Status::Readback && r.firstBadPage==3 && r.mustRetainBacking);
        assert(r.observed==0x300000001ULL && r.expected==Scratch && io.writes==0x4000);
    }
    {IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=io.reads=0;
     io.loseOwnerReadAfter=2*0x4000+1;
     const auto r=io.unmap();assert(r.status==Status::Ownership && r.mustRetainBacking);}
    for(unsigned length : {1U,7U,512U}) {
        IO io;
        runs(io,length);
        io.tail=2048;
        assert(io.map().status==Status::Complete);
        io.publish();
        auto r=inspect(io,io.layout,1,io.workspace.data(),io.workspace.size());
        assert(r.status==Status::Complete && r.verified==0x4000);
        for(unsigned i=0;i<0x4000;++i)assert(io.ptes[i]==(io.physicalPages[i]|1));
        assert(io.unmap().status==Status::Complete);
        printf("run=%u calls=%u reads=%u writes=%u\n",length,io.physicalCalls,io.reads,io.writes);
        assert(io.physicalCalls==4*((0x4000U+length-1)/length));
    }
    {IO io;runs(io,512);io.changePhysicalAfter=32;
     assert(io.map().status==Status::BackingChanged && !io.writes);}
    {IO io;runs(io,512);io.physicalPages[0]=0x7FFFFFF000ULL;
     auto r=io.map();assert(r.status==Status::Physical && r.firstBadPage==1 && !io.writes);}
    {IO io;runs(io,512);assert(io.map().status==Status::Complete);io.publish();
     io.ptes[17]=Scratch;io.writes=0;
     auto r=io.unmap();assert(r.status==Status::Occupied && r.firstBadPage==17 && !io.writes);}

    for(unsigned slot=1;slot<3;++slot) {
        IO io(slot);const auto a=io.map();assert(a.status==Status::Complete && a.checked==0x4000 &&
            a.written==0x4000 && a.verified==0x4000 && a.mustRetainBacking);
        for(unsigned i=0;i<io.ptes.size();++i)assert(io.ptes[i]==(io.physicalPages[i]|1) && !(io.ptes[i]&2));
        io.publish();io.writes=0;const auto b=io.unmap();assert(b.status==Status::Complete && !b.mustRetainBacking && b.verified==0x4000);
        assert(std::all_of(io.ptes.begin(),io.ptes.end(),[](uint64_t p){return p==Scratch;}));
    }
    {IO io;io.badPhysical=0x3FFF;const auto r=io.map();assert(r.status==Status::Physical && !r.written && !r.mustRetainBacking);}
    {IO io;io.shortPhysical=0x3FFF;assert(io.map().status==Status::Physical && !io.writes);}
    // Empty native slots can contain undefined firmware GGTT words. Include
    // the observed nonpresent value and present-looking residual entries.
    {IO io;for(unsigned i=0;i<io.ptes.size();++i)io.ptes[i]=0xD7DD8B56CBB99446ULL+(i&1);
     assert(io.map().status==Status::Complete);
     for(unsigned i=0;i<io.ptes.size();++i)assert(io.ptes[i]==(io.physicalPages[i]|1));}
    {IO io;io.ptes.back()=0x300000001ULL;io.owned=false;const auto before=io.ptes;
     assert(io.map().status==Status::Ownership && !io.writes && io.ptes==before);}
    {IO io;io.publish();const auto before=io.ptes;
     assert(io.map().status==Status::Layout && !io.writes && io.ptes==before);}
    {IO io;io.ownedEnd=0x6195000;assert(io.map().status==Status::Ownership && !io.reads && !io.writes);}
    {IO io;io.active=true;const auto r=io.map();assert(r.status==Status::Ownership && !r.written && !r.mustRetainBacking);}
    {IO io;io.startConsumerAfter=3;const auto r=io.map();assert(r.status==Status::Ownership && r.written==3 && r.mustRetainBacking);}
    {IO io;io.rejectWrite=7;const auto r=io.map();assert(r.status==Status::Readback && r.written==7 && r.mustRetainBacking);}
    {IO io;io.loseOwnerAfter=3;const auto r=io.map();assert(r.status==Status::Ownership && r.written==3 && r.mustRetainBacking);}
    {IO io;io.changePhysicalAfter=0x4000+3;const auto r=io.map();assert(r.status==Status::BackingChanged && r.written==3 && r.mustRetainBacking);}
    {IO io;const auto r=install(io,io.layout,0,io.workspace.data(),io.workspace.size(),Scratch);
     assert(r.status==Status::Layout && !io.reads && !io.writes);}
    {IO io;const auto r=install(io,io.layout,1,io.workspace.data(),1,Scratch);
     assert(r.status==Status::Layout && !io.reads && !io.writes);}
    {IO io;const auto r=install(io,io.layout,1,io.workspace.data(),io.workspace.size(),Scratch|2);
     assert(r.status==Status::Layout && !io.reads && !io.writes);}
    {IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=0;io.active=true;
     const auto r=io.unmap();assert(r.status==Status::Ownership && !r.written && r.mustRetainBacking);}
    {IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=0;io.ptes.back()=Scratch;
     const auto r=io.unmap();assert(r.status==Status::Occupied && !r.written && r.mustRetainBacking);}
    for(unsigned dropped : {1U, 7U, 0x4000U}) {
        IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=0;io.rejectWrite=dropped;
        const auto r=io.unmap();
        assert(r.status==Status::Complete && r.verified==0x4000 && r.written==0x4001 && !r.mustRetainBacking);
        assert(std::all_of(io.ptes.begin(),io.ptes.end(),[](uint64_t p){return p==Scratch;}));
    }
    {IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=0;
     io.rejectWrite=7;io.rejectWriteAgain=8;
     const auto r=io.unmap();assert(r.status==Status::Readback && r.written==8 && r.mustRetainBacking);
     assert(r.verified==6 && io.ptes[6]==(io.physicalPages[6]|1));}
    {IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=0;io.rejectWrite=7;
     io.unknownOnRejectedWrite=UINT64_MAX;
     const auto r=io.unmap();assert(r.status==Status::Readback && r.written==7 && r.mustRetainBacking);
     assert(io.ptes[6]==UINT64_MAX);}
    for(bool ownerLoss : {false, true}) {
        IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=0;io.rejectWrite=7;
        if(ownerLoss)io.loseOwnerAfter=7;else io.startConsumerAfter=7;
        const auto r=io.unmap();assert(r.status==Status::Ownership && r.written==7 && r.mustRetainBacking);
        assert(io.ptes[6]==(io.physicalPages[6]|1));
    }
    {IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=0;io.foreignAfter=2;
     const auto r=io.unmap();assert(r.status==Status::Occupied && r.written==3 && r.mustRetainBacking);}
    for(unsigned slot=1;slot<3;++slot) {
        IO io(slot);assert(io.map().status==Status::Complete);io.publish();io.writes=0;io.active=true;
        auto verify=[&]() {return inspect(io,io.layout,slot,io.workspace.data(),io.workspace.size());};
        auto r=verify();assert(r.status==Status::Complete && r.verified==0x4000 && !r.written && !io.writes && r.mustRetainBacking);
        io.ptes.back()=Scratch;r=verify();assert(r.status==Status::Readback && r.firstBadPage==0x3FFF && !io.writes);
        io.ptes.back()=io.physicalPages.back()|1;io.changePhysicalAfter=0;
        assert(verify().status==Status::BackingChanged && !io.writes);io.changePhysicalAfter=UINT32_MAX;
        io.owned=false;io.reads=0;assert(verify().status==Status::Ownership && !io.reads && !io.writes);
    }
    {IO io;assert(io.map().status==Status::Complete);io.publish();io.writes=0;io.reads=0;io.loseOwnerReadAfter=0x4000;
     const auto r=inspect(io,io.layout,1,io.workspace.data(),io.workspace.size());
     assert(r.status==Status::Ownership && r.verified==0x4000 && !io.writes);}
    puts("PASS fixed SysMem GGTT: 2 scatter windows, all-page preflight before writes, actual ownership, empty-window initialization, live mapping preservation, bounded failures/pinning and stopped-consumer scratch retirement.");
}
