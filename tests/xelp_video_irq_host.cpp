#include "kern_xelp_video_irq.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace XELPVideoIRQ;
struct FixtureIO {
    uint32_t identity {};
    uint32_t selected {};
    uint32_t mask[3] {0x12340020U,0x56780040U,0x9abc0080U};
    uint32_t bankAck {};
    unsigned acknowledgements {};
    uint64_t clock {};
    uint64_t now() { clock+=100000;return clock; }
    uint32_t read(uint32_t reg) {
        if(reg==Identity)return identity;
        for(unsigned i=0;i<3;++i)if(reg==masks[i])return mask[i];
        assert(false);return 0;
    }
    void write(uint32_t reg,uint32_t value) {
        if(reg==Selector){selected=value;return;}
        if(reg==Identity){assert(value==Valid);identity=0;++acknowledgements;return;}
        if(reg==Bank){bankAck=value;return;}
        for(unsigned i=0;i<3;++i)if(reg==masks[i]){mask[i]=value;return;}
        assert(false);
    }
};
}

int main() {
    using namespace XELPVideoIRQ;
    // All three admitted class/instance identities, all native event bits.
    const uint32_t identities[]={Valid|(1U<<16),Valid|(1U<<16)|(2U<<20),Valid|(2U<<16)};
    for(unsigned n=0;n<3;++n) {
        assert(slot(identities[n])==static_cast<int>(n));
        FixtureIO io;State state;uint64_t events=0;
        io.identity=identities[n]|0x111U;
        service(io,state,bits[n],events,false);
        assert(events==((1ULL<<(3+n))|(1ULL<<(15+n))|(1ULL<<(9+n))));
        assert(io.selected==bits[n] && io.acknowledgements==1 && io.bankAck==bits[n]);
        assert(!state.pending && !state.timeouts && state.delayMS==1);
    }
    assert(slot(Valid|(1U<<16)|(1U<<20))==-1);
    assert(slot(Valid|(3U<<16))==-1);

    // Missing identity must quarantine the selector, not dispatch an event.
    // Retry recovers a late identity and restores its original mask.
    FixtureIO io;State state;uint64_t events=0;
    service(io,state,bits[0],events,false);
    assert(!events && state.pending==bits[0] && state.timeouts==1);
    assert(io.mask[0]==0x1234ffffU && io.bankAck==bits[0]);
    service(io,state,0,events,true);
    assert(!events && state.pending==bits[0] && state.delayMS==2 && state.retries==1);
    io.identity=identities[0]|1U;
    service(io,state,0,events,true);
    assert(events==(1ULL<<3) && !state.pending && state.resolved==1);
    assert(state.delayMS==1 && io.mask[0]==0x12340020U && io.acknowledgements==1);

    // Retiring a pending software obligation resets the retry delay.
    state.pending=bits[0]|bits[2];state.delayMS=100;
    retire(state);
    assert(!state.pending && state.retired==2 && state.delayMS==1);
    std::puts("PASS portable video IRQ dispatch, quarantine, retry and retirement");
}
