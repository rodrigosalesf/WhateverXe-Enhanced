// Gen11+ bank1 shares one DATA_VALID latch between VCS and VECS. A valid
// identity is acknowledged before the next selector, and routed by its own
// class/instance. Linux v6.12 intel_gt_irq.c defines the latch/bank ordering;
// event numbers and mask ownership are from the fixed TGL donor.
#ifndef KERN_XELP_VIDEO_IRQ_HPP
#define KERN_XELP_VIDEO_IRQ_HPP
#include <stdint.h>
namespace XELPVideoIRQ {
constexpr uint32_t Selector=0x190074,Identity=0x190064,Valid=1U<<31;
constexpr uint32_t Bank=0x19001c;
constexpr uint64_t IdentityPollTimeoutNS=100000;
// Slot order follows the fixed donor's event columns. Bank 1 selector bits
// and identity class/instance fields use separate hardware encodings.
enum EngineSlot : int { VCS0Slot, VCS2Slot, VECS0Slot };
constexpr uint32_t selectorBits[]={1U<<0,1U<<2,1U<<31};
constexpr uint32_t Owned=selectorBits[VCS0Slot]|selectorBits[VCS2Slot]|selectorBits[VECS0Slot];
// Preserve the internal helper name used by existing Enhanced CPU contracts.
constexpr const uint32_t (&bits)[3]=selectorBits;
constexpr uint32_t masks[3]={0x1900a8,0x1900ac,0x1900d0};
// Per-selector monotonic deadlines. One callout still owns the shared latch.
// Keep deadlines across unrelated interrupts, never across class-enable.
struct RetrySchedule {
    struct Slot {
        uint64_t dueNS {};
        uint32_t intervalMS {};
    } slots[3] {};
    // The schedule and its absolute minimum are updated together under
    // the IRQ lock. A callback may still be armed for an older, earlier
    // target. Keep that backend state separate from the live minimum.
    uint64_t nextNS {UINT64_MAX};
    uint32_t delayUS {1000};
    static constexpr uint64_t Millisecond=1000000;

    uint32_t due(uint32_t pending,uint64_t now) const {
        uint32_t result=0;
        for(unsigned n=0;n<3;++n)
            if((pending&selectorBits[n]) && slots[n].dueNS<=now)result|=selectorBits[n];
        return result;
    }

