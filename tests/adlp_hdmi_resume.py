#!/usr/bin/env python3
"""Exercise production resume workers with modeled IOKit, owner and thread call.
Native requestProbe, scheduling, physical HPD and kernel ABI remain hardware/SDK boundaries.
"""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "WhateverXe/kern_display13_framebuffer_power.inc").read_text()
functions = "\n".join(
    re.search(r"void XE::" + n + r"\([^;{]*\{.*?\n\}", source, re.S)[0]
    for n in ("armADLPHDMIResume", "scheduleADLPHDMIResume", "runADLPHDMIResume")
)
context = re.search(r"struct ADLPHDMIResumeWork \{.*?\n\};", source, re.S)[0]
code = r'''
#include "kern_adlp_hdmi_resume.hpp"
#include <cassert>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
using IOLock=int;
static unsigned held=0, allocations=0, requests=0, frees=0;
static bool failAlloc=false,failCall=false,optin=true,hdmiAudioTestTarget=true;
constexpr uint32_t kIOReturnNotReady=1,kIOFBUserRequestProbe=1,NSEC_PER_MSEC=1000000;
void IOLockLock(IOLock*){assert(!held);++held;}
void IOLockUnlock(IOLock*){assert(held==1);--held;}
bool checkKernelArgument(const char *arg){assert(!strcmp(arg,"-wex-adlp-hdmi-resume"));return optin;}
struct IOService {
 uint32_t state=2,index=1;unsigned refs=1;bool owned=true;
 void retain(){++refs;} void release(){assert(refs>1);--refs;}
 uint32_t requestProbe(unsigned opt){assert(!held && opt==1);++requests;return 0;}
};
namespace Display13FBMemory {
 template<class T>T field(IOService *fb,unsigned offset){assert(offset==0x4284 || offset==0x1DC);return offset==0x4284?fb->state:fb->index;}
 template<class P>unsigned boundPipe(P &p,IOService *fb){return p[1].fb==fb ? 1 : 3;}
}
namespace TGLFBBinding {enum class Status{Unknown,Complete};}
struct Display13OutputWiring {
 static constexpr unsigned Ports=9; enum class Transport{None,TMDS,EDP};
 Transport kind=Transport::TMDS;
 Transport transport(unsigned ddi)const{return ddi==1?kind:Transport::None;}
};
struct Pipe {IOService *fb=nullptr;struct {struct {TGLFBBinding::Status status=TGLFBBinding::Status::Complete;unsigned ddi=1;}binding;}powerPath;};
struct Power {
 IOLock *lock=nullptr;IOService *controller=nullptr;
 bool engineEnabled=true,restorePending=false,clockStopped=false,clockFaulted=false,memoryFaulted=false;
 struct {bool begun=true;struct {bool suspended=false,faulted=false;}state;}bridge;
 Pipe pipe[3];uint32_t restoreEpoch=0;ADLPHDMIResume::Epoch hdmiResume;
}display13FBPower;
struct Call {void(*fn)(void*,void*);void *ctx;};
using thread_call_t=Call*;
static Call *pending=nullptr;
void *IOMalloc(size_t n){assert(!held);if(failAlloc)return nullptr;++allocations;return malloc(n);}
void IOFree(void *p,size_t){assert(p);--allocations;free(p);}
thread_call_t thread_call_allocate(void(*fn)(void*,void*),void *ctx){assert(!held);return failCall?nullptr:new Call{fn,ctx};}
bool thread_call_free(thread_call_t c){assert(c);delete c;++frees;return true;}
void clock_interval_to_deadline(uint32_t n,uint32_t scale,uint64_t *out){assert(n==750 && scale==NSEC_PER_MSEC);*out=n;}
void thread_call_enter_delayed(Call *c,uint64_t d){assert(!held && !pending && d==750);pending=c;}
void run(){assert(pending);auto c=pending;pending=nullptr;auto fn=c->fn;auto ctx=c->ctx;fn(ctx,nullptr);}
struct IORegistryEntry {
 static IORegistryEntry *getRegistryRoot(){static IORegistryEntry r;return &r;}
 void setProperty(const char *name,const void *,size_t bytes){assert(!held && !strcmp(name,"WEXADLPHDMIResume") && bytes==16);}
};
struct XE {
 IOService *adlnTopologyController=nullptr;Display13OutputWiring adlnOutputWiring;
 bool ownedDisplay13Framebuffer(IOService *fb)const{return fb && fb->owned && fb->index<3;}
 void armADLPHDMIResume(IOService *);
 void scheduleADLPHDMIResume(IOService *);
 static void runADLPHDMIResume(void *,void *);
};XE *callbackXE;
CONTEXT
FUNCTIONS
struct Fixture {
 IOLock lock=0;IOService ctl,fb;XE xe;
 Fixture(){assert(!pending&&!allocations&&!held);display13FBPower=Power{};callbackXE=&xe;
  xe.adlnTopologyController=&ctl;display13FBPower.controller=&ctl;
  display13FBPower.lock=&lock;display13FBPower.pipe[1].fb=&fb;
  optin=hdmiAudioTestTarget=true;failAlloc=failCall=false;requests=frees=0;}
 void arm(){xe.armADLPHDMIResume(&fb);}
 void wake(){++display13FBPower.restoreEpoch;xe.scheduleADLPHDMIResume(&fb);}
 ~Fixture(){assert(!pending&&!allocations&&!held&&fb.refs==1);}
};
int main(){
 {Fixture f; f.xe.scheduleADLPHDMIResume(&f.fb);assert(!pending); // boot
  f.arm();f.xe.scheduleADLPHDMIResume(&f.fb);assert(!pending); // same epoch
  f.wake();assert(pending&&f.fb.refs==2);f.xe.scheduleADLPHDMIResume(&f.fb);
  run();assert(requests==1&&frees==1);f.xe.scheduleADLPHDMIResume(&f.fb);assert(!pending);
  f.arm();f.wake();run();assert(requests==2&&frees==2);}
 {Fixture f;optin=false;f.arm();f.wake();assert(!pending);}
 {Fixture f;hdmiAudioTestTarget=false;f.arm();f.wake();assert(!pending);}
 {Fixture f;f.xe.adlnOutputWiring.kind=Display13OutputWiring::Transport::EDP;f.arm();f.wake();assert(!pending);}
 {Fixture f;f.fb.owned=false;f.arm();f.wake();assert(!pending);}
 {Fixture f;display13FBPower.pipe[1].powerPath.binding.status=TGLFBBinding::Status::Unknown;f.arm();f.wake();assert(!pending);}
 {Fixture f;f.arm();display13FBPower.restorePending=true;f.wake();assert(!pending);
  display13FBPower.restorePending=false;f.xe.scheduleADLPHDMIResume(&f.fb);assert(pending);run();assert(requests==1);}
 {Fixture f;f.arm();f.wake();++display13FBPower.restoreEpoch;run();assert(!requests&&frees==1);}
 {Fixture f;f.arm();f.wake();display13FBPower.bridge.state.suspended=true;run();assert(!requests);}
 {Fixture f;f.arm();f.wake();f.fb.owned=false;run();assert(!requests);}
 {Fixture f;f.arm();f.wake();f.arm();run();assert(!requests); // next sleep starts before old worker
  f.wake();assert(pending);run();assert(requests==1);}
 {Fixture f;f.arm();display13FBPower.pipe[1].powerPath.binding.status=TGLFBBinding::Status::Unknown;
  f.arm();f.wake();assert(!pending);}
 {Fixture f;f.arm();failAlloc=true;f.wake();assert(!pending);failAlloc=false;failCall=true;
  f.xe.scheduleADLPHDMIResume(&f.fb);assert(!pending&&!allocations);failCall=false;
  f.xe.scheduleADLPHDMIResume(&f.fb);assert(pending);run();assert(requests==1);}
 assert(ADLPHDMIResume::pinPublication(0x800,2,true));
 assert(!ADLPHDMIResume::pinPublication(2,2,true));assert(!ADLPHDMIResume::pinPublication(0x800,0,true));
 assert(!ADLPHDMIResume::pinPublication(0x800,2,false));
 puts("PASS ADLP HDMI: native request admission, one per epoch, stale/foreign/panel/disabled refusal, retry before allocation, balanced refs");
}
'''.replace("CONTEXT", context).replace("FUNCTIONS", functions)
compiler = os.environ.get("CXX") or shutil.which("clang++") or shutil.which("g++")
if not compiler:
    raise SystemExit("C++ compiler unavailable")
