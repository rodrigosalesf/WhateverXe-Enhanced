#!/usr/bin/env python3
"""Replay physical selection, fuse qualification, reporting and native probe.

Resource expectations are explicit Gen12 capacity examples, including a retained
physical 80-EU/six-bank readout. EU and cache populations are independent. A
failed ownership/readout prerequisite must still prevent native entry.
"""
import re, subprocess, tempfile
from pathlib import Path

root=Path(__file__).resolve().parents[1]
source=(root/'WhateverXe/kern_xe.cpp').read_text()
selector=re.search(r'void XE::selectProfile\(.*?\n\}',source,re.S)[0]
qualification=source.split('            const bool readoutReady=')[1].split('                physicalGPU->setProperty("TGLGT2Qualified"',1)[0]
qualification='const bool readoutReady='+qualification+'}'
probe=re.search(r'IOService \*XE::wrapTGLAcceleratorProbe\(.*?\n\}',source,re.S)[0]
start=re.search(r'bool XE::wrapTGLAcceleratorStart\(.*?\n\}',source,re.S)[0]
aggregate=re.search(r'bool candidateReady = resourcesReady &&[^;]+;',source)[0]
aggregate=aggregate.replace('installTGLBlitCopy(patcher,index,address,size)','blitCopyReady').replace(
    'installTGLHeapDepthResolve(patcher,currentGraphics,index,address,size,heapRollbackFailed)',
    'heapDepthReady',
)
resources=re.search(r'const bool resourcesReady=.*?;',source,re.S)
# Explicit fixture prerequisites: a new production requirement must not become
# true just because its name appeared in the aggregate. These flags model the
# other installers; their producers are outside this resource/probe test.
prerequisites = """adlnObserved auxAlignOK blitInitOK blitCopyReady ccsPSReady ccsReady
completionCacheOK contextCacheOK copyOK cpsOK dmaWriteOK ffModeOK flushOK
ggttOK gucOK hangOK hizReady heapDepthReady hostOK iosCCSOK observed ok recoveryOK scratchOK
semaphoreTLBOK skuReady surfaceABIReady tglMMIOUCReady tlbPreparserOK urbReady videoRoutingReady""".split()
code=r'''
#include <cstdlib>
#include "kern_xelp_gt_resources.hpp"
#include "kern_alderlake_n.hpp"
#include "kern_xelp_platform.hpp"
#include "kern_xelp_os.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using SInt32=int;using mach_vm_address_t=uintptr_t;
struct OSObject {virtual ~OSObject()=default;void release(){};};
struct OSNumber:OSObject {static OSNumber *withNumber(unsigned long long,unsigned){return nullptr;}uint64_t unsigned64BitValue(){return 0;}uint32_t unsigned32BitValue(){return 0;}};
struct OSDictionary:OSObject {static OSDictionary *withDictionary(OSDictionary*){return nullptr;}OSObject *getObject(const char*){return nullptr;}bool setObject(const char*,OSObject*){return false;}};
struct OSSerializer:OSObject {template<class T>static OSSerializer *forTarget(void*,T){return nullptr;}};
// The native success path reads the donor's CCS byte at 0x1474.
struct IOService:OSObject {
 uint8_t storage[0x1500]{};
 bool vp9=false;
 OSObject *getProperty(const char *name){return vp9 && !std::strcmp(name,"IOGVAXDecode") ? this : nullptr;}
 bool setProperty(const char *name,const char *value){
  if(!std::strcmp(name,"IOGVAXDecode")){assert(!std::strcmp(value,"2"));vp9=true;}
  return true;
 }
 template<class...T>bool setProperty(T...){return true;}
 void removeProperty(const char *name){assert(!std::strcmp(name,"IOGVAXDecode"));vp9=false;}
};
struct IOPCIDevice:IOService {uint32_t subsystem=0x16161025;uint32_t configRead32(unsigned reg){return reg==0x2c ? subsystem : 0x9a498086;}struct Memory {size_t getLength(){return 0;}};Memory *getDeviceMemoryWithRegister(unsigned){return nullptr;}};
struct IORegistryEntry {static IORegistryEntry *getRegistryRoot(){static IORegistryEntry r;return &r;}
 template<class...T>void setProperty(T...){};};
#define OSDynamicCast(T,p) dynamic_cast<T*>(p)
#define FunctionCast(fn,p) reinterpret_cast<decltype(&fn)>(p)
#define SYSLOG(...) ((void)0)
bool selected=true;
bool xelpSelectedDevice(IOPCIDevice *p){return p && selected;}
bool xelpDisplay13RenderDevice(IOPCIDevice *p){return p && selected;}
enum class KernelVersion { Sequoia, Tahoe };
KernelVersion os=KernelVersion::Tahoe;
KernelVersion getKernelVersion(){return os;}
bool vp9OptIn=false;
bool checkKernelArgument(const char *name){return vp9OptIn && !std::strcmp(name,"-wex-acer-vp9");}
template<class...T>void tglObserveAccelerator(T...){}
const char *version="Darwin Kernel Version 25.6.73: arbitrary-metadata/RELEASE_X86_64";
int kextIntelTGL,kextIntelTGLFb;
bool adlnNativeRCSProfileRequested=false,display13TraceEnabled=false,display13Offline=false;
// Other branches compile against inert boundary stubs; this fixture tests
// the default resource admission path, not opt-in N97 or no-CCS startup.
template<class...T>void tglRecordStartOrder(T...){}
bool adlnNativeRCSProfileReady=false,tglAlderLakeNContextPublishEnabled=false,adlnQueueTraceEnabled=false;
int tglIRQLiveSerialize,tglSubmitCaptureSerialize,tglAlderLakeNContextPublishSerialize,tglFaultSerialize,adlnQueueTraceSerialize,tglExecutionSerialize,adlnQueueMemorySerialize;
uint64_t scratchSize=0xD240;uint64_t *tglBlitScratchSize=&scratchSize;
struct {IOService *startingOwner=nullptr,*owner=nullptr;bool captureStarted=false,startupDone=false;size_t barSize=0;uintptr_t startThread=0;}tglHost;
void *current_thread(){return nullptr;}
void tglHostPublish(){}
void tglHostClock(uint64_t *end){*end=0;}
void adlnRunKernelContextTrial(IOService*){}
bool startAlderLakeNParentBoundary(IOService*,IOService*){return false;}
unsigned nativeCalls=0,nativeStartCalls=0;
bool nativeStartResult=true,nativeSawVP9=false;IOService *nativeStartThat=nullptr,*nativeStartProvider=nullptr;
bool nativeStart(IOService *that,IOService *provider){++nativeStartCalls;nativeStartThat=that;nativeStartProvider=provider;nativeSawVP9=that->vp9;return nativeStartResult;}
IOService *nativeProbe(IOService *that,IOService*,SInt32*){++nativeCalls;return that;}
// These admission cases run without the optional startup capture. Any call
// into the ADL-P trials shows that admission crossed that boundary.
void tglBindADLPGTTrial(IOService *, IOPCIDevice *, bool) { std::abort(); }
void tglBindADLPFenceNotify(IOService *, IOPCIDevice *, bool) { std::abort(); }
void tglRetireADLPGTTrial(IOService *, bool) { std::abort(); }
struct XE {
 static XE *callbackXE;
 bool tglGT2Detected=false,tglGT2Ready=false,display12SmallGTDetected=false,display12SmallGTReady=false;
 bool mobilePrimaryVCS2=false;
 bool adlsDisplaySelected=false,adlsDisplayHooksReady=true,adlsBootConsumersFailed=false;
 bool adlnDetected=false,tglAcceleratorRequested=true,tglAcceleratorReady=false;
 XELP::GTResources tglGT2Resources,display12SmallGT;
 XELP::Profile xeProfile;
 bool tglRequested=false,tglInactivePorts=false,tglPG1Poll=false,tglClockOrderRequested=false;
 bool tglTrainingLeaseRequested=false,tglProgramEnabled=false,adlnRequested=false,adlnKernelReady=false;
 bool adlnNativeRequested=false,adlpDisplaySelected=false,adlpRenderRequested=false,display13FramebufferRequested=false;
 int *currentGraphics=nullptr,*currentFramebuffer=nullptr;
 struct {bool available=false;}modDVMTCalcFix;
 void selectProfile(const XELP::Profile&);
 OPERANDS
 uintptr_t orgTGLAcceleratorProbe=reinterpret_cast<uintptr_t>(&nativeProbe);
 void qualify(AlderLakeN::GTReadout gt,uint32_t edram){QUALIFICATION}
 void report(){RESOURCES AGGREGATE tglAcceleratorReady=candidateReady;}
 static IOService *wrapTGLAcceleratorProbe(IOService*,IOService*,SInt32*);
 bool adlnParentBoundaryReady=false,adlnNativeReady=false;
 IOService *tglAcceleratorOwner=nullptr;size_t tglAcceleratorBARSize=0;
 uintptr_t orgTGLAcceleratorStop = 0;
 uintptr_t orgTGLAcceleratorStart=reinterpret_cast<uintptr_t>(&nativeStart);
 static bool wrapTGLAcceleratorStart(IOService*,IOService*);
};
XE *XE::callbackXE;
SELECTOR
PROBE
START_WRAPPER
struct Capacity {bool small;uint32_t fuses[5];unsigned dss,eus,banks;bool vcs2;};
// The cache-disable mask is not derived from the EU count. Keep both TGL
// 80-EU layouts, and independent donor-supported capacities as separate input.
const Capacity inputs[]={
 {false,{1,0x1f,0,0x88,0xe00fa},5,80,6},
 {false,{1,0x1f,0,0,0xe00fa},5,80,8},
 {false,{1,0x07,0,0xc0,0xe00fe},3,48,6},
 {false,{1,0x07,0,0xc0,0xe00fb},3,48,6,true},
 {false,{1,0x3f,0,0,0xe00fa},6,96,8},
 {false,{1,0x3f,0xc0,0xf0,0xe00fa},6,72,4},
 {true,{1,0x03,0,0xf0,0xe00fa},2,32,4},
 {true,{1,0x03,0xc0,0xf0,0xe00fe},2,24,4},
 {true,{1,0x01,0,0xf0,0xe00fa},1,16,4}
};
int main(){IOPCIDevice pci;IOService accelerator;SInt32 score=0;
 for(const auto &input:inputs)for(unsigned failure=0;failure<12;++failure){
  XE xe;XE::callbackXE=&xe;
  xe.selectProfile(XELP::identify(((input.small?0x9a60U:0x9a49U)<<16)|0x8086,1));
  assert(xe.tglGT2Detected==!input.small && xe.display12SmallGTDetected==input.small);
  AlderLakeN::GTReadout gt;
  gt.requestedMask=gt.releasedMask=3;memcpy(gt.fuses,input.fuses,sizeof(gt.fuses));
  if(failure==4)gt.fuses[0]=UINT32_MAX;
  gt.status=!input.small && XELP::decodeMobileGT(gt.fuses,gt.resources) ?
     AlderLakeN::GTStatus::Complete : AlderLakeN::GTStatus::ProfileMismatch;
  if(failure==1)gt.status=AlderLakeN::GTStatus::AckTimeout;
  if(failure==2)gt.releasedMask=1;
  if(failure==3)gt.releaseFailedMask=2;
  xe.qualify(gt,failure==5?1U:0U);
  const bool capacityReady=failure==0 || failure>=6;
  const auto &capacity=input.small?xe.display12SmallGT:xe.tglGT2Resources;
  assert((input.small?xe.display12SmallGTReady:xe.tglGT2Ready)==capacityReady);
  assert(xe.mobilePrimaryVCS2==(capacityReady && input.vcs2));
  if(capacityReady)assert(capacity.dss==input.dss && capacity.eus==input.eus &&
     capacity.nativeSubslices==2*input.dss && capacity.l3Banks==input.banks && capacity.urbKiB==64*input.banks);
  if(failure==6)xe.surfaceABIReady=false;
  if(failure==8)xe.videoRoutingReady=false;
  if(failure==9)xe.heapDepthReady=false;
  if(failure==10)xe.blitCopyReady=false;
  if(failure==11)xe.ggttOK=false;
  selected=failure!=7;nativeCalls=0;xe.report();
  // Admission reporting must include pre-probe resource rejection. This
  // caught the misleading Ready=true report independently of decoder tests.
  assert(xe.tglAcceleratorReady==(capacityReady && failure!=6 && failure!=8 && failure!=9 && failure!=10 && failure!=11));
  const auto result=XE::wrapTGLAcceleratorProbe(&accelerator,&pci,&score);
  assert((result==&accelerator)==(failure==0));
  assert(nativeCalls==(failure==0?1U:0U));
  nativeStartCalls=0;nativeStartThat=nativeStartProvider=nullptr;nativeStartResult=true;
  const bool startExpected=capacityReady && failure!=6 && failure!=8 && failure!=9 && failure!=10 && failure!=11;
  assert(XE::wrapTGLAcceleratorStart(&accelerator,&pci)==startExpected);
  assert(nativeStartCalls==unsigned(startExpected));
  assert(nativeStartThat==(startExpected?&accelerator:nullptr));
  assert(nativeStartProvider==(startExpected?&pci:nullptr));
  if(startExpected){
   nativeStartResult=false;nativeStartCalls=0;
   assert(!XE::wrapTGLAcceleratorStart(&accelerator,&pci));
   assert(nativeStartCalls==1);
  }
 }
 // The independent observations are the native start's view of the
 // property and whether it survives a failed start.
 XE xe;XE::callbackXE=&xe;xe.tglAcceleratorReady=true;
 for(unsigned test=0;test<7;++test){
  xe.xeProfile=XELP::identify(test==3 ? 0x9a498086 : 0x46a38086,1);
  vp9OptIn=test!=1;
  os=test==2 ? KernelVersion::Sequoia : KernelVersion::Tahoe;
  pci.subsystem=test==4 ? 0x16151025 : 0x16161025;
  nativeStartResult=test<5;
  accelerator.vp9=test==6;
  assert(XE::wrapTGLAcceleratorStart(&accelerator,&pci)==nativeStartResult);
  assert(nativeSawVP9==(test==0 || test==5 || test==6));
  assert(accelerator.vp9==(test==0 || test==6));
 }
 puts("PASS independent capacities reach native probe; failed ownership/readout is rejected and reported");
}
'''
for key,value in {'SELECTOR':selector,'OPERANDS':'\n'.join('bool '+x+'=true;' for x in prerequisites),
                  'QUALIFICATION':qualification,'RESOURCES':resources[0] if resources else '',
                  'AGGREGATE':aggregate,'START_WRAPPER':start,'PROBE':probe}.items():
    code=code.replace(key,value)
