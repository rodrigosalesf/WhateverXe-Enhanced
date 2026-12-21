#include "kern_display13_tc_mode.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>
using namespace Display13TC;
struct IO {
    Port port;std::map<uint32_t,uint32_t> regs;
    Display13Power::State power;bool ready {true},adopt {},quiet {true},nativeFail {},auxOK {true};
    bool dropAtAcquire {},ownerOnReset {},ownerBeforeRelease {},ownerAfterRelease {};
    unsigned quietCalls {},ownerAtQuietCall {};
    unsigned native {},time {},failedTC {99};bool rollbackStuck {};std::vector<unsigned> sequence;
    IO(unsigned d){assert(Port::resolve(d,port));regs={{0x45404,0},{0x45454,0},{0x45444,0},{0x42000,0x8e380000}};
        for(unsigned t=0;t<4;++t){regs[0x161500+4*t]=4;regs[0x64300+0x100*t]=0;}
        assert(Display13Power::initialize(*this,power,Display13Power::nativeDomains(0x7b)));}
    bool readable(uint32_t r){return regs.count(r);}
    uint32_t read(uint32_t r){assert(readable(r));return regs[r];}
    void write(uint32_t r,uint32_t v) {
        assert(readable(r));sequence.push_back(r);
        if(r==0x45404 || r==0x45454 || r==0x45444){
            const auto mask=r==0x45404?0xa80aU:0x2aaaU;auto ack=(v&mask)>>1;
            // Model ADLP dependencies, not unconditional request -> state.
            // AUX needs ownership; DDI IO needs the cold block already held.
            if(r!=0x45404)for(unsigned t=0;t<4;++t) {
                const auto state=1U<<(6+2*t),request=state<<1;
                const bool phy=(regs[0x64300+0x100*t]&64) && (regs[0x161500+4*t]&4);
                if(!phy || (r==0x45454 && !(regs[0x45444]&state)) || t==failedTC)ack&=~state;
                if(rollbackStuck && t==failedTC && (regs[r]&request) && !(v&request))v|=request;
            }
            regs[r]=(v&~(mask>>1))|ack;
        }
        else regs[r]=v;
    }
    void delayUs(unsigned t){time+=t;}
    bool admissionReady(){return ready;}
    unsigned nativeMode(){return native;}
    unsigned nativeSetMode(unsigned v){sequence.push_back(0x550);if(nativeFail)return 1;
        if(!v && ownerOnReset)regs[port.buffer]|=64;
        native=v;return 0;}
    bool tcAuxSupported(){return true;}
    bool prepareTCAux(unsigned t){return (regs[0x45404]&5)==5 && (regs[0x64300+0x100*t]&64);}
    bool tcAuxHealthy(unsigned){return auxOK;}
    Display13Power::Result acquireDomains(Display13Power::Lease &l,uint32_t d){return Display13Power::acquire(*this,power,l,d,true);}
    Display13Power::Result releaseDomains(Display13Power::Lease &l){
        if(ownerBeforeRelease)regs[port.buffer]|=64;
        const auto r=Display13Power::release(*this,power,l);
        if(ownerAfterRelease)regs[port.buffer]|=64;
        return r;}
    bool powerHeld(uintptr_t owner,uintptr_t object,unsigned d){
        if(dropAtAcquire)regs[port.buffer]&=~64U;
        return owner==1 && object==2 && d==port.ddi && Display13Power::held(*this,power,Mode::accessDomains());}
    bool inheritedVerified(uintptr_t,uintptr_t,unsigned){return adopt;}
    bool quiescent(uintptr_t,uintptr_t,unsigned d){
        if(++quietCalls==ownerAtQuietCall)regs[port.buffer]|=64;
        return quiet && !(regs[0x64000+0x100*d]&0x80000000U);}
};
static void inheritAlt(IO &io,Mode &m,unsigned d) {
    const auto &p=io.port;
    io.regs[p.ready]=0x1d;io.regs[p.buffer]=0x80203742;
    io.regs[0x45404]=0xfc0f;io.regs[0x45454]=3U<<(2*d);
    io.regs[p.pll]=0xcc000000;io.regs[p.clock]=0x80000000;
    io.regs[0x46140]=(d+3)<<28;io.regs[0x70008]=0xc0000000;
    io.regs[0x60400]=0x82030102|((d+1)<<27);
    io.regs[0xc4000]=0;io.regs[0x44470]=1U<<(16+p.tc);
    io.regs[p.laneAssignment()]=3U<<(8*(p.tc&1));
    io.regs[p.pinAssignment()]=4U<<(4*(p.tc&1));io.adopt=true;
    assert(Boot::activeAltWidth(io,d)==2);
    assert(m.connect(io,1,2,d,3,true).status==Status::Complete);
    assert(m.inheritedAlt && m.ownership.active && m.accessLease.owner && m.auxLease.owner);
}
static void collapseAlt(IO &io,Mode &m) {
    const auto before=io.power;
    io.regs[0x45404]=io.regs[0x45454]=io.regs[0x45444]=0;
    io.regs[io.port.buffer]=io.regs[io.port.pll]=io.regs[io.port.clock]=0;
    io.regs[0x46140]=io.regs[0x70008]=io.regs[0x60400]=io.regs[0x44470]=0;
    m.notePowerLoss();io.power.suspended=true;
    assert(Display13Power::restore(io,io.power,true).status==Display13Power::Status::Complete);
    for(unsigned n=0;n<Display13Power::Count;++n)assert(before.refs[n]==io.power.refs[n]);
    assert(m.restorePending && !m.ownership.active && io.native==3);
    assert(!io.regs[0x45444] && (io.power.deferredTC&Display13Power::auxDomain(io.port.ddi)));
}
static void pendingAltTeardown() {
    // With HPD absent after collapse, wake leaves Mode and its references
    // pending. Native mode 0 must retire that lifetime without rearming AUX.
    for(unsigned d=3;d<=6;++d) {
        IO io(d);Mode m;inheritAlt(io,m,d);collapseAlt(io,m);
        io.sequence.clear();
        const auto result=m.disconnect(io,1,2,d);
        if(result.status!=Status::Complete)
            fprintf(stderr,"pending Alt teardown: ddi=%u status=%u ownerLost=%u active=%u restore=%u native=%u\n",
                    d,unsigned(result.status),m.ownerLost,m.ownership.active,m.restorePending,io.native);
        assert(result.status==Status::Complete);
        assert(m.phase==Mode::Phase::Idle && !m.controller && !m.object && !m.selectedMode && !io.native);
        assert(!m.ownership.owner && !m.ownership.active && !m.accessLease.owner && !m.auxLease.owner);
        assert(!m.restorePending && !m.disconnectPending && !m.inheritedAlt && !m.detached && !m.ownerLost);
        assert(!m.lanes.mask && !m.lanes.pin && !io.power.deferredTC);
        for(auto refs:io.power.refs)assert(!refs);
        for(auto reg:io.sequence)assert(reg!=io.port.buffer && reg!=0x45444);
        // A later attachment uses its current lane assignment, without
        // inheriting the previous firmware owner's state or references.
        io.regs[0x44470]=1U<<(16+io.port.tc);
        io.regs[io.port.laneAssignment()]=15U<<(8*(io.port.tc&1));
        io.regs[io.port.pinAssignment()]=3U<<(4*(io.port.tc&1));
        assert(m.connect(io,1,2,d,3).status==Status::Complete && m.lanes.mask==15 && !m.inheritedAlt);
        assert(m.disconnect(io,1,2,d).status==Status::Complete);
        for(auto refs:io.power.refs)assert(!refs);
    }
    // Pending teardown still requires exclusion and a successful native
    // reset. Retry must retain the same logical leases and owner identity.
    {IO io(3);Mode m;inheritAlt(io,m,3);collapseAlt(io,m);const auto before=io.power;
     io.sequence.clear();io.quiet=false;
     assert(m.disconnect(io,1,2,3).status==Status::InUse && io.sequence.empty());
     io.quiet=true;io.nativeFail=true;
     assert(m.disconnect(io,1,2,3).status==Status::Readback && io.native==3 && !m.ownerLost);
     assert(m.restorePending && m.disconnectPending && m.accessLease.owner && m.auxLease.owner && m.ownership.owner==1);
     for(unsigned n=0;n<Display13Power::Count;++n)assert(before.refs[n]==io.power.refs[n]);
     io.nativeFail=false;assert(m.disconnect(io,1,2,3).status==Status::Complete);
     for(auto refs:io.power.refs)assert(!refs);}
    // Real ownership loss remains sticky, including a later collapsed-power
    // notification. A returning set bit never repairs that lost witness.
    for(unsigned d=3;d<=6;++d) {
        IO io(d);Mode m;inheritAlt(io,m,d);const auto before=io.power;
        io.regs[io.port.buffer]=0;io.sequence.clear();
        assert(m.disconnect(io,1,2,d).status==Status::Readback && m.ownerLost);
        io.regs[io.port.buffer]=64;
        assert(m.connect(io,1,2,d,3).status==Status::InUse);
        assert(m.disconnect(io,1,2,d).status==Status::Readback && io.sequence.empty());
        collapseAlt(io,m);io.sequence.clear();
        assert(m.disconnect(io,1,2,d).status==Status::Readback && m.ownerLost && io.sequence.empty());
        assert(io.native==3 && m.accessLease.owner && m.auxLease.owner && m.ownership.owner==1);
        for(unsigned n=0;n<Display13Power::Count;++n)assert(before.refs[n]==io.power.refs[n]);
    }
    // Restore can acquire the PHY before failing the HPD/lane check. Its
    // renewed physical witness must then last until our own release.
    for(bool loseOwner:{false,true}) {
        IO io(3);Mode m;inheritAlt(io,m,3);collapseAlt(io,m);
        assert(m.connect(io,1,2,3,3).status==Status::NotReady);
        assert(m.restorePending && m.ownership.active && !m.ownerLost && (io.regs[io.port.buffer]&64));
        if(loseOwner)io.regs[io.port.buffer]&=~64U;
        const auto before=io.power;io.sequence.clear();
        const auto result=m.disconnect(io,1,2,3);
        if(loseOwner) {
            assert(result.status==Status::Readback && m.ownerLost && io.sequence.empty());
            assert(m.accessLease.owner && m.auxLease.owner && io.native==3);
            for(unsigned n=0;n<Display13Power::Count;++n)assert(before.refs[n]==io.power.refs[n]);
        } else {
            assert(result.status==Status::Complete && !m.restorePending && !io.native);
            for(auto refs:io.power.refs)assert(!refs);
        }
    }
    // A newly set bit has no continuous witness while restoration is pending.
    // Exercise arrival before reset, inside it, at the second quiescence,
    // and on either side of the AUX release. None may clear another claim.
    for(unsigned arrival=0;arrival<5;++arrival) {
        IO io(3);Mode m;inheritAlt(io,m,3);collapseAlt(io,m);
        const auto before=io.power;const auto aux=m.auxLease.domains;
        io.sequence.clear();
        if(arrival==0)io.regs[io.port.buffer]|=64;
        if(arrival==1)io.ownerOnReset=true;
        if(arrival==2)io.ownerAtQuietCall=2;
        if(arrival==3)io.ownerBeforeRelease=true;
        if(arrival==4)io.ownerAfterRelease=true;
        const auto result=m.disconnect(io,1,2,3);
        if(result.status!=Status::InUse)
            fprintf(stderr,"pending Alt foreign claim: arrival=%u status=%u buffer=%u native=%u\n",
                    arrival,unsigned(result.status),io.regs[io.port.buffer],io.native);
        assert(result.status==Status::InUse);
        assert(io.regs[io.port.buffer]==64 && !m.ownerLost && m.restorePending && !m.ownership.active);
        assert(io.native==(arrival==0?3U:0U) && m.phase==(arrival==0?Mode::Phase::Active:Mode::Phase::Cleanup));
        assert(m.accessLease.owner && m.ownership.owner==1 && bool(m.auxLease.owner)==(arrival<3));
        for(auto reg:io.sequence)assert(reg!=io.port.buffer);
        for(unsigned n=0;n<Display13Power::Count;++n)
            assert(io.power.refs[n]==before.refs[n]-unsigned(arrival>=3 && (aux&(1U<<n))));
        io.ownerOnReset=io.ownerBeforeRelease=io.ownerAfterRelease=false;io.ownerAtQuietCall=0;
        assert(m.disconnect(io,1,2,3).status==Status::InUse && io.regs[io.port.buffer]==64);
        // Only the modeled external owner clears its bit. Teardown may then
        // finish, including a retry after AUX was already returned.
        io.regs[io.port.buffer]=0;
        assert(m.disconnect(io,1,2,3).status==Status::Complete);
        for(auto refs:io.power.refs)assert(!refs);
    }
    // A restore may write our bit but time out before ready/active. Refusing
    // that ambiguous teardown must still permit a successful restore retry.
    {IO io(3);Mode m;inheritAlt(io,m,3);collapseAlt(io,m);const auto before=io.power;
     io.regs[io.port.ready]=0x19;
     assert(m.connect(io,1,2,3,3).status==Status::NotReady && io.time==500000);
     assert(m.restorePending && !m.ownership.active && (io.regs[io.port.buffer]&64));
     assert(m.disconnect(io,1,2,3).status==Status::InUse && !m.ownerLost && m.phase==Mode::Phase::Active);
     for(unsigned n=0;n<Display13Power::Count;++n)assert(before.refs[n]==io.power.refs[n]);
     io.regs[io.port.ready]=0x1d;io.regs[0x44470]=1U<<(16+io.port.tc);
     assert(m.connect(io,1,2,3,3).status==Status::Complete && !m.restorePending && m.ownership.active);
     assert(m.disconnect(io,1,2,3).status==Status::Complete);
     for(auto refs:io.power.refs)assert(!refs);}
    puts("PASS Display13 pending Alt teardown: absent HPD, balanced leases, reconnect and genuine owner-loss refusal");
}
int main() {
    pendingAltTeardown();
    // System power loss keeps leases but erases the PHY and AUX request.
    // Reclaim PHY before AUX without accumulating logical references.
    for(unsigned d=3;d<=6;++d) {
        IO io(d);Mode m;assert(m.connect(io,1,2,d).status==Status::Complete);
        const auto before=io.power;
        io.regs[0x45404]=io.regs[0x45454]=io.regs[0x45444]=0;
        io.regs[io.port.buffer]=0;m.notePowerLoss();io.power.suspended=true;
        assert(Display13Power::restore(io,io.power,true).status==Display13Power::Status::Complete);
        assert(!m.ownership.active && m.restorePending && !(io.regs[0x45444]&0xc0));
        assert(m.connect(io,1,2,d).status==Status::Complete);
        assert(m.ownership.active && !m.restorePending);
        for(unsigned n=0;n<Display13Power::Count;++n)assert(before.refs[n]==io.power.refs[n]);
        assert(io.native==4 && Display13Power::held(io,io.power,Display13Power::auxDomain(d)));
        assert(m.disconnect(io,1,2,d).status==Status::Complete);
    }
    for(unsigned d=3;d<=6;++d) {
        IO io(d);Mode m;assert(m.connect(io,1,2,d).status==Status::Complete);
        assert(m.phase==Mode::Phase::Active && io.native==4 && m.ownership.active && m.auxLease.owner==&io.power);
        assert(io.sequence.back()==0x550 && io.regs[io.port.buffer]&64);
        assert(!(io.power.owned & Display13Power::ddiDomain(d))); // DDI waits for PLL enable.
        auto count=io.sequence.size();assert(m.connect(io,1,2,d).status==Status::Complete && io.sequence.size()==count);
        assert(m.connect(io,1,3,d).status==Status::InUse && io.sequence.size()==count);
        io.quiet=false;assert(m.disconnect(io,1,2,d).status==Status::InUse && m.disconnectPending && m.auxLease.owner);
        assert(m.connect(io,1,2,d).status==Status::Complete && !m.disconnectPending);
        io.quiet=true;io.regs[io.port.buffer]|=1U<<31;
        assert(m.disconnect(io,1,2,d).status==Status::InUse && m.auxLease.owner);
        io.regs[io.port.buffer]&=~(1U<<31);
        assert(m.disconnect(io,1,2,d).status==Status::Complete);
        assert(m.phase==Mode::Phase::Idle && !m.ownership.owner && !m.auxLease.owner && !io.native);
        assert(m.connect(io,1,2,d).status==Status::Complete);assert(m.disconnect(io,1,2,d).status==Status::Complete);
    }
    // Lose the firmware bit after the PW2 lease, inside Ownership::acquire.
    // A caller-only check would let the cold PHY setter write it back.
    for(unsigned d=3;d<=6;++d) {
        IO io(d);Mode m;auto &p=io.port;
        io.regs[p.ready]=0x1d;io.regs[p.buffer]=0x80203742;
        io.regs[0x45404]=0xfc0f;io.regs[0x45454]=3U<<(2*d);
        io.regs[p.pll]=0xcc000000;io.regs[p.clock]=0x80000000;
        io.regs[0x46140]=(d+3)<<28;io.regs[0x70008]=0xc0000000;
        io.regs[0x60400]=0x82030102|((d+1)<<27);
        assert(Boot::activeAltWidth(io,d)==2);
        io.dropAtAcquire=io.adopt=true;
        const auto result=m.connect(io,1,2,d,3,true);
        assert(result.status!=Status::Complete && m.accessLease.owner && !m.auxLease.owner);
        assert(!(io.regs[p.buffer]&64) && io.sequence.empty() && !m.ownership.owner);
    }
    // DP-alt cannot reuse legacy native mode or unprotected FIA state.
    for(unsigned d=3;d<=6;++d)for(unsigned physical:{3U,12U,15U}) {
        IO io(d);Mode m;auto &p=io.port;
        io.regs[p.ready]=0x1d;io.regs[0xc4000]=0;io.regs[0x44470]=1U<<(16+p.tc);
        io.regs[p.laneAssignment()]=physical<<(8*(p.tc&1));
        io.regs[p.pinAssignment()]=(physical==15?3U:4U)<<(4*(p.tc&1));
        assert(m.connect(io,1,2,d,3).status==Status::Complete && io.native==3);
        assert(m.lanes.mask==physical && m.lanes.count()==(physical==15?4:2));
        const auto refs=io.power;
        io.regs[0x45404]=io.regs[0x45454]=io.regs[0x45444]=0;io.regs[p.buffer]=0;
        m.notePowerLoss();io.power.suspended=true;
        assert(Display13Power::restore(io,io.power,true).status==Display13Power::Status::Complete);
        assert(m.connect(io,1,2,d,3).status==Status::Complete && !m.restorePending);
        assert(m.lanes.mask==physical && Display13Power::held(io,io.power,Display13Power::auxDomain(d)));
        for(unsigned n=0;n<Display13Power::Count;++n)assert(refs.refs[n]==io.power.refs[n]);
        assert(m.connect(io,1,2,d,4).status==Status::Readback);
        auto writes=io.sequence.size();io.regs[0x44470]=0;
        assert(m.connect(io,1,2,d,3).status==Status::Readback && io.sequence.size()==writes);
        assert(m.disconnect(io,1,2,d).status==Status::Complete && !m.lanes.mask);
        io.regs[0x44470]=1U<<(16+p.tc);io.regs[p.laneAssignment()]=0;
        assert(m.connect(io,1,2,d,3).status==Status::NotReady && !io.native);
        assert(m.disconnect(io,1,2,d).status==Status::Complete);
    }
    // Firmware may leave a fixed legacy DP source enabled but unowned (Linux
    // intel_tc_port_init_mode). Transfer only ownership; preserve width/link.
    for(unsigned d=3;d<=6;++d)for(unsigned owned:{0U,64U}) {
        IO io(d);Mode m;const auto firmware=0x80000006U|owned;
        io.regs[io.port.buffer]=firmware;io.adopt=true;
        assert(m.connect(io,1,2,d).status==Status::Complete);
        assert(io.regs[io.port.buffer]==(firmware|64));
        assert(m.disconnect(io,1,2,d).status==Status::InUse && m.auxLease.owner);
        io.regs[io.port.buffer]&=~(1U<<31);
        assert(m.disconnect(io,1,2,d).status==Status::Complete);
        assert(io.regs[io.port.buffer]==6 && !m.ownership.owner && !m.auxLease.owner);
    }
    {IO io(3);Mode m;io.regs[io.port.buffer]=0x80000040;
     assert(m.connect(io,1,2,3).status==Status::NeedsAdoption && m.phase==Mode::Phase::Cleanup && m.accessLease.owner && !m.auxLease.owner);
     assert(!io.native && m.connect(io,1,2,3).status==Status::InUse);}
    {IO io(3);Mode m;io.nativeFail=true;
     assert(m.connect(io,1,2,3).status==Status::Readback && m.ownership.owner && m.auxLease.owner);
     io.nativeFail=false;assert(m.disconnect(io,1,2,3).status==Status::Complete);}
    {IO io(3);Mode m;io.auxOK=false;
     assert(m.connect(io,1,2,3).status==Status::NoPower && m.ownership.owner && !io.native && !io.power.faulted);
     assert(m.disconnect(io,1,2,3).status==Status::Complete && !m.accessLease.owner && !m.auxLease.owner);
     io.auxOK=true;assert(m.connect(io,1,2,3).status==Status::Complete);}
    {IO io(3);Mode m;io.regs[0x45404]=15;io.regs[0x45454]=io.regs[0x45444]=0xc0;
     io.regs[io.port.buffer]=64;io.adopt=true;
     assert(m.connect(io,1,2,3).status==Status::Complete && !io.power.owned);
     assert(m.disconnect(io,1,2,3).status==Status::Complete);
     assert(io.regs[0x45404]==15 && io.regs[0x45454]==0xc0 && io.regs[0x45444]==0xc0);}
    {IO io(3);Mode m;io.ready=false;assert(m.connect(io,1,2,3).status==Status::NotReady && io.sequence.empty());}
    // Cold second instances share PW1/PW2, not the first port's ownership.
    for(unsigned second=4;second<=6;++second) {
        IO io(3);Mode first,other;assert(first.connect(io,1,2,3).status==Status::Complete);
        io.regs[0x64300]|=1U<<31;const auto neighbor=io.regs[0x64300];
        assert(Port::resolve(second,io.port));io.native=0;
        assert(other.connect(io,1,2,second).status==Status::Complete);
        assert(other.disconnect(io,1,2,second).status==Status::Complete && !other.accessLease.owner);
        assert(io.regs[0x64300]==neighbor && (io.regs[0x45444]&0xc0)==0xc0 && !(io.regs[0x45454]&0xc0));
        assert(Display13Power::held(io,io.power,Display13Power::auxDomain(3)));
        io.failedTC=second-3;
        const auto failure=other.connect(io,1,2,second);
        assert(failure.status==Status::NoPower && failure.power.status==Display13Power::Status::StateTimeout);
        assert(failure.power.domain==12+2*(second-3) && failure.power.isolated && !io.power.faulted);
        assert(Display13Power::held(io,io.power,Display13Power::auxDomain(3)));
        assert(other.disconnect(io,1,2,second).status==Status::Complete);
        io.failedTC=99;assert(other.connect(io,1,2,second).status==Status::Complete);
    }
    {IO io(4);Mode m;io.failedTC=1;io.rollbackStuck=true;
     const auto r=m.connect(io,1,2,4);
     assert(r.status==Status::NoPower && r.power.rollbackFailed && io.power.faulted && m.accessLease.owner);
     assert(m.disconnect(io,1,2,4).status!=Status::Complete);}
    puts("PASS Display13 legacy TC mode lifecycle: power/ownership/native order, adoption, retries and pending cleanup");
}
