#!/usr/bin/env python3
"""Native scheduler qualification and an offline model of the proposed wait.

Basis: the fixed donor's 512-entry ring, 25,000 sleeps and unchanged native
push/notify. Hardware retirement and the exact head dependency supply progress;
other work, changed records or already-reached dependencies cannot buy time.
The proposal stays offline because observing room does not reserve a slot.
Native getStamps, sleeping and enqueue are boundaries of that model.
"""
import ctypes as C
from pathlib import Path
import platform
from native_macho import Image, address, get, put
import re,subprocess,tempfile,sys,hashlib,signal
PUSH_SYMBOL = '__ZN12IGScheduler54pushEP17IGHardwareContextjjbb'
if len(sys.argv) > 1:
    data = Path(sys.argv[1]).read_bytes()
    if hashlib.sha256(data).hexdigest() not in {
        'b4893d74f6a52ba01bcf7c18b019445c61f39b754a7cfab62d9d97ff5b5338a0',
        '630ae465b0d0ea8fad72ad4eb1be3d56da361fe8f4ae69acfd59a125e6831ca1',
        'ee7cc11bac5281733239824d71eed6f968bef4e5148395caf3e61407d7f2ce89',
        '6c8ab6cce50b9529679ee4fdf5b1c37d091677d945076f41cb4b7f8196c51449',
    }:
        raise SystemExit('Unqualified scheduler donor digest')
if not __debug__:
    raise SystemExit('Scheduler qualification requires Python assertions')

