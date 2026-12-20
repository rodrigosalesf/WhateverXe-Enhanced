#!/usr/bin/env python3
"""Production texture-copy handoff; native queue/decoder are recording leaves.

The tracked-resource contract requires the preceding render to be submitted
before the texture-copy decoder reads its access events. Native fill and buffer
copy already replay at their entry; the captured texture-copy token does not.
GPU visibility, native event bodies and kernel installation remain hardware
boundaries. No binary, device or test-only branch in production is used here.
"""
import ctypes as C
from pathlib import Path
import platform
from native_macho import Image, address, put
import re, subprocess, tempfile, sys, hashlib, signal
if not __debug__:
    raise SystemExit('Blit qualification requires Python assertions')
root=Path(__file__).resolve().parents[1]
sourcetext=(root/'WhateverXe/kern_xe.cpp').read_text()
s=sourcetext
body=re.search(r'uint32_t XE::wrapTGLMTLBlitExecute\(.*?\n}',s,re.S)[0]
fixture=r'''
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <sys/mman.h>
#include <cstdlib>
#undef assert
#define assert(expr) do { if (!(expr)) { \
 if (std::fputs("WEX_FIXTURE_ASSERT: " #expr "\n",stderr)<0) std::_Exit(2); \
 std::abort(); } } while (0)
struct XE {uintptr_t orgTGLMTLBlitExecute{},tglMTLBlitReplay{};
 static uint32_t wrapTGLMTLBlitExecute(uint32_t,void*,void*,const void*,void*,void*,void*,void*,void*);
} object,*callbackXE=&object;
#define FunctionCast(f,p) reinterpret_cast<decltype(&f)>(p)
struct Queue {
 uint8_t reserved[0x748]{};void *deferred;bool pending,visible;
 Queue(bool p,bool v):deferred(p?this:nullptr),pending(p),visible(v){}
};
static_assert(offsetof(Queue,deferred)==0x748,"native deferred command pointer");
struct SegmentResources {uint8_t reserved[12];uint32_t count;void **entries;};
static_assert(offsetof(SegmentResources,count)==0xc && offsetof(SegmentResources,entries)==0x10,
              "native resource table layout");
void *expected[8];uint32_t token,result;bool replayExpected;unsigned replayCalls,copyCalls;
void replay(void *p,bool force){
 assert(p==expected[0]&&!force&&copyCalls==0&&replayCalls==0);
 auto q=static_cast<Queue*>(p);if(q->pending){q->pending=false;q->visible=true;q->deferred=nullptr;}++replayCalls;
}
uint32_t decoder(uint32_t t,void*q,void*r,const void*c,void*d,void*h,void*a,void*x,void*e){
 void *got[]={q,r,const_cast<void*>(c),d,h,a,x,e};
 assert(t==token);for(unsigned i=0;i<8;i++)assert(got[i]==expected[i]);
 assert(copyCalls++==0);
 if(replayExpected)assert(static_cast<Queue*>(q)->visible&&"copy observed an unsubmitted render");
 assert(replayCalls==unsigned(replayExpected));return result;
}
static unsigned acquisitions;
#define __atomic_load_n(ptr,order) (++acquisitions, __atomic_load_n(ptr,order))
// PRODUCTION
#undef __atomic_load_n
int main(){
 object.orgTGLMTLBlitExecute=(uintptr_t)decoder;
 uint32_t command[16]{};unsigned cases=0;char objects[7]{};
 void *entries[]={objects,nullptr,objects+1};SegmentResources resources{{},3,entries};
 command[9]=0;command[10]=2;
 for(bool installed:{false,true})for(bool pending:{false,true})
 for(uint32_t t:{0x10001u,0x30000u,0x30001u,0x30002u,0x30003u,0x30004u,0x30005u,0x30006u,0x40000u})
 for(uint32_t size:{0u,8u,55u,56u,60u})for(bool present:{false,true})
 for(uint32_t status:{0u,0xe00002c2u,0xe00002bcu}){
  Queue q{pending,!pending};token=t;result=status;command[0]=t;command[1]=size;
  expected[0]=&q;expected[1]=&resources;expected[2]=present?command:nullptr;
  for(unsigned i=3;i<8;i++)expected[i]=objects+i-2;
  object.tglMTLBlitReplay=installed?(uintptr_t)replay:0;
  replayExpected=installed&&present&&t==0x30001&&size==56&&pending;
  replayCalls=copyCalls=0;
  acquisitions=0;
  auto got=XE::wrapTGLMTLBlitExecute(t,expected[0],expected[1],expected[2],expected[3],expected[4],expected[5],expected[6],expected[7]);
  assert(acquisitions==unsigned(t==0x30001 && present));
  assert(got==status&&copyCalls==1&&replayCalls==unsigned(replayExpected));
  assert(q.pending==(pending&&!replayExpected));++cases;
 }
 // The pinned decoder rejects an out-of-range index or empty slot on either
 // side with status 9, before it consumes resource events.
 for(uint32_t bad:{1U,3U,UINT32_MAX}) for(unsigned index:{9U,10U}){
  Queue q{true,false};token=0x30001;result=9;
  command[0]=token;command[1]=56;command[9]=0;command[10]=2;command[index]=bad;
  expected[0]=&q;expected[1]=&resources;expected[2]=command;
  object.tglMTLBlitReplay=(uintptr_t)replay;replayExpected=false;replayCalls=copyCalls=0;
  assert(XE::wrapTGLMTLBlitExecute(token,&q,&resources,command,expected[3],expected[4],expected[5],expected[6],expected[7])==9);
  assert(q.pending&&!q.visible&&copyCalls==1&&!replayCalls);++cases;
 }
 // Unrelated tokens retain native ownership without inspecting their payload.
 void *guard=mmap(nullptr,4096,PROT_NONE,MAP_ANON|MAP_PRIVATE,-1,0);assert(guard!=MAP_FAILED);
 Queue q{true,false};expected[0]=&q;expected[2]=guard;token=0x40000;result=0xe00002c2;
 object.tglMTLBlitReplay=(uintptr_t)replay;replayCalls=copyCalls=0;replayExpected=false;
 assert(XE::wrapTGLMTLBlitExecute(token,expected[0],expected[1],guard,expected[3],expected[4],expected[5],expected[6],expected[7])==result);
 assert(q.pending&&copyCalls==1&&!replayCalls);++cases;
 // The new queue field is not read before existing readiness and input
 // validation. The decoder is a leaf model and still receives the same queue.
 expected[0]=guard;expected[2]=command;token=0x30001;
 for(unsigned invalid=0;invalid<4;++invalid) {
  object.tglMTLBlitReplay=invalid?(uintptr_t)replay:0;
  command[1]=invalid==1?55:56;command[9]=invalid==2?3:0;command[10]=invalid==3?1:2;
  replayCalls=copyCalls=0;replayExpected=false;
  assert(XE::wrapTGLMTLBlitExecute(token,guard,&resources,command,expected[3],expected[4],expected[5],expected[6],expected[7])==result);
  assert(copyCalls==1&&!replayCalls);++cases;
 }
 munmap(guard,4096);
 // Reuse the same queue across idle, pending and consumed states. An empty
 // snapshot is local to one invocation and cannot suppress later render work.
 Queue persistent{false,true};expected[0]=&persistent;command[1]=56;command[9]=0;command[10]=2;
 object.tglMTLBlitReplay=(uintptr_t)replay;
 for(bool pending:{false,true,false,true,false}) {
  persistent.pending=pending;persistent.visible=!pending;persistent.deferred=pending?&persistent:nullptr;
  replayExpected=pending;replayCalls=copyCalls=0;
  assert(XE::wrapTGLMTLBlitExecute(token,&persistent,&resources,command,expected[3],expected[4],expected[5],expected[6],expected[7])==result);
  assert(!persistent.pending&&persistent.visible&&!persistent.deferred&&copyCalls==1);++cases;
 }
 printf("PASS %u production handoffs: pending render before copy, no empty replay call, native arguments/results and prior validation retained; native bodies/GPU are boundaries\n",cases);
}
'''
mutations=[
 ('omit_replay','reinterpret_cast<Replay>(replay)(queue,false);','(void)queue;'),
 ('wrong_token','token==0x30001','token==0x30002'),
 ('invalid_header','length==0x38', 'length!=0x38'),
 ('missing_source_slot','entries && entries[source] && entries[destination]',
                        'entries && entries[destination]'),
 ('missing_destination_slot','entries && entries[source] && entries[destination]',
                             'entries && entries[source]'),
 ('corrupt_context','accelerator,context,event);','accelerator,descriptor,event);'),
 ('replay_empty_queue','if (pending)', 'if (true)'),
]
with tempfile.TemporaryDirectory(prefix='tgl-blit-copy-') as directory:
 d=Path(directory)
 def exercise(name,text):
  cpp=d/(name+'.cpp');exe=d/name;cpp.write_text(fixture.replace('// PRODUCTION',text))
  subprocess.run(['clang++','-std=c++14','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer',str(cpp),'-o',str(exe)],check=True)
  return subprocess.run([str(exe)],capture_output=True,text=True,check=False)
 r=exercise('production',body)
 if r.returncode:print(r.stderr);raise SystemExit(r.returncode)
 print(r.stdout,end='')
 for name,old,new in mutations:
  assert body.count(old)==1,name
  r=exercise(name,body.replace(old,new));assert r.returncode == -signal.SIGABRT and 'WEX_FIXTURE_ASSERT:' in r.stderr,(name,r.stdout,r.stderr)
  print('DETECTED',name)