with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp)
    (p / "fixture.cpp").write_text(code)
    subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=undefined", "-I" + str(root / "WhateverXe"),
                    str(p / "fixture.cpp"), "-o", str(p / "fixture")], check=True)
    subprocess.run([str(p / "fixture")], check=True)

# Exercise the real property producer wrapper and real pin correction against
# the observed HDMI tuple. Hardware MMIO and registry are explicitly modeled.
audio_source = (root / "WhateverXe/kern_xe.cpp").read_text()
audio_functions = "\n".join(
    re.search(pattern + r"\([^;{]*\{.*?\n\}", audio_source, re.S)[0]
    for pattern in ("static void hdaFixAudioCodecInfo", "static void refreshADLPHDMIPin",
                    "uint64_t wrapD13AudProps")
)
audio_fixture = r'''
#include "kern_adlp_hdmi_resume.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>
struct OSObject {virtual ~OSObject()=default;};
struct OSData:OSObject {
 uint8_t data[4]{}; unsigned getLength(){return 4;}const void *getBytesNoCopy(){return data;}
 void set(uint32_t v){memcpy(data,&v,4);}
};
#define OSDynamicCast(T,p) dynamic_cast<T*>(p)
struct IOService:OSObject {
 OSData connector,aci,pipe;IOService *provider=nullptr;unsigned writes=0;
 OSObject *getProperty(const char *name){
  if(!strcmp(name,"connector-type"))return &connector;
  if(!strcmp(name,"audio-codec-info"))return &aci;
  if(!strcmp(name,"AAPL,DisplayPipe"))return &pipe;
  return nullptr;
 }
 IOService *getProvider(){return provider;}
 bool setProperty(const char *name,const void *data,unsigned n){
  assert(!strcmp(name,"audio-codec-info")&&n==4);memcpy(aci.data,data,n);++writes;return true;
 }
};
constexpr unsigned kIOMapInhibitCache=0;
struct Map {
 std::vector<uint32_t> words=std::vector<uint32_t>(0x70000/4);
 uintptr_t getVirtualAddress(){return reinterpret_cast<uintptr_t>(words.data());}
 unsigned getLength(){return words.size()*4;}void release(){}
};
struct IOPCIDevice:IOService {
 uint32_t id=0x46A38086,board=0x16161025;uint16_t command=2;
 Map map;
 uint32_t configRead32(unsigned reg){return reg==0?id:board;}
 uint16_t configRead16(unsigned reg){assert(reg==4);return command;}
 Map *mapDeviceMemoryWithRegister(unsigned bar,unsigned){assert(bar==0x10);return &map;}
};
struct IORegistryEntry {
 static IORegistryEntry *getRegistryRoot(){static IORegistryEntry r;return &r;}
 void setProperty(const char *,const void *,unsigned){}
};
#define FunctionCast(f,p) reinterpret_cast<decltype(&f)>(p)
static bool hdmiAudioTestTarget=true,optin=true;
static uint32_t hdaAllPins[6]={0,1},hdaPinFix[7]={};
static uint32_t d13AudPropsCalls=0;
static uintptr_t orgD13AudProps;
bool checkKernelArgument(const char *arg){assert(!strcmp(arg,"-wex-adlp-hdmi-resume"));return optin;}
uint64_t nativeProps(void *target){
 auto fb=static_cast<IOService *>(target);
 // Native producer recreates the observed wrong pin after every modeset.
 fb->aci.set(0x00040102U);return 17;
}
FUNCTIONS
struct Fixture {
 IOService fb;IOPCIDevice pci;
 Fixture(){fb.provider=&pci;fb.connector.set(0x800);fb.pipe.set(1);fb.aci.set(0x00060102);
  pci.map.words[0x61400/4]=0x90030000; // observed DDI B selected, enabled
  orgD13AudProps=reinterpret_cast<uintptr_t>(nativeProps);optin=hdmiAudioTestTarget=true;hdaAllPins[1]=1;}
};
int main(){
 {Fixture f;assert(wrapD13AudProps(&f.fb)==17);assert(f.fb.aci.data[2]==6&&f.fb.writes==1);}
 {Fixture f;f.pci.map.words[0x61400/4]=0;wrapD13AudProps(&f.fb);assert(f.fb.aci.data[2]==4&&!f.fb.writes);
  f.pci.map.words[0x61400/4]=0x90030000;wrapD13AudProps(&f.fb);assert(f.fb.aci.data[2]==6&&f.fb.writes==1);}
 {Fixture f;f.fb.connector.set(2);wrapD13AudProps(&f.fb);assert(!f.fb.writes);}
 {Fixture f;f.pci.board=0x1111;wrapD13AudProps(&f.fb);assert(!f.fb.writes);}
 {Fixture f;optin=false;wrapD13AudProps(&f.fb);assert(!f.fb.writes);}
 {Fixture f;f.pci.command=0;wrapD13AudProps(&f.fb);assert(!f.fb.writes);}
 {Fixture f;hdaAllPins[1]=0;wrapD13AudProps(&f.fb);assert(!f.fb.writes);}
 puts("PASS native property producer: observed pin 04 -> physical 06, invalid DDI deferred, no panel/foreign/disabled writes");
}
'''.replace("FUNCTIONS", audio_functions)
with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp)
    (p / "fixture.cpp").write_text(audio_fixture)
    subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=undefined", "-I" + str(root / "WhateverXe"),
                    str(p / "fixture.cpp"), "-o", str(p / "fixture")], check=True)
    subprocess.run([str(p / "fixture")], check=True)