root=Path(__file__).resolve().parents[1]
source=(root/'WhateverXe/kern_xe.cpp').read_text()
header=(root/'WhateverXe/kern_tgl_push_wait.hpp').read_text()
call_header=(root/'WhateverXe/kern_xelp_call_target.hpp').read_text()
policy=r'''
bool modeledPush(void *scheduler,void *context,uint32_t start,uint32_t end,bool first,bool last) {
 struct Ops {
  TGLPushMemory memory;uintptr_t scheduler,context;
  bool sample(TGLPushWait::Snapshot &s){return TGLPushWait::capture(memory,scheduler,context,s);}
  void sleep(){
   static uint64_t event;
   assert_wait_timeout(reinterpret_cast<event_t>(&event),THREAD_UNINT,100,1000);
   thread_block(THREAD_CONTINUE_NULL);
  }
 } ops {{stampGetter},reinterpret_cast<uintptr_t>(scheduler),reinterpret_cast<uintptr_t>(context)};
 const auto result=TGLPushWait::wait(ops);
 if(result.decision==TGLPushWait::Decision::NoProgress)return false;
 return nativePush(scheduler,context,start,end,first,last);
}
'''
fixture=r'''
#define wait productionWait
#include "kern_tgl_push_wait.hpp"
#undef wait
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <functional>
#include <cstdlib>
#undef assert
#define assert(expr) do { if (!(expr)) { \
 if (std::fputs("WEX_FIXTURE_ASSERT: " #expr "\n",stderr)<0) std::_Exit(2); \
 std::abort(); } } while (0)
using event_t=uintptr_t;
#define THREAD_UNINT 0
#define THREAD_CONTINUE_NULL nullptr
constexpr uintptr_t base=0xFFFF900000000000ULL;
constexpr uintptr_t sched=base,ctx=base+0x10000,state=base+0x20000,owner=base+0x30000;
constexpr uintptr_t task=base+0x40000,queue=base+0x50000,stream=base+0x60000,stamps=base+0x70000;
struct Block{uintptr_t address;std::vector<uint8_t> bytes;};
struct Memory {
 std::vector<Block> blocks;
 template<class T>bool read(uintptr_t address,T &value){
  for(auto &b:blocks)if(address>=b.address&&address-b.address<=b.bytes.size()&&sizeof(T)<=b.bytes.size()-(address-b.address)){
   memcpy(&value,b.bytes.data()+address-b.address,sizeof(T));return true;
  }
  return false;
 }
 template<class T>void put(uintptr_t address,T value){
  for(auto &b:blocks)if(address>=b.address&&address-b.address+sizeof(T)<=b.bytes.size()){
   memcpy(b.bytes.data()+address-b.address,&value,sizeof(T));return;
  }
  assert(false&&"fixture write outside modeled memory");
 }
 template<class T>T get(uintptr_t address){T x{};assert(read(address,x));return x;}
} memory;
unsigned copyCalls;
uint64_t nofaultCopy(uint64_t address,uint64_t output,uint64_t size){
 ++copyCalls;
 for(auto &b:memory.blocks)if(address>=b.address&&address-b.address<=b.bytes.size()&&size<=b.bytes.size()-(address-b.address)){
  memcpy((void*)output,b.bytes.data()+address-b.address,size);return size;
 }
 return 0;
}
uint64_t partialCopy(uint64_t,uint64_t,uint64_t n){return n-1;}
unsigned step,nativeCalls,nativeEnqueues,expectedSleeps,expectedCalls;bool nativeResult;
unsigned nativeSleeps;
bool competingProducer;
std::function<void(unsigned)> hardware;
TGLPushWait::Result observed;
// Test-only recording surrounds the actual policy, preserving its input/result.
namespace TGLPushWait {
 template<class Ops> Result wait(Ops &ops) {
  observed=productionWait(ops);return observed;
 }
}

uintptr_t nativeGetStamps(void *p){assert((uintptr_t)p==task);return stamps;}
struct TGLPushMemory {
 uintptr_t getter;
 template<class T>bool read(uintptr_t address,T &value){return memory.read(address,value);}
 uintptr_t getStamps(uintptr_t p){return getter?reinterpret_cast<uintptr_t(*)(void*)>(getter)((void*)p):0;}
};
int assert_wait_timeout(event_t e,int mode,uint32_t interval,uint32_t scale){assert(e&&mode==THREAD_UNINT&&interval==100&&scale==1000);return 0;}
int thread_block(void *p){assert(!p);++step;assert(step<=expectedSleeps&&"wait exceeded native no-progress allowance");hardware(step);return 0;}
bool nativePush(void *s,void *c,uint32_t start,uint32_t end,bool first,bool last){
 assert((uintptr_t)s==sched&&(uintptr_t)c==ctx&&start==0x12345678&&end==0xABCDEF01&&first&&!last);
 assert(++nativeCalls<=expectedCalls);
 if(competingProducer){
  const auto retired=memory.get<uint64_t>(queue+0x4000);
  const auto pushed=memory.get<uint64_t>(queue+0x4048);
  assert((pushed+1)%512!=retired);
  memory.put<uint64_t>(queue+0x4048,(pushed+1)%512);
  assert((pushed+2)%512==retired);
  nativeSleeps=25000;
  return false;
 }
 if(nativeResult){
  auto retired=memory.get<uint64_t>(queue+0x4000),pushed=memory.get<uint64_t>(queue+0x4048);
  assert((pushed+1)%512!=retired&&"native enqueue called while valid queue still full");
  memory.put<uint64_t>(queue+pushed*32,ctx);memory.put<uint32_t>(queue+pushed*32+8,start);
  memory.put<uint32_t>(queue+pushed*32+12,end);memory.put<uint64_t>(queue+0x4048,(pushed+1)%512);
  ++nativeEnqueues;
 }
 return nativeResult;
}
uintptr_t stampGetter=(uintptr_t)nativeGetStamps;
// POLICY
void reset(bool full=true,uint64_t pushed=10){
 memory.blocks.clear();for(auto b:std::vector<std::pair<uintptr_t,size_t>>{{sched,0xD00},{ctx,0x100},{state,0x40},{owner,0x200},{task,0x300},{queue,0x4050},{stream,0x1C50},{stamps,4096}})memory.blocks.push_back({b.first,std::vector<uint8_t>(b.second)});
 memory.put<uintptr_t>(ctx+0xB8,state);memory.put<int32_t>(state+0x20,32);memory.put<uint8_t>(ctx+0x6C,2);
 memory.put<uintptr_t>(sched+0x10,owner);memory.put<uintptr_t>(owner+0x150,task);
 memory.put<uintptr_t>(sched+0xAA0+32*8,queue);memory.put<uintptr_t>(sched+0xCA0+2*8,stream);
 memory.put<uintptr_t>(stream+0x10,owner);memory.put<uintptr_t>(stream+0x20,sched);
 memory.put<uint64_t>(queue+0x4048,pushed);memory.put<uint64_t>(queue+0x4000,full?(pushed+1)%512:(pushed+20)%512);
 const auto w=stream+0x1400+32*32;
 memory.put<uintptr_t>(w,base+0x80000);memory.put<uint32_t>(w+8,0x10000|16);
 memory.put<uint32_t>(w+12,100);memory.put<uint32_t>(stamps+16*64,1);
 stampGetter=(uintptr_t)nativeGetStamps;
 step=nativeCalls=nativeEnqueues=0;hardware=[](unsigned){};observed={};
 nativeSleeps=0;competingProducer=false;
}
void pop(){memory.put<uint64_t>(queue+0x4000,(memory.get<uint64_t>(queue+0x4000)+1)%512);}
void check(bool result,unsigned sleeps,unsigned calls,bool native=true){
 expectedSleeps=sleeps;expectedCalls=calls;nativeResult=native;
 auto r=modeledPush((void*)sched,(void*)ctx,0x12345678,0xABCDEF01,true,false);
 assert(r==result&&step==sleeps&&nativeCalls==calls&&nativeEnqueues==unsigned(calls&&native));
 if(nativeEnqueues){
  const auto at=(memory.get<uint64_t>(queue+0x4048)+511)%512;
  assert(memory.get<uintptr_t>(queue+at*32)==ctx);
  assert(memory.get<uint32_t>(queue+at*32+8)==0x12345678&&memory.get<uint32_t>(queue+at*32+12)==0xABCDEF01);
 }
}
int main(){unsigned cases=0;
 reset(false);memory.put<uint64_t>(stamps+8,0x1122334455667788ULL);uint64_t output=0;
 copyCalls=0;assert(TGLPushWait::kernelRead(nofaultCopy,stamps+8,&output,8)&&output==0x1122334455667788ULL&&copyCalls==1);
 output=0;assert(TGLPushWait::kernelRead(nofaultCopy,stamps+8,&output,6)&&output==0x334455667788ULL&&copyCalls==2);
 copyCalls=0;
 assert(!TGLPushWait::kernelRead(nofaultCopy,0x600000,&output,8));
 assert(!TGLPushWait::kernelRead(nofaultCopy,UINT64_MAX-2,&output,8));
 assert(!TGLPushWait::kernelRead(nofaultCopy,stamps+8,&output,0));
 assert(!TGLPushWait::kernelRead(nofaultCopy,stamps+8,&output,9));
 assert(!TGLPushWait::kernelRead(nullptr,stamps+8,&output,8));assert(!copyCalls);
 assert(!TGLPushWait::kernelRead(partialCopy,stamps+8,&output,8));
 assert(!TGLPushWait::kernelRead(nofaultCopy,base+0xF0000,&output,8));
 puts("PASS production nofault policy: canonical bounded reads, overflow, missing/partial/unmapped copy rejection");

 for(bool n:{false,true}){reset(false);check(n,0,1,n);++cases;}
 reset();check(false,25000,0);++cases;
 reset();hardware=[](unsigned t){if(t==20000||t==40000)memory.put<uint32_t>(stamps+16*64,1+t/20000);if(t==60000)pop();};check(true,60000,1);++cases;
 reset();hardware=[](unsigned t){if(t==20000)memory.put<uint32_t>(stamps+7*64,99);};check(false,25000,0);++cases;
 reset();memory.put<uint32_t>(stamps+16*64,100);hardware=[](unsigned t){if(t==20000)memory.put<uint32_t>(stamps+16*64,101);};check(false,25000,0);++cases;
 reset();hardware=[](unsigned t){if(t==20000){memory.put<uintptr_t>(stream+0x1400+32*32,base+0x81000);memory.put<uint32_t>(stamps+16*64,2);}};check(false,25000,0);++cases;
 reset();hardware=[](unsigned t){if(t==20000){memory.put<uint32_t>(stream+0x1408+32*32,0x10000|17);memory.put<uint32_t>(stamps+17*64,2);}};check(false,25000,0);++cases;
 reset();memory.put<uint32_t>(stamps+32*64,10);hardware=[](unsigned t){if(t==20000)memory.put<uint32_t>(stamps+32*64,9);};check(false,25000,0);++cases;
 reset();memory.put<uint32_t>(stamps+32*64,0xFFFFFFFF);hardware=[](unsigned t){if(t==20000)memory.put<uint32_t>(stamps+32*64,0);if(t==40000)pop();};check(true,40000,1);++cases;
 reset();memory.put<uint32_t>(stamps+16*64,0xFFFFFFFE);memory.put<uint32_t>(stream+0x140C+32*32,2);hardware=[](unsigned t){if(t==20000)memory.put<uint32_t>(stamps+16*64,0);if(t==40000)pop();};check(true,40000,1);++cases;
 for(uint64_t pushed:{0ULL,510ULL,511ULL}){reset(true,pushed);hardware=[](unsigned t){if(t==200)pop();};check(true,200,1);++cases;}
 for(unsigned invalid=0;invalid<9;invalid++){
  reset();switch(invalid){
   case 0:memory.put<int32_t>(state+0x20,-1);break;
   case 1:memory.put<int32_t>(state+0x20,64);break;
   case 2:memory.put<uint8_t>(ctx+0x6C,5);break;
   case 3:memory.put<uint64_t>(queue+0x4000,512);break;
   case 4:memory.put<uintptr_t>(stream+0x10,owner+8);break;
   case 5:memory.put<uintptr_t>(stream+0x20,sched+8);break;
   case 6:memory.put<uintptr_t>(ctx+0xB8,base+0xF0000);break;
   case 7:stampGetter=0;break;
   case 8:memory.put<uintptr_t>(sched+0xAA0+32*8,0);break;
  }
  check(false,0,1,false);++cases;
 }
 reset();hardware=[](unsigned t){if(t==20000){memory.put<uint64_t>(queue+0x4000,12);memory.put<uint64_t>(queue+0x4048,11);}if(t==40000)pop();};check(true,40000,1);++cases;
 reset(true,510);hardware=[](unsigned t){if(t==20000){memory.put<uint64_t>(queue+0x4000,0);memory.put<uint64_t>(queue+0x4048,511);}if(t==40000)pop();};check(true,40000,1);++cases;
 reset();hardware=[](unsigned t){if(t==20000)memory.put<uintptr_t>(ctx+0xB8,base+0xF0000);};check(false,20000,1,false);++cases;
 // The first observation of room reserves nothing. Model another producer
 // taking that slot before native push enters its untouched retry loop.
 reset();competingProducer=true;hardware=[](unsigned t){if(t==10)pop();};
 check(false,10,1,false);
 assert(step+nativeSleeps==25010);++cases;
 printf("PASS %u modeled push/queue-consumer cases: retry ownership, dependency and counter wrap, unrelated/reached/changed-head progress, native args/results; hardware/getStamps/sleep are boundaries\n",cases);
}
'''
mutations=[
 ('no_refresh','header','if(changed)remaining=NativeSleeps;','if(changed)remaining=remaining;'),
 ('unrelated_progress','header','const uint32_t changed=progress(r.last,next);','const uint32_t changed=1;'),
 ('changed_head','header','a.head==b.head&&',''),
 ('past_target','header','!reached(a.observed,a.target)&&',''),
 ('reject_blit','header','engine>=5','engine>=2'),
 ('fake_success','policy','Decision::NoProgress)return false;','Decision::NoProgress)return true;'),
 ('arguments','policy','scheduler,context,start,end,first,last);','scheduler,context,end,start,first,last);'),
 ('user_pointer','header','(address>>47)!=0x1FFFF||',''),
 ('partial_copy','header','output),size)==size;','output),size)>0;'),
]
with tempfile.TemporaryDirectory(prefix='tgl-push-wait-') as directory:
 d=Path(directory)
 def run(label,h,w):
  (d/'kern_tgl_push_wait.hpp').write_text(h);cpp=d/(label+'.cpp');exe=d/label
  cpp.write_text(fixture.replace('// POLICY',w))
  subprocess.run(['clang++','-std=c++14','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer',str(cpp),'-o',str(exe)],check=True)
  return subprocess.run([str(exe)],text=True,capture_output=True,check=False)
 r=run('model',header,policy)
 if r.returncode: print(r.stdout,r.stderr);raise SystemExit(r.returncode)
 print(r.stdout,end='')
 for label,where,old,new in mutations:
  h,w=header,policy;target=h if where=='header' else w;assert target.count(old)==1,(label,target.count(old))
  if where=='header':h=h.replace(old,new)
  else:w=w.replace(old,new)
  r=run(label,h,w);assert r.returncode == -signal.SIGABRT and 'WEX_FIXTURE_ASSERT:' in r.stderr,(label,r.stdout,r.stderr)
  print('DETECTED',label)

