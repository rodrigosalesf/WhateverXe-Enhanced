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
static const bool *v3Policy;
static unsigned v3Loads;
template<class T> static T observeLoad(const T *p,int order) {
    if(static_cast<const void *>(p)==v3Policy) ++v3Loads;
    return __atomic_load_n(p,order);
}
#define __atomic_load_n(p, order) observeLoad(p,order)
// PRODUCTION
#undef __atomic_load_n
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
    v3Policy=&tglE6RPSV3;
    for(unsigned mode=0;mode<4;++mode) {
        tglE6RPSResponse=mode!=0;
        tglE6RPSV3=mode==2;
        tglE6RPSEfficient=mode==3;
        struct Case {uint32_t request,boost;unsigned frequencies[4];bool v3Eligible;};
        const Case cases[] {
            {0,0,{2,2,2,2},false},
            {3,0,{3,4,5,3},true},
            {3,4,{4,6,6,5},false},
            {22,0,{22,23,23,22},false},
            {24,24,{24,24,24,24},false},
            {UINT32_MAX,3,{},false},
            {3,UINT32_MAX,{},false}
        };
        for(const auto &input:cases) {
            const auto req=input.request,boost=input.boost;
            *reinterpret_cast<uint32_t *>(controller+0xEC8)=req;
            *reinterpret_cast<uint32_t *>(controller+0xECC)=boost;
            tglHostRPSCalls=0; tglHostRPSAnswered=0;
            tglHostRPSLast=99; tglHostRPSCap=88;
            nativeCalls=0; nativeArguments=false; v3Loads=0;
            uint64_t usage=17; uint32_t frequency=19;
            expectedUsage=&usage; expectedFrequency=&frequency;
            const auto result=tglHostPMNotify(controller,7,1,&usage,&frequency);
            const bool invalid=req==UINT32_MAX || boost==UINT32_MAX;
            const uint32_t expected=(input.frequencies[mode]*3U)<<23;
            const bool good=tglHostRPSCalls==1 && (invalid ?
                nativeCalls==1 && nativeArguments && result==0xE00002C7U &&
                usage==42 && frequency==123 && tglHostRPSAnswered==0 &&
                tglHostRPSLast==99 && tglHostRPSCap==88 :
                nativeCalls==0 && result==0 && usage==17 && frequency==expected &&
                tglHostRPSAnswered==1 && tglHostRPSLast==expected &&
                tglHostRPSCap==0x020618);
            // V1 must still read V3 to decide the second step for ordinary
            // demand. Boost, idle, invalid and capped requests skip that load.
            if(!good || v3Loads!=unsigned(input.v3Eligible && (mode==1 || mode==2))) {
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

# Execute the actual registry serializer. Model only XNU time and OSData.
serializer = source[source.index('bool tglPowerSerialize('):source.index('// r133: bracket', end)]
power = r'''
#include <stdint.h>
#include <cstring>
#include <vector>
#include <cstdio>
uint64_t tglHostRPSCalls{},tglHostRPSAnswered{},sample[16];
uint32_t tglHostRPSLast{},tglHostRPSCap{};
void clock_get_uptime(uint64_t *t){*t=1234;}
void absolutetime_to_nanoseconds(uint64_t t,uint64_t *v){*v=t;}
struct OSSerialize {};
struct OSData {
 static OSData *withBytes(const void *p,size_t n){
  static OSData d;
  if(n!=sizeof(sample))return nullptr;
  memcpy(sample,p,n);return &d;
 }
 bool serialize(OSSerialize *){return true;}
 void release(){}
};
''' + serializer + r'''
int main(){
 alignas(8) uint8_t ctl[0x2000]{}, access[0x68]{};
 std::vector<uint64_t> bar(0x146000/8);
 auto base=reinterpret_cast<uint8_t *>(bar.data());
 *reinterpret_cast<uint8_t **>(ctl+0xc40)=access;
 *reinterpret_cast<volatile uint8_t **>(access+0x50)=base;
 *reinterpret_cast<uint32_t *>(access+0x60)=0x146000;
 const unsigned regs[]={0x1381b4,0x138108,0x145960,0x145948};
 for(unsigned i=0;i<514;++i){
  // A single wrapping counter at all ones does not invalidate a sample.
  for(unsigned j=0;j<4;++j)*reinterpret_cast<uint32_t *>(base+regs[j])=
    (i==1 || j==1)?UINT32_MAX:17;
  if(!tglPowerSerialize(ctl,nullptr,nullptr) || sample[0]!=285 ||
     sample[1]!=(i!=1 && i<512) || sample[11]!=i ||
     (i<512 && sample[4]!=UINT32_MAX)){
   fprintf(stderr,"power sample %u validity=%llu\n",i,sample[1]);return 1;
  }
 }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'power'
    subprocess.run(['clang++', '-std=c++17', '-fsanitize=address,undefined',
                    '-x', 'c++', '-', '-o', str(exe)], input=power, text=True, check=True)
    subprocess.run([str(exe)], check=True)
    print('PASS power serializer')

# Exercise the admitted install branch, including the actual property writes.
# The donor/OS/physical gate is upstream and is not modeled by this fixture.
start = source.index('    if(response) {', source.index('bool XE::xelpInstallHostRPS'))
publish = source[start:source.index('    return ready;', start)]
fixture = r'''
#include <cstring>
#include <cstdio>
bool tglE6RPSResponse, tglE6RPSV3, tglE6RPSEfficient;
unsigned args;
bool checkKernelArgument(const char *key) {
 return !strcmp(key,"-wex-e6-rps-rpe") ? args&1 :
        !strcmp(key,"-wex-e6-rps-v3") && (args&2);
}
struct IORegistryEntry {
 bool efficient=false, v3=false, active=false;
 static IORegistryEntry *getRegistryRoot(){static IORegistryEntry root;return &root;}
 void setProperty(const char *key,bool value){
  if(!strcmp(key,"WEXE6RPSEfficientEnabled")) efficient=value;
  if(!strcmp(key,"WEXE6RPSV3Enabled")) v3=value;
  if(!strcmp(key,"WEXE6RPSResponseEnabled")) active=value;
 }
};
void publish(bool response){
''' + publish + r'''
}
int main(){
 for(args=0;args<8;++args){
  tglE6RPSResponse=tglE6RPSV3=tglE6RPSEfficient=false;
  *IORegistryEntry::getRegistryRoot()={};
  publish(args&4);
  auto root=IORegistryEntry::getRegistryRoot();
  if(root->active!=(args>=4) || root->efficient!=(args==5||args==7) ||
     root->v3!=(args==6)){
   fprintf(stderr,"RPS mask %u efficient=%d v3=%d\n",args,root->efficient,root->v3);
   return 1;
  }
 }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'policy'
    subprocess.run(['clang++', '-std=c++17', '-x', 'c++', '-', '-o', str(exe)],
                   input=fixture, text=True, check=True)
    subprocess.run([str(exe)], check=True)
    print('PASS effective RPS selection')
