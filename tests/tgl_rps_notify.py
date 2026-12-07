#!/usr/bin/env python3
"""Exercise the real RPS encoder and notification wrapper; native leaf modeled."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'WhateverXe/kern_xe.cpp').read_text()
begin = source.index('uintptr_t tglOriginalPMNotify {};')
end = source.index('// r284: bounded on-demand power observation.', begin)
production = source[begin:end]
fixture = r'''
#include "kern_e6_rps.hpp"
#include <cstdio>
#include <vector>
#include <initializer_list>
#define FunctionCast(fn,p) reinterpret_cast<decltype(&fn)>(p)
// PRODUCTION
static unsigned nativeCalls;
static void *expectedController;
static uint64_t *expectedUsage;
static uint32_t *expectedFrequency;
static bool nativeArguments;
static uint32_t nativeNotify(void *controller,uint32_t priority,uint32_t event,
                            uint64_t *usage,uint32_t *frequency) {
    ++nativeCalls;
    nativeArguments = controller==expectedController && priority==7 && event==1 &&
                      usage==expectedUsage && frequency==expectedFrequency;
    *usage=42;
    *frequency=123;
    return 0xE00002C7U;
}
int main() {
    alignas(8) uint8_t controller[0xF00]{}, access[0x68]{};
    std::vector<uint64_t> bar(0x146000/8);
    auto base=reinterpret_cast<volatile uint8_t *>(bar.data());
    *reinterpret_cast<uint8_t **>(controller+0xC40)=access;
    *reinterpret_cast<volatile uint8_t **>(access+0x50)=base;
    *reinterpret_cast<uint32_t *>(access+0x60)=0x146000;
    *reinterpret_cast<volatile uint32_t *>(base+0x145998)=0x020618;
    *reinterpret_cast<volatile uint32_t *>(base+0x145EF0)=0x600;
    tglOriginalPMNotify=reinterpret_cast<uintptr_t>(&nativeNotify);
    expectedController=controller;
    for(unsigned mode=0;mode<4;++mode) {
        tglE6RPSResponse=mode!=0;
        tglE6RPSV3=mode==2;
        tglE6RPSEfficient=mode==3;
        for(uint32_t req:{0U,3U,24U,UINT32_MAX})
        for(uint32_t boost:{0U,24U,UINT32_MAX}) {
            if(req!=UINT32_MAX && boost!=UINT32_MAX &&
               !(req==0 && boost==0) && !(req==24 && boost==24)) continue;
            *reinterpret_cast<uint32_t *>(controller+0xEC8)=req;
            *reinterpret_cast<uint32_t *>(controller+0xECC)=boost;
            tglHostRPSCalls=0; tglHostRPSAnswered=0;
            tglHostRPSLast=99; tglHostRPSCap=88;
            nativeCalls=0; nativeArguments=false;
            uint64_t usage=17; uint32_t frequency=19;
            expectedUsage=&usage; expectedFrequency=&frequency;
            const auto result=tglHostPMNotify(controller,7,1,&usage,&frequency);
            const bool invalid=req==UINT32_MAX || boost==UINT32_MAX;
            const uint32_t expected=(req==24?72U:6U)<<23;
            const bool good=tglHostRPSCalls==1 && (invalid ?
                nativeCalls==1 && nativeArguments && result==0xE00002C7U &&
                usage==42 && frequency==123 && tglHostRPSAnswered==0 &&
                tglHostRPSLast==99 && tglHostRPSCap==88 :
                nativeCalls==0 && result==0 && usage==17 && frequency==expected &&
                tglHostRPSAnswered==1 && tglHostRPSLast==expected &&
                tglHostRPSCap==0x020618);
            if(!good) {
                if(std::fputs("WEX_RPS_NOTIFY_CONTRACT\n",stderr)<0) return 2;
                return 1;
            }
        }
    }
    return 0;
}
'''
native_return = 'return FunctionCast(tglHostPMNotify,tglOriginalPMNotify)(controller,priority,event,usage,frequency);'
assert production.count(native_return) == 1
with tempfile.TemporaryDirectory(prefix='wex-rps-notify-') as tmp:
    directory = Path(tmp)
    for name, body in (
        ('production', production),
        ('omit_native', production.replace(native_return, 'return 0;')),
        ('wrong_status', production.replace(native_return, native_return.replace('return ', '') + ' return 0;')),
    ):
        cpp = directory / (name + '.cpp')
        exe = directory / name
        cpp.write_text(fixture.replace('// PRODUCTION', body))
        subprocess.run(['clang++', '-std=c++17', '-O1', '-g',
                        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                        '-I' + str(root / 'WhateverXe'), str(cpp), '-o', str(exe)], check=True)
        result = subprocess.run([str(exe)], capture_output=True, text=True, check=False)
        if name == 'production':
            assert result.returncode == 0 and not result.stderr, (result.returncode, result.stderr)
        else:
            assert result.returncode == 1 and result.stderr == 'WEX_RPS_NOTIFY_CONTRACT\n', (name, result)
        print('PASS', name)