# Optional pinned-donor mode checks the actual production registration block,
# including every guarded byte and both route-failure outcomes. It executes the
# installer on a RAM copy; native queue/decoder/GPU bodies remain boundaries.
if len(sys.argv)>1:
 donor=Path(sys.argv[1]);data=donor.read_bytes()
 if hashlib.sha256(data).hexdigest() not in {
  'b4893d74f6a52ba01bcf7c18b019445c61f39b754a7cfab62d9d97ff5b5338a0',
  '630ae465b0d0ea8fad72ad4eb1be3d56da361fe8f4ae69acfd59a125e6831ca1',
  'ee7cc11bac5281733239824d71eed6f968bef4e5148395caf3e61407d7f2ce89',
  '6c8ab6cce50b9529679ee4fdf5b1c37d091677d945076f41cb4b7f8196c51449',
 }:
  raise SystemExit('Unqualified blit donor digest')
 installer=re.search(r'bool XE::installTGLBlitCopy\(.*?\n}',sourcetext,re.S)[0]
 installer=installer.split('{',1)[1].rsplit('}',1)[0]
 production_gate=re.search(r'bool candidateReady = resourcesReady &&[^;]+;',sourcetext)[0]
 # The opt-in SurfacePitch route has its own donor replay. Use the normal
 # unrequested path here and retain the real Blit pointer publication.
 production_gate+='\n'+re.search(
     r'__atomic_store_n\(&tglMTLBlitReplay,[^;]+;\s*'
     r'tglAcceleratorReady = candidateReady;\s*'
     r'IORegistryEntry::getRegistryRoot\(\)->setProperty\("TGLBlitCopyReplayReady",candidateReady\);',
     sourcetext,
 )[0]
 production_gate=production_gate.replace(
     'installTGLHeapDepthResolve(patcher,currentGraphics,index,address,size,heapRollbackFailed)',
     'allowHeap',
 )
 resources=(root/'tests/accelerator_resources.py').read_text()
 prerequisites=re.search(r'prerequisites = """(.*?)"""\.split\(\)',resources,re.S)[1].split()
 modeled='bool resourcesReady=allowAdmission; bool '+','.join(n+'=true' for n in prerequisites if n not in {'blitCopyReady','heapDepthReady'})+';'
 native_fixture=r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>