with tempfile.TemporaryDirectory(prefix='wex-accelerator-resources-') as t:
    p=Path(t);(p/'test.cpp').write_text(code)
    subprocess.run(['clang++','-std=c++17','-fsanitize=address,undefined','-I'+str(root/'WhateverXe'),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)
    guard = 'if (!callbackXE->tglAcceleratorReady) return false;'
    for label, before, after, marker in (
        ('missing native start admission guard', guard, 'if (false) return false;',
         'XE::wrapTGLAcceleratorStart'),
        ('missing GGTT prerequisite', ' && ggttOK &&', ' && true &&',
         'xe.tglAcceleratorReady'),
    ):
        if code.count(before) != 1:
            raise SystemExit(f'Missing or ambiguous mutation site for {label}')
        (p/'test.cpp').write_text(code.replace(before, after, 1))
        subprocess.run(['clang++','-std=c++17','-fsanitize=address,undefined','-I'+str(root/'WhateverXe'),str(p/'test.cpp'),'-o',str(p/'mutant')],check=True)
        mutant = subprocess.run([str(p/'mutant')],capture_output=True,text=True,check=False)
        if mutant.returncode == 0 or marker not in mutant.stderr:
            raise SystemExit(f'Admission negative control was not detected for {label}')
        print('DETECTED', label)