def replay_native_push(image, push_symbol, notify_symbol, pushed, retire_after, expected_wait):
    scheduler, context, state, ring, buffer = [C.create_string_buffer(n) for n in (0xD00, 0x100, 0x140, 0x4050, 0x60)]
    put(context, 0xb8, address(state))
    put(context, 0x6c, 2, 'B')
    put(state, 0x20, 32, 'I')
    put(state, 0x130, address(buffer))
    put(buffer, 0x44, 0x1234, 'I')
    put(scheduler, 0xAA0+32*8, address(ring))
    put(ring, 0x4048, pushed)
    retired = (pushed+1) % 512
    put(ring, 0x4000, retired if retire_after >= 0 else (retired+1) % 512)
    observed = {'timeout': 0, 'blocked': 0, 'refs': [], 'notify': [], 'invalid': []}
    def wait_timeout(event, mode, interval, scale):
        if not event or (mode, interval, scale) != (0, 100, 1000):
            observed['invalid'].append(('timeout', event, mode, interval, scale))
        observed['timeout'] += 1
        return 0
    def block(continuation):
        if continuation:
            observed['invalid'].append(('block', continuation))
        observed['blocked'] += 1
        if observed['blocked'] == retire_after:
            put(ring, 0x4000, (retired+1) % 512)
        return 0
    imports = {
        '_assert_wait_timeout': image.callback(C.c_int, (C.c_void_p, C.c_int, C.c_uint32, C.c_uint32), wait_timeout),
        '_thread_block': image.callback(C.c_int, (C.c_void_p,), block),
        '_OSAddAtomic16': image.callback(C.c_int16, (C.c_int16, C.c_void_p),
                                         lambda d, p: observed['refs'].append((d, p)) or 0),
    }
    locations = {0x38cc5: '_assert_wait_timeout', 0x38ccc: '_thread_block', 0x38d37: '_OSAddAtomic16'}
    for site, info, name in image.external:
        if site in locations:
            assert locations[site] == name and info >> 28 == 2
            put(image.mem, site, image.jump(imports[name])-(image.base+site+4), 'i')
    image.override(notify_symbol, image.callback(None, (C.c_void_p, C.c_uint32),
                                                  lambda p, e: observed['notify'].append((p, e))))
    push = image.function(push_symbol, C.c_bool, C.c_void_p, C.c_void_p,
                          C.c_uint32, C.c_uint32, C.c_bool, C.c_bool)
    success = push(scheduler, context, 0x12345678, 0xABCDEF01, True, False)
    assert observed['timeout'] == observed['blocked'] == expected_wait and not observed['invalid'], observed
    assert success == (retire_after != 0)
    if success:
        assert get(ring, 0x4048, 'Q') == retired
        assert get(ring, pushed*32, 'Q') == address(context)
        assert get(ring, pushed*32+8) == 0x12345678
        assert get(ring, pushed*32+12) == 0xABCDEF01
        assert observed['refs'] == [(1, address(context)+0x60)]
        assert observed['notify'] == [(address(scheduler), 2)]
    else:
        assert get(ring, 0x4048, 'Q') == pushed and not observed['refs'] and not observed['notify']


