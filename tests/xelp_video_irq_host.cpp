#include "kern_xelp_video_irq.hpp"
#include <array>
#include <cstdlib>
#include <cstdio>
#include <iterator>

namespace {
using namespace XELPVideoIRQ;
// Test checks must remain active even when NDEBUG is defined.
void require(bool condition) {
    if(!condition)std::abort();
}
struct FixtureIO {
    uint32_t identity {};
    bool latePeer {};
    bool foreignBurst {};
    bool checkedAfterBudget {};
    uint32_t selected {};
    std::array<uint32_t,3> mask {0x12340020U,0x56780040U,0x9abc0080U};
    uint32_t bankAck {};
    uint32_t bank {};
    unsigned acknowledgements {};
    std::array<unsigned,3> maskReads {}, maskWrites {};
    uint64_t clock {},wall {},pollNS {};
    uint64_t sampleCostNS {};
    unsigned scheduleSamples {};
    uint64_t nowNS() {
        ++scheduleSamples;
        const auto now=wall;
        wall+=sampleCostNS;
        return now;
    }
    uint64_t identityDeadline() {wall+=pollNS;clock+=100000;return clock+100000;}
    bool beforeDeadline(uint64_t deadline) {
        if(foreignBurst) {
            if(acknowledgements>=4)checkedAfterBudget=true;
            return true;
        }
        clock+=100000;
        return clock<deadline;
    }
    uint32_t loadRegister(uint32_t reg) {
        if(reg==Identity)return identity;
        if(reg==Bank)return bank;
        for(unsigned i=0;i<std::size(masks);++i)if(reg==masks[i]){++maskReads.at(i);return mask.at(i);}
        std::abort();
    }
    // The production template expects a callable member named read.
    // This accessor returns one scalar, never a POSIX byte-buffer transfer.
    struct RegisterReader {
        FixtureIO &owner;
        uint32_t operator()(uint32_t reg) const {return owner.loadRegister(reg);}
    };
    RegisterReader read{*this};
    FixtureIO()=default;
    FixtureIO(const FixtureIO &)=delete;
    FixtureIO &operator=(const FixtureIO &)=delete;
    struct RegisterWrite {
        uint32_t address;
        uint32_t value;
    };
    void storeRegister(RegisterWrite request) {
        const auto reg=request.address;
        const auto value=request.value;
        if(reg==Selector){
            selected=value;
            if(foreignBurst)identity=Valid|(7U<<16)|1U;
            if(latePeer && value==bits[1])identity=Valid|(1U<<16)|1U;
            return;
        }
        if(reg==Identity){require(value==Valid);identity=0;++acknowledgements;return;}
        if(reg==Bank){bankAck=value;return;}
        for(unsigned i=0;i<std::size(masks);++i)if(reg==masks[i]){++maskWrites.at(i);mask.at(i)=value;return;}
        std::abort();
    }
    // The template's fixed two-argument callback is adapted at the boundary.
    struct RegisterWriter {
        FixtureIO &owner;
        void operator()(uint32_t address,uint32_t value) const {
            owner.storeRegister({address,value});
        }
    };
    RegisterWriter write{*this};
    void service(State &state,uint32_t snapshot,uint64_t &events,bool retry) {
        bank=snapshot;
        XELPVideoIRQ::service(*this,state,events,retry);
    }
};
}

// The same wall-clock workload runs through both production policies.
// A hung VCS0 reaches 100 ms at t=127. Eight transient VECS faults
// recover at t=129..143. None should need VCS0's mask or selector.
static unsigned mixedLoad(bool independent) {
    FixtureIO io;
    State s;
    uint64_t events=0;
    const auto original=io.mask;
    enum class Source : uint8_t {Interrupt, Timer};
    auto step=[&](unsigned ms,Source source,uint32_t bank) {
        const bool retry=source==Source::Timer;
        io.wall=uint64_t(ms)*1000000;
        io.bank=bank;
        events=0;
        if(independent)serviceScheduled(io,s,events,retry);
        else service(io,s,events,retry);
        require(io.bankAck==bank);
    };
    step(0,Source::Interrupt,1);
    for(unsigned ms:{1U,3U,7U,15U,31U,63U,127U})step(ms,Source::Timer,0);
    require(s.delayMS==100 && s.pending==1);
    const auto before=io.maskWrites.at(0);
    for(unsigned ms=128;ms<144;ms+=2) {
        step(ms,Source::Interrupt,0x80000000U);
        require(s.delayMS==1 && !events);
        io.identity=Valid|(2U<<16)|1U;
        step(ms+1,Source::Timer,0);
        require(events==32 && s.pending==1 && io.mask.at(2)==original.at(2));
    }
    const auto writes=io.maskWrites.at(0)-before;
    if(independent) {
        require(s.delayMS==84 && writes==0);
        const auto retries=s.retries;
        step(226,Source::Timer,0);
        require(!events && s.retries==retries && s.delayMS==1);
        io.identity=Valid|(1U<<16)|1U;
        step(227,Source::Timer,0);
        require(events==8 && !s.pending && io.mask==original && s.resolved==9);
    }
    return writes;
}

