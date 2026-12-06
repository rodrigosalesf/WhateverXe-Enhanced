// Host-only tests: no hardware access or native donor required.
#include "kern_tgl_reset_poll.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <vector>
struct Write {uint32_t reg,value;};
struct IO {
    uint32_t mask=4,peer=0x40000000,scratch=0x21;
    unsigned ack=0,delays=0,statusReads=0,scratchReads=0;
    unsigned badStatus=0,badScratch=0;
    uint64_t ticks=0;
    bool stalled=false;
    uint64_t delayTicks=10000, statusTicks=0, scratchTicks=0, writeTicks=0;
    bool regressOnScratch=false;
    bool regress=false;
    std::vector<Write> writes;
    uint64_t now(){return ticks;}
    uint32_t read(uint32_t reg){
        if(reg==0x941c){
            ++statusReads;ticks+=statusTicks;
            if(statusReads==badStatus)return UINT32_MAX;
            return peer|(((ack != 0U) && statusReads>=ack)?0:mask);
        }
        assert(reg==0xcec4);++scratchReads;
        if(regressOnScratch)--ticks;else ticks+=scratchTicks;
        return scratchReads==badScratch?UINT32_MAX:scratch;
    }
    void write(uint32_t reg,uint32_t value){
        writes.push_back({reg,value});ticks+=writeTicks;
        if(reg==0xcec4)scratch=value;
    }
    void delay(){++delays;if(regress)ticks=0;else if(!stalled)ticks+=delayTicks;}
};
static void cleanup(const IO &io){
    assert(!io.writes.empty());
    const auto last=io.writes.back();
    assert(last.reg==0x4a08 && last.value==0x40000);
}
int main(){
    for(uint32_t mask:{4U,0x20U,0x80U,0x2000U}){
        for(unsigned ack:{1U,2U,201U}){
            IO io;io.mask=mask;io.ack=ack;
            assert(TGLResetPoll::wait(io,mask));
            assert(io.statusReads==ack && io.delays==ack-1);
            assert(io.writes.size()==3 && io.writes[0].reg==0x4100 &&
                io.writes[1].reg==0x4104 && io.writes[2].reg==0xcec4 &&
                io.writes[2].value==0x20);
        }
        for(bool stalled:{false,true}){
            IO io;io.mask=mask;io.stalled=stalled;
            assert(!TGLResetPoll::wait(io,mask));
            assert(io.delays==200 && io.statusReads==201);
            assert(io.writes.size()==4);cleanup(io);
        }
        for(bool statusFault:{false,true})for(unsigned at:{1U,2U}){
            IO io;io.mask=mask;io.ack=2;
            if(statusFault)io.badStatus=at;else io.badScratch=at;
            assert(!TGLResetPoll::wait(io,mask));
            assert(io.statusReads==at && io.delays==at-1);
            assert(io.scratchReads==at-unsigned(statusFault));
            assert(io.writes.size()==(at==1?1U:4U));cleanup(io);
        }
    }
    // Scheduler delay exceeds the budget: no late ACK or extra scratch writes.
    IO late;late.ack=2;late.delayTicks=2000001;
    assert(!TGLResetPoll::wait(late,late.mask));
    assert(late.statusReads==1 && late.delays==1);cleanup(late);
    IO backwards;backwards.ticks=100;backwards.regress=true;backwards.ack=2;
    assert(!TGLResetPoll::wait(backwards,backwards.mask));
    assert(backwards.statusReads==1 && backwards.delays==1);cleanup(backwards);
    // The clock can expire inside the MMIO read or the scratch handshake,
    // not only while waiting between polls. Never return a false success.
    IO slowStatus;slowStatus.ack=1;slowStatus.statusTicks=2000001;
    assert(!TGLResetPoll::wait(slowStatus,slowStatus.mask));
    assert(slowStatus.statusReads==1 && slowStatus.scratchReads==0 &&
        slowStatus.writes.size()==1);cleanup(slowStatus);
    IO slowScratch;slowScratch.ack=1;slowScratch.scratchTicks=2000001;
    assert(!TGLResetPoll::wait(slowScratch,slowScratch.mask));
    assert(slowScratch.statusReads==1 && slowScratch.scratchReads==1 &&
        slowScratch.writes.size()==1);cleanup(slowScratch);
    IO slowHandshake;slowHandshake.ack=1;slowHandshake.writeTicks=700001;
    assert(!TGLResetPoll::wait(slowHandshake,slowHandshake.mask));
    assert(slowHandshake.writes.size()==4);cleanup(slowHandshake);
    IO regressed;regressed.ack=1;regressed.statusTicks=100;regressed.regressOnScratch=true;
    assert(!TGLResetPoll::wait(regressed,regressed.mask));
    assert(regressed.writes.size()==1);cleanup(regressed);
    IO exact;exact.ack=1;exact.statusTicks=2000000;exact.scratch=0;
    assert(TGLResetPoll::wait(exact,exact.mask));
    assert(exact.writes.empty());
    IO zero;assert(!TGLResetPoll::wait(zero,0));
    assert(!zero.statusReads && !zero.scratchReads && !zero.delays);
    assert(zero.writes.size()==1);cleanup(zero);
    puts("PASS reset domain acknowledgement, invalid MMIO, zero mask and bounded polling");
}