def verify_scheduler_symbol_owner(text):
    qualifier = re.search(r'bool XE::qualifyTGLSchedulerPush\(.*?\n}', text, re.S)[0]
    if qualifier.count(PUSH_SYMBOL) != 1 or PUSH_SYMBOL in text.replace(qualifier, '', 1):
        raise ValueError('Native push symbol referenced outside the read-only audit')
    return qualifier


qualifier_definition = verify_scheduler_symbol_owner(source)
late_route = (
    '    KernelPatcher::RouteRequest pushRoute[] {{"' + PUSH_SYMBOL + '", wrapTGLMTLBlitExecute}};\n'
    '    patcher.routeMultiple(index,pushRoute,1,address,size);'
)
audit_publication = 'setProperty("TGLSchedulerNativePushQualified",nativePushQualified);'
assert source.count(audit_publication) == 1
try:
    verify_scheduler_symbol_owner(source.replace(audit_publication, audit_publication+'\n'+late_route))
except ValueError as exc:
    if str(exc) != 'Native push symbol referenced outside the read-only audit':
        raise
    print('DETECTED late_scheduler_route')
else:
    raise AssertionError('Startup symbol check missed a route after audit publication')

if len(sys.argv)>1:
 qualifier=qualifier_definition.split('{',1)[1].rsplit('}',1)[0]
 production_call=re.search(
  r'const bool pushWaitRequested=checkKernelArgument.*?setProperty\("TGLSchedulerNativePushQualified",nativePushQualified\);',
  source,re.S,
 )[0]
 production_gate=re.search(r'const bool candidateReady = resourcesReady &&[^;]+;',source)[0]
 production_gate=production_gate.replace('installTGLBlitCopy(patcher,index,address,size)','blitCopyReady').replace(
     'installTGLHeapDepthResolve(patcher,currentGraphics,index,address,size,heapRollbackFailed)',
     'heapDepthReady',
 )
 # These other producer assumptions are explicit in the separate accelerator
 # resource contract fixture, not generated from the production expression.
 resources=(root/'tests/accelerator_resources.py').read_text()
 prerequisites=re.search(r'prerequisites = """(.*?)"""\.split\(\)',resources,re.S)[1].split()
 modeled='bool resourcesReady=true; bool '+','.join(n+'=true' for n in prerequisites)+';'
 native_fixture=r'''
#include "kern_tgl_push_wait.hpp"
#include "kern_xelp_call_target.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <cstdlib>
#undef assert
#define assert(expr) do { if (!(expr)) { \
 if (std::fputs("WEX_FIXTURE_ASSERT: " #expr "\n",stderr)<0) std::_Exit(2); \
 std::abort(); } } while (0)
using mach_vm_address_t=uintptr_t;
// Platform symbol addresses model the two Mach KPI providers. Their bodies
// are not executed; KXLD's signed BRANCH relocation is replayed below.
struct FunctionReference {uintptr_t value{};void *operator&(){return reinterpret_cast<void *>(value);}} assert_wait_timeout,thread_block;
uintptr_t nativeImage;size_t nativeSpan;bool nofaultMissing=false;
uint64_t nativeCopy(uint64_t address,uint64_t output,uint64_t size){
 if(address<nativeImage||address-nativeImage>nativeSpan||size>nativeSpan-(address-nativeImage))return 0;
 memcpy((void*)output,(const void*)address,size);return size;
}
// RAM-image address-space adapter. The production canonical/nofault policy
// is executed above against a modeled high kernel address space.
struct TGLPushImportRead {
 TGLPushWait::NoFaultCopy copy;
 bool operator()(uintptr_t address,void *out,size_t size)const{return copy&&size&&size<=8&&copy(address,(uintptr_t)out,size)==size;}
};
struct KernelPatcher {
 static constexpr size_t KernelID=SIZE_MAX;
 enum class Error{NoError,Failed};Error error=Error::NoError;unsigned routes=0,wrong=0,lookups=0;
 Error getError(){return error;}void clearError(){error=Error::NoError;}
 uintptr_t solveSymbol(size_t index,const char*n){
  ++lookups;
  assert(index==KernelID&&!strcmp(n,"_ml_nofault_copy"));return nofaultMissing?0:(uintptr_t)nativeCopy;
 }
 template<class T>T solveSymbol(size_t index,const char*n,uintptr_t address,size_t){
  assert(index==0);
  if(!strcmp(n,"__ZN12IGScheduler54pushEP17IGHardwareContextjjbb"))return address+0x38C52+(wrong==1);
  if(!strcmp(n,"__ZNK11IGAccelTask9getStampsEv"))return address+0x8248+(wrong==2);
  return 0;
 }
 struct RouteRequest{const char*symbol;bool(*replacement)(void*,void*,uint32_t,uint32_t,bool,bool);uintptr_t &original;};
 bool routeMultiple(size_t,RouteRequest*,size_t,uintptr_t,size_t){++routes;return false;}
};
struct OSSerialize{};
bool requested=true;
bool checkKernelArgument(const char *name){assert(!strcmp(name,"-wex-experimental-push-wait"));return requested;}
bool publishedRequest,publishedWait,publishedAudit;unsigned publications;
struct IORegistryEntry{static IORegistryEntry*getRegistryRoot(){static IORegistryEntry r;return &r;}
 void setProperty(const char*n,bool b){
  ++publications;
  if(!strcmp(n,"TGLSchedulerPushWaitRequested"))publishedRequest=b;
  else if(!strcmp(n,"TGLSchedulerPushWaitReady"))publishedWait=b;
  else if(!strcmp(n,"TGLSchedulerNativePushQualified"))publishedAudit=b;
  else assert(false);
 }};
struct XE {
 bool qualifyTGLSchedulerPush(KernelPatcher&patcher,size_t index,uintptr_t address,size_t size){
 // QUALIFIER
 }
 bool start(KernelPatcher&patcher,uintptr_t address,size_t size){size_t index=0;
 // MODELED_PREREQUISITES
 // PRODUCTION_CALL
 // PRODUCTION_GATE
 return candidateReady;
 }
};
int main(int argc,char**argv){
 assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);size_t size=ftell(f);rewind(f);
 std::vector<uint8_t> bytes(size+8192);assert(fread(bytes.data(),1,size,f)==size);fclose(f);unsigned cases=0;
 auto check=[&](bool qualified,unsigned wrong,size_t length){
  nativeImage=(uintptr_t)bytes.data();nativeSpan=bytes.size();
  XE x;KernelPatcher p;p.wrong=wrong;publications=0;
  const auto before=bytes;
  publishedRequest=!requested;publishedWait=true;publishedAudit=!qualified;
  const bool returned=x.start(p,(uintptr_t)bytes.data(),length);
  assert(!p.routes&&"native push must own the only retry allowance");
  assert(p.lookups==unsigned(requested)&&"disabled audit reached kernel symbol lookup");
  assert(returned&&publications==3&&p.error==KernelPatcher::Error::NoError);
  assert(publishedRequest==requested&&!publishedWait&&publishedAudit==qualified);
  assert(bytes==before);
  ++cases;
 };
 auto relocate=[&](uintptr_t first,uintptr_t second){
  assert_wait_timeout.value=first;thread_block.value=second;
  for(auto entry:std::vector<std::pair<size_t,uintptr_t>>{{0x38CC5,first},{0x38CCC,second}}){
   const intptr_t delta=intptr_t(entry.second)-intptr_t((uintptr_t)bytes.data()+entry.first+4);
   assert(delta>=INT32_MIN&&delta<=INT32_MAX);int32_t value=int32_t(delta);memcpy(bytes.data()+entry.first,&value,4);
  }
 };
 // Default admission leaves the native implementation untouched, even on an
 // image unqualified for the offline policy.
 requested=false;
 check(false,0,0);
 requested=true;
 // The original producer assumption (unrelocated zero operands) must fail.
 assert_wait_timeout.value=(uintptr_t)bytes.data()+0x400000;
 thread_block.value=(uintptr_t)bytes.data()+0x500000;
 check(false,0,size);
 relocate((uintptr_t)bytes.data()+0x400000,(uintptr_t)bytes.data()+0x500000);
 check(true,0,size);
 requested=false;
 check(false,0,size);
 requested=true;
 check(false,1,size);check(false,2,size);
 check(false,0,0x3CA33);
 // Independently selected consumer ranges for the layout/retry contract.
 for(auto span:std::vector<std::pair<size_t,size_t>>{{0x38C52,0x38C75},{0x38C75,0x38CA2},{0x38CB5,0x38CD7},{0x38D3B,0x38D4F},{0x3B5F1,0x3B5FD},{0x3B66A,0x3B67A},{0x3B749,0x3B778},{0x2ABDB,0x2ABEE},{0x8248,0x8259},{0x38D8A,0x38D95},{0x3C920,0x3C92E},{0x3C9E9,0x3C9F5}}){
  for(size_t i=span.first;i<span.second;++i){bytes[i]^=1;check(false,0,size);bytes[i]^=1;}
 }
 // KC shared stubs/GOT are outside the calling kext's declared extent.
 auto branch=[&](size_t operand,uintptr_t entry){int64_t delta=int64_t(entry)-int64_t((uintptr_t)bytes.data()+operand+4);assert(delta>=INT32_MIN&&delta<=INT32_MAX);int32_t d=int32_t(delta);memcpy(bytes.data()+operand,&d,4);};
 auto stub=[&](size_t operand,size_t off,uintptr_t expected){
  uint8_t *code=bytes.data()+size+off;code[0]=0xFF;code[1]=0x25;int32_t d=10;memcpy(code+2,&d,4);memcpy(code+16,&expected,8);
  branch(operand,(uintptr_t)code);
 };
 stub(0x38CC5,0x100,assert_wait_timeout.value);stub(0x38CCC,0x200,thread_block.value);check(true,0,size);
 nofaultMissing=true;check(false,0,size);nofaultMissing=false;
 bytes[size+0x100]=0x90;check(false,0,size);bytes[size+0x100]=0xFF;
 uintptr_t wrong=thread_block.value;memcpy(bytes.data()+size+0x110,&wrong,8);check(false,0,size);
 memcpy(bytes.data()+size+0x110,&assert_wait_timeout.value,8);
 int32_t unmapped=0x100000;memcpy(bytes.data()+size+0x102,&unmapped,4);check(false,0,size);
 int32_t mapped=10;memcpy(bytes.data()+size+0x102,&mapped,4);
 uintptr_t cycle=(uintptr_t)bytes.data()+size+0x100;memcpy(bytes.data()+size+0x110,&cycle,8);check(false,0,size);
 memcpy(bytes.data()+size+0x110,&assert_wait_timeout.value,8);check(true,0,size);
 // Retain admission when both image placement and valid KPI bindings change.
 relocate((uintptr_t)bytes.data()-0x400000,(uintptr_t)bytes.data()+0x600000);check(true,0,size);
 std::vector<uint8_t> moved=bytes;bytes.swap(moved);
 relocate((uintptr_t)bytes.data()+0x300000,(uintptr_t)bytes.data()-0x200000);check(true,0,size);
 printf("PASS %u pinned-donor audits: exact queue/stamp/wait ABI guards and no routing on either boot path\n",cases);
}
'''
 with tempfile.TemporaryDirectory(prefix='tgl-push-native-') as directory:
  d=Path(directory);cpp=d/'test.cpp';exe=d/'test'
  verified=d/'verified-donor';verified.write_bytes(data)
  changed=d/'changed-donor'
  changed.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
  invalid=subprocess.run([sys.executable,'-O',str(Path(__file__).resolve()),str(changed)],
                         capture_output=True,text=True,check=False)
  if invalid.returncode!=1 or invalid.stderr.strip()!='Unqualified scheduler donor digest':
   raise AssertionError(('WEX_SCHEDULER_DIGEST',invalid.returncode,invalid.stderr))
  print('DETECTED changed_scheduler_donor_under_optimization')
  (d/'kern_tgl_push_wait.hpp').write_text(header)
  (d/'kern_xelp_call_target.hpp').write_text(call_header)
  text=native_fixture.replace('// QUALIFIER',qualifier).replace('// MODELED_PREREQUISITES',modeled).replace('// PRODUCTION_CALL',production_call).replace('// PRODUCTION_GATE',production_gate)
  cpp.write_text(text)
  subprocess.run(['clang++','-std=c++14','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer',str(cpp),'-o',str(exe)],check=True)
  subprocess.run([str(exe),str(verified)],check=True)
  for label,old,bad in [
      ('forced_audit','pushWaitRequested && qualifyTGLSchedulerPush(patcher,index,address,size)','true'),
      ('audit_without_opt_in','pushWaitRequested && qualifyTGLSchedulerPush(patcher,index,address,size)',
       'qualifyTGLSchedulerPush(patcher,index,address,size)'),
      ('false_ready','"TGLSchedulerPushWaitReady",false','"TGLSchedulerPushWaitReady",true'),
      ('route_push','return qualified;',
       'if (qualified) patcher.routeMultiple(index,nullptr,0,address,size); return qualified;'),
  ]:
   assert text.count(old)==1
   mutated=text.replace(old,bad)
   cpp.write_text(mutated)
   subprocess.run(['clang++','-std=c++14','-O1','-g','-fsanitize=address,undefined',str(cpp),'-o',str(exe)],check=True)
   r=subprocess.run([str(exe),str(verified)],capture_output=True,text=True,check=False)
   assert r.returncode == -signal.SIGABRT and 'WEX_FIXTURE_ASSERT:' in r.stderr,(label,r.stdout,r.stderr)
   print('DETECTED',label)

  # A correct instruction shape is insufficient when the bound KPI is wrong.
  assert call_header.count('return target==expected ? target : 0;')==1
  (d/'kern_xelp_call_target.hpp').write_text(call_header.replace('return target==expected ? target : 0;','return expected;'))
  cpp.write_text(text)
  subprocess.run(['clang++','-std=c++14','-O1','-g','-fsanitize=address,undefined',str(cpp),'-o',str(exe)],check=True)
  r=subprocess.run([str(exe),str(verified)],capture_output=True,text=True,check=False)
  assert r.returncode == -signal.SIGABRT and 'WEX_FIXTURE_ASSERT:' in r.stderr,('wrong_callee',r.stdout,r.stderr)
  print('DETECTED wrong_callee')


 # The pinned Intel CI also executes native push instructions. Sleep,
 # retain and notification are recording leaves. ARM can still audit bytes.
 if platform.machine() == 'x86_64':
    image = Image(data)
    push_symbol = PUSH_SYMBOL
    notify_symbol = '__ZN12IGScheduler56notifyE10IGHwCsType'
    assert image.symbols[push_symbol] == 0x38c52
    assert image.symbols[notify_symbol] == 0x37edc
    for pushed, retire_after, expected_wait in ((10, 0, 25000), (511, 20, 20), (0, -1, 0)):
        replay_native_push(image, push_symbol, notify_symbol, pushed, retire_after, expected_wait)
    print('PASS native push: one saturated wait, delayed retirement with wrap, and immediate enqueue')
 else:
    print('SKIP native push execution: requires an x86_64 Python process')