using mach_vm_address_t=uintptr_t;
using Execute=uint32_t(*)(uint32_t,void*,void*,const void*,void*,void*,void*,void*,void*);
struct KernelPatcher {
 struct RouteRequest {const char *symbol;Execute replacement;uintptr_t &original;};
 bool wrongSymbol=false;unsigned routes=0,mode=0;
 enum class Error {NoError,Failed};Error error=Error::NoError;
 static constexpr const char *executeSymbol="__ZN21IntelMTLBlitFunctions7executeEN12IntelMTLBlit7eTokensER19IGAccelCommandQueueR26IGAccelSegmentResourceListRK20IOAccelKernelCommandR24IGAccelCommandDescriptorR13IGHeapsAccessR22IOGraphicsAccelerator2R17IGHardwareContextR12IOAccelEvent";
 template<class T>T solveSymbol(size_t,const char* name,uintptr_t base,size_t){return !strcmp(name,executeSymbol)?base+0x59950+(wrongSymbol?1:0):0;}
 void clearError(){error=Error::NoError;}
 bool routeMultiple(size_t,RouteRequest *r,size_t n,uintptr_t,size_t);
};
static bool ready,allowAdmission=true,allowHeap=true;static unsigned publications;
struct IORegistryEntry {
 static IORegistryEntry *getRegistryRoot(){static IORegistryEntry root;return &root;}
 void setProperty(const char *name,bool value){assert(!strcmp(name,"TGLBlitCopyReplayReady"));ready=value;++publications;}
};
template<class T,size_t N>constexpr size_t arrsize(const T(&)[N]){return N;}
struct XE {
 bool tglAcceleratorReady=false;
 uintptr_t tglMTLBlitReplay=0x123,orgTGLMTLBlitExecute=0x456;
 static uint32_t wrapTGLMTLBlitExecute(uint32_t,void*,void*,const void*,void*,void*,void*,void*,void*){return 0;}
 bool installTGLBlitCopy(KernelPatcher &patcher,size_t index,uintptr_t address,size_t size){
 INSTALLER
 }
 void install(KernelPatcher &patcher,uintptr_t address,size_t size){size_t index=0;
 MODELED_PREREQUISITES
 PRODUCTION_GATE
 }
};
bool KernelPatcher::routeMultiple(size_t index,RouteRequest *r,size_t n,uintptr_t,size_t){
 if(index!=0||n!=1||strcmp(r[0].symbol,executeSymbol)){error=Error::Failed;return false;}
 assert(r[0].replacement==XE::wrapTGLMTLBlitExecute);++routes;
 if(mode==1){error=Error::Failed;return false;}
 r[0].original=0xfeed;
 if(mode==2){error=Error::Failed;return false;}
 return true;
}
int main(int argc,char **argv){
 assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);size_t length=ftell(f);rewind(f);
 std::vector<uint8_t> bytes(length);assert(fread(bytes.data(),1,length,f)==length);fclose(f);
 const uint8_t execute[]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x81,0xec,0xd8,1,0,0};
 const uint8_t replay[]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x48,0x4c,0x8b,0xbf,0x48,7,0,0,0x4d,0x85,0xff,0x0f,0x84,0x3c,2,0,0};
 const uint8_t emptyReturn[]={0x48,0x83,0xc4,0x48,0x5b,0x41,0x5c,0x41,0x5d,0x41,0x5e,0x41,0x5f,0x5d,0xc3};
 const uint8_t copy[]={0x41,0x83,0x7d,4,0x38,0x0f,0x85,0x52,2,0,0};
 assert(length>0x5b018&&!memcmp(bytes.data()+0x59950,execute,sizeof(execute))&&!memcmp(bytes.data()+0x5adac,replay,sizeof(replay))&&!memcmp(bytes.data()+0x59a0a,copy,sizeof(copy))&&!memcmp(bytes.data()+0x5b009,emptyReturn,sizeof(emptyReturn)));
 unsigned cases=0;
 // Exact-name and address guards must fail independently.
 {KernelPatcher p;XE x;const auto base=(uintptr_t)bytes.data();
  const char *bad="__ZN21IntelMTLBlitFunctions7execute_bad";
  assert(p.solveSymbol<uintptr_t>(0,bad,base,length)==0);
  KernelPatcher::RouteRequest route{bad,XE::wrapTGLMTLBlitExecute,x.orgTGLMTLBlitExecute};
  assert(!p.routeMultiple(0,&route,1,base,length)&&!p.routes&&x.orgTGLMTLBlitExecute==0x456);
 }
 auto check=[&](bool expected,unsigned mode,bool symbol,size_t size){
  XE x;KernelPatcher p;p.mode=mode;p.wrongSymbol=symbol;publications=0;ready=!expected;
  x.install(p,(uintptr_t)bytes.data(),size);
  assert(ready==expected&&x.tglAcceleratorReady==expected&&publications==1&&p.error==KernelPatcher::Error::NoError);
  if(expected)assert(p.routes==1&&x.tglMTLBlitReplay==(uintptr_t)bytes.data()+0x5adac&&x.orgTGLMTLBlitExecute==0xfeed);
  else assert(x.tglMTLBlitReplay==0);
  if(!expected&&!mode&&allowHeap)assert(p.routes==0&&x.orgTGLMTLBlitExecute==0x456);
  if(!allowHeap)assert(p.routes==1&&x.orgTGLMTLBlitExecute==0xfeed);
  ++cases;
 };
 check(true,0,false,length);check(false,0,true,length);
 allowAdmission=false;
 check(false,0,false,length);
 allowAdmission=true;
 allowHeap=false;
 check(false,0,false,length);
 allowHeap=true;
 check(false,1,false,length);check(false,2,false,length);
 check(false,0,false,0);check(false,0,false,0x59950);check(false,0,false,0x5b018);
 for(auto range:{std::pair<size_t,size_t>{0x59950,sizeof(execute)},{0x5adac,sizeof(replay)},
                 {0x5b009,sizeof(emptyReturn)},
                 {0x59a0a,sizeof(copy)},{0x59a19,0x59a36-0x59a19},{0x59cc9,0x59ceb-0x59cc9}})
  for(size_t i=0;i<range.second;i++){bytes[range.first+i]^=1;check(false,0,false,length);bytes[range.first+i]^=1;}
 printf("PASS %u pinned-donor production installs: every opcode/symbol/bounds guard, route failures, registration and readiness; native callees/GPU unexecuted\n",cases);
}
'''
 with tempfile.TemporaryDirectory(prefix='tgl-blit-copy-native-') as directory:
  d=Path(directory);cpp=d/'installer.cpp';exe=d/'installer'
  verified=d/'verified-donor';verified.write_bytes(data)
  text=native_fixture.replace('INSTALLER',installer).replace('MODELED_PREREQUISITES',modeled)
  def exercise_install(gate):
   cpp.write_text(text.replace('PRODUCTION_GATE',gate))
   subprocess.run(['clang++','-std=c++14','-O1','-g','-fsanitize=address,undefined',str(cpp),'-o',str(exe)],check=True)
   return subprocess.run([str(exe),str(verified)],capture_output=True,text=True,check=False)
  r=exercise_install(production_gate)
  if r.returncode:print(r.stderr);raise SystemExit(r.returncode)
  print(r.stdout,end='')
  for name,old,new,marker in (
      ('route_before_prerequisites','bool candidateReady',
       'const bool routeReady=installTGLBlitCopy(patcher,index,address,size); bool candidateReady',
       'p.routes==0'),
      ('publish_on_failed_heap','candidateReady ? address+0x5ADAC : 0',
       '(candidateReady || !allowHeap) ? address+0x5ADAC : 0','x.tglMTLBlitReplay==0'),
  ):
   gate=production_gate
   if name=='route_before_prerequisites':
    gate=gate.replace('installTGLBlitCopy(patcher,index,address,size)', 'routeReady')
   r=exercise_install(gate.replace(old,new))
   assert r.returncode == -signal.SIGABRT and marker in r.stderr,(name,r.stdout,r.stderr)
   print('DETECTED',name)
  for name,guard in (
      ('missing_replay_prefix',
       '!memcmp(reinterpret_cast<void *>(address+0x5ADAC),replayHead,sizeof(replayHead)) &&'),
      ('missing_empty_epilogue',
       '!memcmp(reinterpret_cast<void *>(address+0x5B009),replayEmptyReturn,sizeof(replayEmptyReturn)) &&'),
  ):
   assert text.count(guard)==1,name
   original=text
   text=text.replace(guard,'')
   r=exercise_install(production_gate)
   text=original
   assert r.returncode == -signal.SIGABRT and 'ready==expected' in r.stderr,(name,r.stdout,r.stderr)
   print('DETECTED',name)

 # Independently check the rejection codes in the original decoder. These
 # exits precede resource/event calls and so need no callable GPU stubs.
 if platform.machine() == 'x86_64':
  image=Image(data)
  # Execute the exact empty replay branch with no imports bound. The body
  # must reach its guarded epilogue without changing any queue storage.
  replay=C.CFUNCTYPE(None,C.c_void_p,C.c_bool)(image.base+0x5ADAC)
  for value in (0,0xa5,0xff):
   queue=C.create_string_buffer(bytes([value])*0x750)
   put(queue,0x748,0)
   before=bytes(queue)
   replay(address(queue),False)
   assert bytes(queue)==before
  print('PASS native empty replay: all queue bytes unchanged, no imports required')
  symbol = (
      '__ZN21IntelMTLBlitFunctions7executeEN12IntelMTLBlit7eTokensER19IGAccelCommandQueue'
      'R26IGAccelSegmentResourceListRK20IOAccelKernelCommandR24IGAccelCommandDescriptor'
      'R13IGHeapsAccessR22IOGraphicsAccelerator2R17IGHardwareContextR12IOAccelEvent'
  )
  assert image.symbols[symbol] == 0x59950
  execute=image.function(symbol,C.c_uint32,C.c_uint32,*([C.c_void_p]*8))
  command=C.create_string_buffer(56)
  segment=C.create_string_buffer(24)
  heaps=C.create_string_buffer(0x60)
  slots=(C.c_void_p*3)(address(heaps),None,address(heaps))
  put(segment,0xC,3,'I')
  put(segment,0x10,address(slots))
  put(command,4,55,'I')
  assert execute(0x30001,None,segment,command,None,heaps,None,None,None)==10
  put(command,4,56,'I')
  for invalid in (1,3,0xffffffff):
   for field in (0x24,0x28):
    put(command,0x24,0,'I')
    put(command,0x28,2,'I')
    put(command,field,invalid,'I')
    assert execute(0x30001,None,segment,command,None,heaps,None,None,None)==9
  print('PASS native texture copy: length, source and destination reject before event handling')
 else:
  print('SKIP native texture-copy rejection execution: requires an x86_64 Python process')