    uint32_t update(uint32_t pending,uint32_t attempted,uint64_t now) {
        if(!pending) { *this={};return 1; }
        uint64_t nearest=UINT64_MAX;
        for(unsigned n=0;n<3;++n) {
            auto &slot=slots[n];
            if(!(pending&selectorBits[n])) { slot={};continue; }
            if(!slot.intervalMS || (attempted&selectorBits[n])) {
                const auto prior=slot.intervalMS;
                slot.intervalMS=!prior ? 1 : prior<50 ? prior*2 : 100;
                const auto span=slot.intervalMS*Millisecond;
                slot.dueNS=now>UINT64_MAX-span ? UINT64_MAX : now+span;
            }
            if(slot.dueNS<nearest)nearest=slot.dueNS;
        }
        nextNS=nearest;
        // Preserve the fractional millisecond left on a peer's deadline.
        // Round up at the backend's microsecond resolution. Keep the old
        // positive retry floor for already overdue work.
        const auto us=nearest<=now ? 1000ULL : 1+(nearest-now-1)/1000;
        delayUS=static_cast<uint32_t>(us>100000 ? 100000 : us);
        return (delayUS+999)/1000;
    }
};
struct State {
    RetrySchedule schedule {};
    uint32_t pending {},saved[3] {},delayMS {1},present {Owned};
    uint64_t timeouts {},foreign {},unknown {},retries {},resolved {},retired {};
    uint32_t lastIdentity {},lastSelector {};
};
inline int slot(uint32_t identity) {
    const auto cls=(identity>>16)&7,instance=(identity>>20)&63;
    return cls==1 && instance==0 ? VCS0Slot : cls==1 && instance==2 ? VCS2Slot :
        cls==2 && instance==0 ? VECS0Slot : -1;
}
inline void dispatch(unsigned n,uint32_t identity,uint64_t &events) {
    if(identity&1)events|=1ULL<<(3+n);
    if(identity&0x10)events|=1ULL<<(15+n);
    if(identity&0x100)events|=1ULL<<(9+n);
}
// The timer and a late identity on a peer both restore quarantined
// mask bits. Always sample the live high half. Only mask registers are
// plain state. Preserve the write on ambiguous all-ones reads.
template<class IO> uint32_t restoreMask(IO &io,unsigned n,uint32_t saved) {
    const auto current=io.read(masks[n]);
    const auto restored=(current&0xffff0000U)|saved;
    if(current==UINT32_MAX || restored!=current)io.write(masks[n],restored);
    return current;
}
// Caller serializes the shared latch and bank snapshot, not just one engine.
// Unresolved selectors survive the parent W1C as software obligations. Masking
// only their low 16 bits prevents a stuck producer from spinning the IRQ line.
// The fixed donor changes these masks only in class-enable, which starts a new
// epoch. Requestor enable/disable changes counts, not these mask registers.
// A timer retry temporarily restores the saved bits before selecting: it can
// acquire a late identity even if masked engines do not populate the latch.
template<class IO> void service(IO &io,State &s,uint64_t &events,bool retry,uint32_t requested=Owned) {
    const auto old=s.pending;
    // Native class-enable is the only other mask writer and retires the
    // entire software epoch. Only the retry path opens a quarantined mask.
    const auto opened=retry ? old&requested : 0U;
    const auto stillMasked=old&~opened;
    // Fixed engine fields keep this IRQ snapshot on the stack without libc++.
    struct {
        uint32_t vcs0 {},vcs2 {},vecs {};
        uint32_t &at(unsigned n) {
            if(n==0)return vcs0;
            if(n==1)return vcs2;
            return vecs; // Every caller iterates exactly the three owned slots.
        }
    } retryMasks;
    if(retry) {
        ++s.retries;
        for(unsigned n=0;n<3;++n)if((opened&selectorBits[n])!=0) {
            retryMasks.at(n)=restoreMask(io,n,s.saved[n]);
        }
    }
    // Capture the locked bank after unmasking retry sources. A masked
    // reassertion must be included in the same W1C that retires its identity.
    const auto snapshot=io.read(Bank);
    uint32_t todo=(snapshot&Owned)|old,completed=0;
    todo&=~stillMasked; // The timer owns quarantined selectors.
    for(unsigned n=0;n<3;++n) {
        if(!(todo&selectorBits[n]) || (completed&selectorBits[n]))continue;
        const auto deadline=io.identityDeadline();
        unsigned reads=0,identities=0;
        bool matched=false;
        while(reads<4096 && identities<4) {
            io.write(Selector,selectorBits[n]);
            uint32_t identity=0;
            do {
                identity=io.read(Identity);++reads;
            } while(!(identity&Valid) && reads<4096 && io.beforeDeadline(deadline));
            s.lastIdentity=identity;s.lastSelector=selectorBits[n];
            if(!(identity&Valid)) {++s.timeouts;break;}
            io.write(Identity,Valid);++identities;
            int actual=slot(identity);
            if(actual>=0 && !(s.present&selectorBits[actual]))actual=-1;
            if(actual>=0) {
                // A late/stale peer identity still belongs to its actual
                // consumer. Never reinterpret it as the selected engine.
                dispatch(actual,identity,events);
                completed|=selectorBits[actual];
                if(s.pending&selectorBits[actual]) {
                    if(stillMasked&selectorBits[actual])
                        restoreMask(io,actual,s.saved[actual]);
                    s.pending&=~selectorBits[actual];++s.resolved;
                }
            } else ++s.unknown;
            if(actual==int(n)) {matched=true;break;}
            ++s.foreign;
            // A spent selector budget cannot start another poll.
            if(identities==4 || reads==4096 || !io.beforeDeadline(deadline))break;
        }
        // A selector can still expose a late live peer on the shared latch.
        // Keep a retry only where native engine enumeration admits an owner.
        if(!matched && !(completed&selectorBits[n]) && (s.present&selectorBits[n]))s.pending|=selectorBits[n];
    }
    // Reapply quarantine after peer handling, before the parent bank unlock.
    // A new obligation resolved by a peer needs no mask access. Otherwise
    // use the same read to save its original low bits and quarantine it.
    // Old retry obligations reuse this call's restore snapshot: the serialized
    // service has no intervening mask writer. Never retain it across calls.
    for(unsigned n=0;n<3;++n)if((s.pending&~stillMasked)&selectorBits[n]) {
        const auto mask=retry && (old&selectorBits[n])!=0 ? retryMasks.at(n) : io.read(masks[n]);
        if(!(old&selectorBits[n]))s.saved[n]=mask&0xffffU;
        // The live low half is the saved value after restore, not the
        // pre-restore snapshot. A fresh source also saved its live bits above.
        if(mask==UINT32_MAX || (mask&0xffffU)!=0xffffU || s.saved[n]!=0xffffU)io.write(masks[n],mask|0xffffU);
    }
    // The bank read locks its snapshot. Always release that snapshot, including
    // faults, AFTER taking responsibility for every unresolved owned selector.
    io.write(Bank,snapshot);
    // A newly quarantined engine starts with the initial retry interval.
    // An unrelated engine may have been unresolved for many frame periods.
    if(!s.pending || (s.pending&~old))s.delayMS=1;
    else if(retry && s.delayMS<100)s.delayMS=s.delayMS<50 ? s.delayMS*2 : 100;
}
// nowNS is sampled again after polling, so a slow selector cannot shorten
// its own next interval. An early callback must not reopen a masked engine.
template<class IO> void serviceScheduled(IO &io,State &s,uint64_t &events,bool retry,uint32_t armedDelayMS=0) {
    const auto old=s.pending;
    const auto due=retry ? s.schedule.due(old,io.nowNS()) : 0U;
    if(!retry || due)service(io,s,events,retry,due);
    // With the final obligation resolved there is no timer to arm. Drop
    // the previous backoff without a second uptime read and ns conversion
    // under the IRQ lock. service already restored delayMS on completion.
    if(!s.pending) {
        if(old)s.schedule={};
        return;
    }
    // A peer IRQ that leaves the same selectors quarantined cannot
    // change their absolute deadlines. Under the host lock, an armed
    // timer already covers those deadlines. Its callback samples time
    // again. Never reuse the relative delay to arm a new timer.
    if(!retry && armedDelayMS && old==s.pending)return;
    const auto now=io.nowNS();
    s.delayMS=s.schedule.update(s.pending,due,now);
    // A still-masked peer may have become due during this poll.
    // Yield the shared latch and request one new callback at the
    // backend resolution. Only unattempted peers qualify, so a stuck
    // selector still pays its full backoff after every attempt.
    // The original owner can retire while ForceWake is acquired.
    // Even if nothing was due at the first sample, a surviving
    // deadline can cross between samples. Do not poll before it.
    if(retry && s.schedule.due(old&s.pending&~due,now))s.schedule.delayUS=1;
}
inline void retire(State &s) {
    s.schedule={};
    for(auto bit:selectorBits)if(s.pending&bit)++s.retired;
    s.pending=0;s.delayMS=1;
}
}
#endif