int main() {
    // A selector times out while its peer crosses a deadline. No second
    // poll under the same IRQ lock, and no new millisecond of backoff for
    // the peer. A peer still in the future keeps its remaining interval.
    for(unsigned skew : {50000U,100000U,125000U}) {
        FixtureIO io;
        State s;
        uint64_t events=0;
        io.bank=1;
        serviceScheduled(io,s,events,false);
        io.wall=skew;
        io.bank=4;
        serviceScheduled(io,s,events,false);
        io.wall=1000000;
        io.bank=0;
        io.pollNS=100000;
        serviceScheduled(io,s,events,true);
        require(!events && s.pending==5 && io.maskWrites.at(1)==1);
        require(s.schedule.slots[0].dueNS==3100000 && s.schedule.slots[1].dueNS==1000000+skew);
        std::printf("skew=%u ns, peer timer=%u us\n",skew,s.schedule.delayUS);
        require(s.schedule.delayUS==(skew>100000 ? 25U : 1U));
        io.wall+=uint64_t(s.schedule.delayUS)*1000;
        io.identity=Valid|(1U<<16)|(2U<<20)|1U;
        serviceScheduled(io,s,events,true);
        require(events==16 && s.pending==1 && s.schedule.slots[0].dueNS==3100000);
    }
    // After the original timer owner has retired, the first sample
    // can precede a surviving engine's deadline by less than one clock read.
    // Do not poll early, or add a millisecond if it crosses while rearming.
    for(unsigned lead : {500U,2500U}) {
        FixtureIO hw;
        State pending;
        uint64_t observed=0;
        hw.bank=4;
        serviceScheduled(hw,pending,observed,false);
        hw.bank=0;
        hw.wall=1000000-lead;
        hw.sampleCostNS=500;
        hw.identity=Valid|(1U<<16)|(2U<<20)|1U;
        serviceScheduled(hw,pending,observed,true);
        require(observed==0 && pending.retries==0 && hw.maskReads.at(1)==1 && hw.bankAck==4);
        std::printf("early by %u ns, rearm=%u us\n",lead,pending.schedule.delayUS);
        require(pending.schedule.delayUS==(lead==500 ? 1U : 2U));
        hw.wall+=uint64_t(pending.schedule.delayUS)*1000;
        serviceScheduled(hw,pending,observed,true);
        require(observed==16 && pending.pending==0 && pending.retries==1 && hw.acknowledgements==1);
    }
    // Every selector can own the earliest deadline. Introduce three
    // staggered faults, back off the oldest, then retire the survivors.
    constexpr unsigned permutations[][3] = {
        {1U, 4U, 0x80000000U}, {1U, 0x80000000U, 4U},
        {4U, 1U, 0x80000000U}, {4U, 0x80000000U, 1U},
        {0x80000000U, 1U, 4U}, {0x80000000U, 4U, 1U},
    };
    for (const auto &order : permutations) {
        const unsigned first = order[0], second = order[1], third = order[2];
        RetrySchedule deadlines;
        deadlines.update(first,0,0);
        deadlines.update(first|second,0,300000);
        deadlines.update(first|second|third,0,800000);
        require(deadlines.nextNS==1000000);
        deadlines.update(first|second|third,first,1000000);
        require(deadlines.nextNS==1300000);
        deadlines.update(first|third,0,1300000);
        require(deadlines.nextNS==1800000);
        deadlines.update(first,0,1800000);
        require(deadlines.nextNS==3000000);
        deadlines.update(0,0,3000000);
        require(deadlines.nextNS==UINT64_MAX);
        deadlines.update(first,0,UINT64_MAX-500000);
        require(deadlines.nextNS==UINT64_MAX);
        require(!deadlines.due(first,UINT64_MAX-1) && deadlines.due(first,UINT64_MAX)==first);
    }
    RetrySchedule schedule;
    require(schedule.update(1,0,0)==1 && schedule.delayUS==1000);
    require(schedule.update(1,0,749999)==1 && schedule.delayUS==251);
    require(schedule.update(1,0,999999)==1 && schedule.delayUS==1);
    require(!schedule.due(1,999999) && schedule.due(1,1000000)==1);
    require(schedule.update(1,0,1000000)==1 && schedule.delayUS==1000);
    const auto legacy=mixedLoad(false),isolated=mixedLoad(true);
    require(legacy==16 && isolated==0);
    std::printf("VCS0 mask writes during eight VECS recoveries %u -> %u\n",legacy,isolated);
    {
        FixtureIO io;
        State s;
        uint64_t events=0;
        const auto original=io.mask;
        io.bank=1;
        serviceScheduled(io,s,events,false);
        io.wall=1000000;
        io.bank=0;
        serviceScheduled(io,s,events,true);
        require(s.delayMS==2);
        io.bank=4;
        serviceScheduled(io,s,events,false);
        io.wall=2000000;
        io.bank=1; // masked reassertion and a late VCS0 identity on VCS2
        io.identity=Valid|(1U<<16)|1U;
        serviceScheduled(io,s,events,true);
        require(events==8 && s.pending==4 && io.mask.at(0)==original.at(0));
        require(io.bankAck==1 && s.resolved==1 && s.delayMS==2);
        retire(s);
        io.bank=4;
        serviceScheduled(io,s,events,false);
        require(s.delayMS==1 && s.retired==1);
    }
    // Four foreign identities exhaust the selector budget. No next poll
    // remains to gate, but the final ACK and quarantine must still happen.
    {
        FixtureIO burst;
        burst.foreignBurst=true;
        State pending;
        uint64_t observed=0;
        burst.service(pending,bits[0],observed,false);
        require(observed==0 && pending.pending==bits[0] && burst.bankAck==bits[0]);
        require(burst.acknowledgements==4 && pending.foreign==4 && pending.unknown==4);
        require(!burst.checkedAfterBudget);
    }
    using namespace XELPVideoIRQ;
    // All three admitted class/instance identities, all native event bits.
    const std::array<uint32_t,3> identities={Valid|(1U<<16),Valid|(1U<<16)|(2U<<20),Valid|(2U<<16)};
    for(unsigned n=0;n<3;++n) {
        require(slot(identities.at(n))==static_cast<int>(n));
        FixtureIO io;State state;uint64_t events=0;
        io.identity=identities.at(n)|0x111U;
        io.service(state,bits[n],events,false);
        require(events==((1ULL<<(3+n))|(1ULL<<(15+n))|(1ULL<<(9+n))));
        require(io.selected==bits[n] && io.acknowledgements==1 && io.bankAck==bits[n]);
        require(!state.pending && !state.timeouts && state.delayMS==1);
    }
    require(slot(Valid|(1U<<16)|(1U<<20))==-1);
    require(slot(Valid|(3U<<16))==-1);

    // Same healthy peer workload with and without a live timer. Without
    // a timer, the host needs a fresh residual delay even for an unchanged set.
    for(unsigned armed : {0U,1U}) {
        FixtureIO hw;
        State pending;
        uint64_t observed=0;
        hw.bank=1;
        serviceScheduled(hw,pending,observed,false);
        const auto before=hw.scheduleSamples;
        for(unsigned i=1;i<=90;++i) {
            hw.wall=10000ULL*i;
            observed=0;
            hw.bank=4;
            hw.identity=identities.at(1)|1U;
            serviceScheduled(hw,pending,observed,false,armed);
            require(observed==16 && hw.bankAck==4 && hw.acknowledgements==i);
            require(pending.pending==1 && pending.schedule.slots[0].dueNS==1000000);
            if(!armed)require(pending.schedule.delayUS==1000-10*i);
        }
        std::printf("armed=%u peer scheduler samples=%u\n",armed,hw.scheduleSamples-before);
        require(hw.scheduleSamples-before==(armed ? 0U : 90U));
        // A new timeout needs a deadline even with the previous timer live.
        hw.bank=4;
        observed=0;
        serviceScheduled(hw,pending,observed,false,armed);
        require(!observed && pending.pending==5 && pending.schedule.slots[1].dueNS==1900000);
        hw.wall=1000000;
        hw.bank=0;
        hw.identity=identities.at(0)|1U;
        serviceScheduled(hw,pending,observed,true);
        require(observed==8 && pending.pending==4 && pending.schedule.delayUS==900);
    }

    // A successful final retry needs the admission timestamp only. A
    // fresh fault after recovery must start at 1 ms, even after backoff.
    // Count scheduler samples separately from the latch polling deadline.
    for(unsigned n=0;n<3;++n) {
        FixtureIO hw;
        State pending;
        uint64_t observed=0;
        const auto original=hw.mask;
        hw.bank=bits[n];
        serviceScheduled(hw,pending,observed,false);
        hw.bank=0;
        hw.wall=1000000;
        serviceScheduled(hw,pending,observed,true);
        require(!observed && pending.pending==bits[n] && pending.schedule.delayUS==2000);
        hw.wall=3000000;
        hw.identity=identities.at(n)|1U;
        const auto before=hw.scheduleSamples;
        serviceScheduled(hw,pending,observed,true);
        require(observed==(1ULL<<(3+n)) && !pending.pending && hw.mask==original);
        require(hw.acknowledgements==1 && pending.resolved==1 && pending.delayMS==1);
        std::printf("slot=%u final retry scheduler samples=%u\n",n,hw.scheduleSamples-before);
        require(hw.scheduleSamples-before==1);
        observed=0;
        hw.bank=bits[n];
        serviceScheduled(hw,pending,observed,false);
        require(!observed && pending.pending==bits[n] && pending.schedule.delayUS==1000);
        require(pending.schedule.slots[n].dueNS==4000000);
    }
    // A late identity can resolve a masked peer without a timer retry.
    // Restore only the low half, preserving a new high half. Reassert on
    // ambiguous reads even when the requested value is also all ones.
    for(unsigned n=0;n<3;++n) {
        for(auto current : {0x5678ffffU,0x56780001U,UINT32_MAX}) {
            FixtureIO hw;
            State pending;
            uint64_t observed=0;
            hw.mask.at(n)=0x1234ffffU;
            hw.service(pending,bits[n],observed,false);
            hw.mask.at(n)=current;
            hw.identity=identities.at(n)|1U;
            const auto peer=bits[(n+1)%3];
            hw.service(pending,peer,observed,false);
            require(observed==(1ULL<<(3+n)) && pending.pending==peer && pending.resolved==1);
            require(hw.acknowledgements==1 && hw.bankAck==peer && hw.maskReads.at(n)==2);
            require(hw.mask.at(n)==(current|0xffffU));
            std::printf("late slot=%u current=%x writes=%u\n",n,current,hw.maskWrites.at(n));
            require(hw.maskWrites.at(n)==(current==0x5678ffffU ? 0U : 1U));
        }
    }
    // A bank snapshot may outlive its enable. Preserve fully masked
    // low halves through timeouts, without suppressing any latch work.
    for(unsigned n=0;n<3;++n) {
        FixtureIO hw;State pending;uint64_t observed=0;
        hw.mask.at(n)=0x1234ffffU;
        hw.service(pending,bits[n],observed,false);
        require(hw.bankAck==bits[n] && pending.pending==bits[n] && pending.saved[n]==0xffffU);
        for(unsigned retry=0;retry<1000;++retry)hw.service(pending,0,observed,true);
        require(!observed && pending.timeouts==1001 && pending.delayMS==100);
        hw.mask.at(n)=0x4567ffffU;
        hw.identity=identities.at(n)|1U;
        hw.service(pending,0,observed,true);
        require(!pending.pending && observed==(1ULL<<(3+n)) && hw.acknowledgements==1);
        require(hw.mask.at(n)==0x4567ffffU && hw.maskReads.at(n)==1002);
        std::printf("slot=%u already masked, writes=%u\n",n,hw.maskWrites.at(n));
        require(hw.maskWrites.at(n)==0);
    }
    // Do not infer a valid mask from an all-ones MMIO response. A low
    // half that drifted since quarantine also needs the original writes.
    for(auto value : {UINT32_MAX,0x56781234U}) {
        FixtureIO hw;State pending;uint64_t observed=0;
        hw.mask.at(0)=0x1234ffffU;
        hw.service(pending,bits[0],observed,false);
        hw.mask.at(0)=value;
        hw.service(pending,0,observed,true);
        require(hw.maskWrites.at(0)==2 && hw.mask.at(0)==(value|0xffffU));
        require(pending.pending==bits[0] && !observed && pending.timeouts==2);
    }
    // A fresh quarantine and an unresolved retry each need one mask read.
    // The serialized retry restores then requarantines from the same snapshot,
    // preserving the original low bits, including after a repeated timeout.
    for(unsigned n=0;n<3;++n) {
        FixtureIO fresh;State pending;uint64_t observed=0;
        const auto original=fresh.mask.at(n);
        fresh.service(pending,bits[n],observed,false);
        require(fresh.maskReads.at(n)==1 && fresh.maskWrites.at(n)==1);
        require(pending.pending==bits[n] && pending.saved[n]==(original&0xffffU));
        require(fresh.mask.at(n)==(original|0xffffU) && fresh.bankAck==bits[n] && observed==0);
        fresh.service(pending,0,observed,true);
        require(fresh.maskReads.at(n)==2 && fresh.maskWrites.at(n)==3);
        require(pending.saved[n]==(original&0xffffU) && pending.delayMS==2);
        require(fresh.mask.at(n)==(original|0xffffU));
        fresh.identity=identities.at(n)|1U;
        fresh.service(pending,0,observed,true);
        require(fresh.maskReads.at(n)==3 && fresh.maskWrites.at(n)==4);
        require(pending.pending==0 && fresh.mask.at(n)==original);
        require(observed==(1ULL<<(3+n)) && pending.delayMS==1);
    }
    // A retry can also acquire a new obligation from the bank snapshot. Reuse
    // only the old source's in-call snapshot; read and save the new mask once.
    {
        FixtureIO mixed;State pending;uint64_t observed=0;
        const auto original=mixed.mask;
        mixed.service(pending,bits[0],observed,false);
        // Upper mask bits may differ between calls and must be sampled anew.
        mixed.mask.at(0)=0x7654ffffU;
        mixed.service(pending,bits[1],observed,true);
        require(mixed.maskReads.at(0)==2 && mixed.maskWrites.at(0)==3);
        require(mixed.maskReads.at(1)==1 && mixed.maskWrites.at(1)==1);
        require(mixed.maskReads.at(2)==0 && mixed.maskWrites.at(2)==0);
        require(pending.pending==(bits[0]|bits[1]) && observed==0);
        require(pending.saved[0]==(original.at(0)&0xffffU));
        require(pending.saved[1]==(original.at(1)&0xffffU));
        require(mixed.mask.at(0)==0x7654ffffU && mixed.mask.at(1)==(original.at(1)|0xffffU));
        require(mixed.bankAck==bits[1]);
    }
    // A late peer resolves a newly pending source before quarantine.
    // Only the remaining source needs its mask saved and programmed.
    {
        FixtureIO peer;State pending;uint64_t observed=0;
        peer.latePeer=true;
        peer.service(pending,bits[0]|bits[1],observed,false);
        require(peer.maskReads.at(0)==0 && peer.maskWrites.at(0)==0);
        require(peer.maskReads.at(1)==1 && peer.maskWrites.at(1)==1);
        require(pending.pending==bits[1] && pending.resolved==1);
        require(observed==(1ULL<<3) && peer.acknowledgements==1);
        require(peer.bankAck==(bits[0]|bits[1]));
    }

    // Missing identity must quarantine the selector, not dispatch an event.
    // Retry recovers a late identity and restores its original mask.
    FixtureIO io;State state;uint64_t events=0;
    io.service(state,bits[0],events,false);
    require(!events && state.pending==bits[0] && state.timeouts==1);
    require(io.mask.at(0)==0x1234ffffU && io.bankAck==bits[0]);

    // A VECS completion does not need to touch the quarantined VCS mask.
    const auto quarantinedReads=io.maskReads.at(0);
    const auto quarantinedWrites=io.maskWrites.at(0);
    io.identity=identities.at(2)|1U;
    io.service(state,bits[2],events,false);
    require(events==(1ULL<<5) && state.pending==bits[0] && io.bankAck==bits[2]);
    require(io.maskReads.at(0)==quarantinedReads && io.maskWrites.at(0)==quarantinedWrites);
    require(io.mask.at(0)==0x1234ffffU);
    events=0;
    io.service(state,0,events,true);
    require(!events && state.pending==bits[0] && state.delayMS==2 && state.retries==1);
    io.identity=identities.at(0)|1U;
    const auto retryWrites=io.maskWrites.at(0);
    io.service(state,0,events,true);
    require(events==(1ULL<<3) && !state.pending && state.resolved==1);
    require(state.delayMS==1 && io.mask.at(0)==0x12340020U && io.acknowledgements==2);
    require(io.maskWrites.at(0)==retryWrites+1);

    // Retiring a pending software obligation resets the retry delay.
    state.pending=bits[0]|bits[2];state.delayMS=100;
    retire(state);
    require(!state.pending && state.retired==2 && state.delayMS==1);
    std::puts("PASS portable video IRQ dispatch, quarantine, retry and retirement");
}
