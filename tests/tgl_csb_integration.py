#!/usr/bin/env python3
"""Host replay of the actual native CSB admission guard and schema contract."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from gpu_telemetry_probe import CSB_ERRORS
from host_replay_coverage import record_fixture

source = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
header = (ROOT / "WhateverXe/kern_tgl_csb.hpp").read_text()
start = source.index("void XE::wrapTGLCSBProcess(")
end = source.index("namespace {", start)
wrapper = source[start:end]
admit_start = wrapper.index(" auto admit=")
consume_start = wrapper.index(" auto consume=")
admission = wrapper[admit_start:consume_start]
readiness = admission[admission.index("  bool admitted="):admission.index("  // The existing donor two-item")]
assert "engine.hardwareReady && handler<4" in readiness
construct = source[source.index("bool XE::wrapTGLCSBInit("):source.index("void XE::wrapTGLCSBWake(")]
assert "e.previousAcceptedRaw=TGLCSB::Sentinel;e.modeAtInit=UINT32_MAX;" in construct
guard_start = admission.index("  if (admitted && handler==2)")
guard_end = admission.index("  tglCSBRecordAdmission(", guard_start)
guard = admission[guard_start:guard_end]
assert "TGLCSB::drain(engine.state,io,admit,consume)" in wrapper
# Enforce the actual kernel wiring, not just an independent mock.
reset_start = source.index("void tglCSBInitialize(")
reset_end = source.index("bool tglCSBModeSerialize(", reset_start)
reset = source[reset_start:reset_end]
assert reset.index("if (!TGLCSB::initialize(engine.state,io))") < reset.index("engine.streamer=streamer")
assert "PANIC(" in reset
assert wrapper.index(" auto admit=") < wrapper.index(" auto consume=")
expected = ("None", "NotInitialized", "InvalidPointer", "Unavailable",
            "Rejected", "ConflictingSample", "ReentrantDrain", "ResetDuringDrain")
enum = re.search(r"enum class Error\s*:\s*uint8_t\s*\{([^}]+)\}", header)
assert enum
assert tuple(word.strip() for word in enum[1].split(",")) == expected
assert len(CSB_ERRORS) == len(expected)
submit_start = source.index("void XE::wrapTGLHostSubmit(")
submit = source[submit_start:source.index("\n}", submit_start)]
assert submit.index("TGLCSB::submissionAllowed(e.state)") < submit.index("if (!e.hardwareReady) tglCSBInitialize")
assert submit.index("TGLCSB::postingReadEligible(") < submit.index("tglCSBForceWake[0](renderWakeOwner,true,1)")
post = submit.index("TGLCSB::postingRead(qualified,")
assert submit.index("tglCSBForceWake[0](renderWakeOwner,true,1)") < post
assert post < submit.index("FunctionCast(wrapTGLHostSubmit,callbackXE->orgTGLHostSubmit)")
assert "csbPostingGeneration==e.resets" in submit
assert "csbPostingRegister==reinterpret_cast<volatile uint32_t *>(base+0x23a0)" in submit
assert "base+0xd84" in submit[post:]
assert "TGLCSB::postingReadEligible(tglE6CSBPostingTrial,true,0,0x23a0,e.state,e.hardwareReady)" in submit
assert "io.owner==tglHost.owner,io.engine,io.pointerReg,e.state,e.hardwareReady" in submit
capture = submit.index("submitGeneration=e.resets;")
ownership_guard_offset = submit.index("auto requireSubmitOwnership=")
native = submit.index("FunctionCast(wrapTGLHostSubmit,callbackXE->orgTGLHostSubmit)")
assert capture < ownership_guard_offset < submit.index("tglCSBForceWake[0](renderWakeOwner,true,1)")
assert submit.index("requireSubmitOwnership();", ownership_guard_offset) < submit.index("if(tglSameTailRestoreEnabled")
assert post < submit.rindex("requireSubmitOwnership();") < native
assert "TGLCSB::submissionStillOwned(" in submit
finish_trace = submit.index("if(queueTraceMask)adlnQueueTraceSubmitFinish(queueTraceMask,renderWakeOwner);")
assert native < finish_trace < submit.index("if(executionSlot!=UINT32_MAX)", native)

def native_function(signature):
    start = source.index(signature)
    return source[start:source.index("\n}", start)+2]

regs_start = source.index("static const uint32_t tglExecutionRegs[]")
execution_regs = source[regs_start:source.index(";", regs_start)+1]
observations = "\n".join(native_function(signature) for signature in (
    "static void tglExecutionSample(", "static void tglFaultSample("))

# The admission C++ fragment and ownership check offset are distinct.
# Do not pass a source offset to the C++ fixture substitution.
assert isinstance(guard, str) and guard.strip().startswith("if (admitted && handler==2)")
fixture = r'''
#include "kern_tgl_csb.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
using namespace TGLCSB;
struct IO {
 alignas(8) uint8_t bytes[128]{};
 uint8_t *streamer=bytes;
 uint64_t slots[12]{};
 uint32_t tail=0,writes=0;
 uint32_t readTail(){return tail;}
 void readFence(){}
 uint64_t readEntry(uint32_t i){return slots[i];}
 uint64_t nowNs(){return 0;}
 void delayUs(unsigned){}
 uint64_t readMMIO64(uint32_t){return Sentinel;}
 void writeEntry(uint32_t i,uint64_t v){slots[i]=v;++writes;}
};
bool hardwareAdmit(bool initialized,unsigned handler,const Event &event,uint32_t ownerFlags) {
 struct {bool hardwareReady;} engine{initialized};
 alignas(8) uint8_t owner[0x1194]{};
 *reinterpret_cast<uint32_t *>(owner+0x1190)=ownerFlags;
 struct {uint8_t *owner;} io{owner};
// NATIVE_READINESS
 return admitted;
}
bool ready(IO &io,bool admitted,unsigned handler) {
// NATIVE_GUARD
 return admitted;
}
// Exercise the actual execution/fault collectors using a CPU-only BAR fixture.
// The simulated competing claim happens after the new early load but before CAS.
template<class T, size_t N> constexpr size_t arrsize(const T (&)[N]) {return N;}
static uint8_t owned[0x1194]{};
static uint32_t mmio[0x130048/4]{};
static struct {uint8_t *owner=owned;} tglHost;
static struct {uint64_t q[64];uint32_t ready;} tglExecution[10];
static struct {uint64_t q[24];uint32_t ready;} tglFault[5];
// NATIVE_OBSERVATION_REGISTERS
static uint64_t tglExecutionStart=123;
static bool adlnKernelContextEntered=false,barAvailable=true;
static unsigned barReads,clocks;
static uint32_t *competingClaim=nullptr;
static volatile uint8_t *tglHostBase() {
 ++barReads;
 if(competingClaim)__atomic_store_n(competingClaim,2U,__ATOMIC_RELEASE);
 return barAvailable?reinterpret_cast<volatile uint8_t *>(mmio):nullptr;
}
static void tglHostClock(uint64_t *q) {*q=++clocks;}
static void *current_thread() {return owned;}
static bool checkKernelArgument(const char *) {return false;}
// NATIVE_OBSERVATIONS
static void checkObservationFastPaths() {
 for(unsigned kind:{0U,1U}) {
  auto run=[&](unsigned slot=0,uint8_t *owner=owned,unsigned client=1) {
   if(kind==0)tglExecutionSample(slot,owner,1,client,456,7,789);
   else tglFaultSample(slot,owner,client);
  };
  auto &ready=kind==0?tglExecution[0].ready:tglFault[0].ready;
  auto q=kind==0?tglExecution[0].q:tglFault[0].q;
  const auto ackRegister=(kind==0?0xD84U:0x130044U)/4;
  for(uint32_t state:{1U,2U}) {
   __atomic_store_n(&ready,state,__ATOMIC_RELAXED);
   q[0]=0xA5;mmio[ackRegister]=2;barReads=clocks=0;
   run();assert(barReads==0 && clocks==0 && ready==state && q[0]==0xA5);
  }
  ready=0;barReads=clocks=0;mmio[ackRegister]=0;
  run();assert(barReads==1 && clocks==0 && ready==0 && q[0]==0xA5);
  barReads=clocks=0;barAvailable=false;
  run();assert(barReads==1 && clocks==0 && ready==0 && q[0]==0xA5);
  barAvailable=true;mmio[ackRegister]=2;barReads=clocks=0;
  competingClaim=&ready;run();competingClaim=nullptr;
  assert(barReads==1 && clocks==0 && ready==2 && q[0]==0xA5);
  ready=0;barReads=clocks=0;
  run();assert(barReads==1 && clocks==2 && ready==1 && q[0]==(kind==0?6U:3U));
  assert(q[kind==0?9:4]==2);
  run();assert(barReads==1 && clocks==2 && ready==1);
  ready=0;barReads=clocks=0;
  run(10);run(0,owned,16);run(0,nullptr);owned[0x1191]=0x10;run();owned[0x1191]=0;
  if(kind==0)tglExecutionSample(0,owned,0,1,456,7,789);
  assert(barReads==0 && clocks==0 && ready==0);
 }
}
int main(){
 checkObservationFastPaths();
 for(bool initialized:{false,true})for(unsigned handler=0;handler<=4;++handler)
 for(uint32_t flags:{0U,0x8000U,0x10000U,0x18000U}) {
  const auto ordinary=classify(0x03FF800000008001ULL);
  const auto wait=classify(0x0003000403FF8004ULL);
  assert(hardwareAdmit(initialized,handler,ordinary,flags)==(initialized && handler<4));
  assert(hardwareAdmit(initialized,handler,wait,flags)==(initialized && handler<4 && !flags));
 }
 for(unsigned bank: {0U,1U,2U,UINT32_MAX}) {
  for(bool valid: {false,true}) {
   IO io;State state;state.error=Error::None;
   uint64_t raw=0x0000800000010000ULL;
   io.slots[0]=raw;io.slots[1]=42;
   *reinterpret_cast<uint32_t *>(io.streamer+0x50)=bank;
   if(bank<=1) *reinterpret_cast<void **>(io.streamer+0x38+bank*16)=valid?static_cast<void *>(&io):nullptr;
   unsigned dispatched=0;
   auto admit=[&](const Sample &s){
    assert(s.raw==raw && handlerFor(classify(s.raw))==Handler::ElementSwitch);
    return ready(io,true,2);
   };
   auto consume=[&](const Sample &){++dispatched;return true;};
   const bool expected=bank<=1 && valid;
   assert(drain(state,io,admit,consume)==(expected?Error::None:Error::Rejected));
   assert(dispatched==unsigned(expected) && io.writes==unsigned(expected));
   assert(state.head==(expected?0U:ResetIndex));
   assert(io.slots[0]==(expected?Sentinel:raw) && io.slots[1]==42);
   assert(!ready(io,false,2));
   assert(ready(io,true,0));
  }
 }
}
'''.replace("#include <cstring>", "#include <cstring>\n#include <initializer_list>").replace("// NATIVE_GUARD", guard).replace("// NATIVE_READINESS", readiness)
fixture = fixture.replace("// NATIVE_OBSERVATION_REGISTERS", execution_regs)
fixture = fixture.replace("// NATIVE_OBSERVATIONS", observations)
with tempfile.TemporaryDirectory(prefix="wex-csb-integrated-") as directory:
    out = Path(directory)
    cpp, exe = out / "test.cpp", out / "test"
    cpp.write_text(fixture)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-g", "-fsanitize=address,undefined",
                    "-I" + str(ROOT / "WhateverXe"), str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    record_fixture(ROOT, "admission", fixture, source, [readiness, guard, execution_regs, native_function("static void tglExecutionSample("), native_function("static void tglFaultSample(")])
print("PASS native CSB admission, error schema and one-shot observation fast paths (host-only)")

# History ordinals must not wrap at the legacy 32-bit property boundary.
# Exercise the actual field declaration and both reservation expressions.
counter = re.search(r"volatile uint64_t csbs \{\};", source)
assert counter, "CSB history ordinal must retain 64-bit precision"
clamp = native_function("uint32_t tglHostCSBCount32(")
assert wrapper.count("__sync_fetch_and_add(&tglHost.csbs,1)") == 1
legacy = native_function("void XE::wrapTGLHostCSB(")
assert "uint64_t n=arrsize(tglHost.csb)" in legacy
assert "__sync_fetch_and_add(&tglHost.csbs,1)" in legacy
assert 'setProperty("TGLHostCSBCount",tglHostCSBCount32(),32)' in source
history_fixture = r'''
#include <stdint.h>
#include <cassert>
struct { COUNTER } tglHost;
CLAMP
int main() {
 tglHost.csbs=UINT32_MAX-1ULL;
 assert(__sync_fetch_and_add(&tglHost.csbs,1)==UINT32_MAX-1ULL);
 assert(tglHostCSBCount32()==UINT32_MAX);
 assert(__sync_fetch_and_add(&tglHost.csbs,1)==UINT32_MAX);
 assert(__sync_fetch_and_add(&tglHost.csbs,1)==UINT32_MAX+1ULL);
 assert(tglHostCSBCount32()==UINT32_MAX);
 assert(tglHost.csbs==UINT32_MAX+2ULL);
}
'''.replace("COUNTER", counter[0]).replace("CLAMP", clamp)
with tempfile.TemporaryDirectory(prefix="wex-csb-ordinal-") as directory:
    out = Path(directory)
    cpp, exe = out / "test.cpp", out / "test"
    cpp.write_text(history_fixture)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
                    str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    record_fixture(ROOT, "ordinal", history_fixture, source, [clamp])
print("PASS CSB history ordinal survives 32-bit boundary; legacy count saturates")

# A live writer can advance the counter between the comparison and a second
# volatile read. Every reverse scan must use a single bounded snapshot.
assert not re.search(
    r"tglHost\.(submits|loads)<arrsize\(tglHost\.(submit|load)\) \? "
    r"tglHost\.\1 : arrsize\(tglHost\.\2\)", source)
bound = native_function("uint32_t tglHostHistoryLimit(")
assert source.count("tglHostHistoryLimit(tglHost.submits,arrsize(tglHost.submit))") == 3
assert source.count("tglHostHistoryLimit(tglHost.loads,arrsize(tglHost.load))") == 2
bound_fixture = r'''
#include <stdint.h>
#include <cassert>
#include <thread>
BOUND
int main() {
 volatile uint32_t counter=0;
 assert(tglHostHistoryLimit(counter,128)==0);
 counter=127;
 assert(tglHostHistoryLimit(counter,128)==127);
 counter=128;
 assert(tglHostHistoryLimit(counter,128)==128);
 counter=UINT32_MAX;
 assert(tglHostHistoryLimit(counter,128)==128);
 assert(tglHostHistoryLimit(counter,0)==0);
 __atomic_store_n(&counter,0,__ATOMIC_RELAXED);
 std::thread writer([&] {
  for(unsigned i=0;i<100000;++i)
   __atomic_fetch_add(&counter,1,__ATOMIC_RELAXED);
 });
 for(unsigned i=0;i<100000;++i)
  assert(tglHostHistoryLimit(counter,128)<=128);
 writer.join();
 assert(tglHostHistoryLimit(counter,128)==128);
}
'''.replace("BOUND", bound)
with tempfile.TemporaryDirectory(prefix="wex-host-history-bound-") as directory:
    out = Path(directory)
    cpp, exe = out / "test.cpp", out / "test"
    cpp.write_text(bound_fixture)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
                    "-pthread", str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    record_fixture(ROOT, "bound", bound_fixture, source, [bound])
print("PASS history scans use one atomic, capacity-limited snapshot")

# Behavioral replay: execute the real legacy wrapper and admitted CSB consume
# lambda. Only the hardware/native callback boundary is replaced by CPU stubs.
# The previous declaration/call-count checks are structural lint.
consume = wrapper[consume_start:wrapper.index(" const auto initialHead=", consume_start)]
record_start = source.index("struct TGLHostRecord {")
record_type = source[record_start:source.index("\n", record_start)]
dispatch_fixture = r'''
#include "kern_tgl_csb.hpp"
#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <cstring>
template<class T, size_t N> constexpr size_t arrsize(const T (&)[N]) {return N;}
RECORD
static struct {void *owner; COUNTER TGLHostRecord csb[1024];} tglHost;
static unsigned calls;
static void tglHostClock(uint64_t *q){*q=123;}
static void *current_thread(){return tglHost.owner;}
static void tglHostBanks(uint8_t *,uint64_t *q){for(unsigned i=0;i<12;++i)q[i]=i;}
static void tglHostCSBFatal(const char *,const uint32_t *,void *,unsigned){std::abort();}
static void nativeHandler(void *,const TGLCSB::LegacyEntry *){++calls;}
static void (*tglCSBMethods[4])(void *,const TGLCSB::LegacyEntry *)={nativeHandler,nativeHandler,nativeHandler,nativeHandler};
static void nativeLegacy(void *,uint32_t *entry,uint32_t *index){++calls;entry[0]=17;entry[1]=23;*index=2;}
#define FunctionCast(a,b) nativeLegacy
struct XE {static void wrapTGLHostCSB(void *,uint32_t *,uint32_t *);};
LEGACY
CLAMP
static bool replay(void *streamer,uint8_t *owner,const TGLCSB::Sample &sample) {
 struct {uint8_t *streamer,*owner;unsigned engine=0;bool mmioTail=true;void *hwsp=nullptr;} io{static_cast<uint8_t *>(streamer),owner};
 struct {TGLCSB::State state;uint64_t previousAcceptedRaw=0;unsigned consumed=0;} engine;
 const auto event=TGLCSB::classify(sample.raw);
 unsigned handler=0;
 CONSUME
 const bool ok=consume(sample);
 return ok && engine.consumed==1 && engine.previousAcceptedRaw==sample.raw;
}
int main(){
 alignas(8) uint8_t owner[0x1194]{},streamer[0x1C08]{},descriptor[1]{0};
 tglHost.owner=owner;
 *reinterpret_cast<void **>(streamer+0x10)=owner;
 *reinterpret_cast<uint8_t **>(streamer+0x28)=descriptor;
 owner[0x1190]=0x80; // legacy MMIO mode: no hardware reads in the fixture
 const TGLCSB::Sample sample{0x03FF800000008001ULL,3,0,TGLCSB::Source::HWSP};
 for(bool native:{false,true}) {
  auto invoke=[&]{
   if(native)assert(replay(streamer,owner,sample));
   else {uint32_t entry[2]{},index=1;XE::wrapTGLHostCSB(streamer,entry,&index);
         assert(entry[0]==17 && entry[1]==23 && index==2);}
  };
  memset(tglHost.csb,0,sizeof(tglHost.csb));
  tglHost.csbs=0;calls=0;invoke();
  assert(calls==1 && tglHost.csbs==1 && tglHost.csb[0].ready==1);
  assert(tglHost.csb[0].q[0]==123);
  assert(tglHost.csb[0].q[20]==(native?3U:2U));
  if(native)assert(tglHost.csb[0].q[51]==1);
  const auto first=tglHost.csb[0].q[0];
  tglHost.csb[0].q[0]=first+99;
  tglHost.csbs=UINT32_MAX-1ULL;
  for(unsigned i=0;i<4;++i)invoke();
  assert(calls==5 && tglHost.csbs==UINT32_MAX+3ULL);
  assert(tglHost.csb[0].q[0]==first+99 && tglHost.csb[1].ready==0);
  assert(tglHostCSBCount32()==UINT32_MAX);
 }
}
'''.replace("#include <cstring>", "#include <cstring>\n#include <initializer_list>")
dispatch_fixture = (dispatch_fixture.replace("RECORD", record_type)
                    .replace("COUNTER", counter[0]).replace("LEGACY", legacy)
                    .replace("CLAMP", clamp).replace("CONSUME", consume))
with tempfile.TemporaryDirectory(prefix="wex-csb-production-ordinal-") as directory:
    out = Path(directory)
    cpp, exe = out / "test.cpp", out / "test"
    cpp.write_text(dispatch_fixture)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
                    "-I" + str(ROOT / "WhateverXe"), str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    record_fixture(ROOT, "dispatch", dispatch_fixture, source, [record_type, legacy, clamp, consume])
print("PASS production CSB recording and native dispatch preserve slots across rollover")

# Execute each of the five real loop bodies, including their index arithmetic
# and record selection. A CPU fixture supplies immutable published records;
# only the live hardware boundary is stubbed.
def history_loop(start):
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]

scans = [history_loop(m.start()) for m in re.finditer(
    r"for \(uint32_t i=tglHostHistoryLimit\(tglHost\.(?:submits|loads),", source)]
assert len(scans) == 5
scan_fixture = r'''
#include <stdint.h>
#include <cstddef>
#include <cassert>
#include <cstdio>
#include <thread>
template<class T, size_t N> constexpr size_t arrsize(const T (&)[N]) {return N;}
RECORD
static struct {
 volatile uint32_t submits{},loads{};
 TGLHostRecord submit[128],load[128];
} tglHost;
// Host-only controlled load boundary: production helper text remains unchanged.
static const volatile uint32_t *crossingCounter=nullptr;
static unsigned crossingReads=0;
static uint32_t controlledLoad(const volatile uint32_t *p,int order) {
 const uint32_t value=__atomic_load_n(p,order);
 if(p==crossingCounter && ++crossingReads==1)
  __atomic_store_n(&tglHost.loads,129U,__ATOMIC_RELEASE);
 return value;
}
#define __atomic_load_n(p,order) controlledLoad(p,order)
BOUND
#undef __atomic_load_n
static void tglHostBanks(uint8_t *,uint64_t *q){for(unsigned i=0;i<12;++i)q[i]=i;}
static void check(uint8_t *target,uint8_t *owner,const uint8_t *d,bool found) {
 const uint64_t thread=123,streamer=reinterpret_cast<uintptr_t>(target);
 const auto expected=found?streamer:0;
 {
  uint64_t q[128]{};
  SCAN0
  assert(q[16]==expected);
 }
 {
  TGLHostRecord *record=nullptr;
  SCAN1
  assert(record==(found?&tglHost.load[126]:nullptr));
 }
 {
  uint64_t q[128]{};q[1]=thread;q[4]=d[0];
  SCAN2
  assert(q[16]==expected);
  if(found) {
   assert(q[17]==7 && q[30]==9);
   auto *hws=*reinterpret_cast<volatile uint8_t **>(target+0x68);
   assert(q[31]==reinterpret_cast<uintptr_t>(hws));
   if(hws!=nullptr)assert(q[32]==123 && q[34]==456 && q[45]==789);
  }
 }
 {
  char loads[4096]{};size_t loadUsed=0;unsigned keptLoads=0;
  const TGLHostRecord *latestLoad=nullptr;
  SCAN3
  assert(latestLoad==(found?&tglHost.load[126]:nullptr));
  assert(keptLoads==unsigned(found));
 }
 {
  const uint64_t *wake=nullptr;
  SCAN4
  assert(wake==(found?&tglHost.submit[126].q[0]:nullptr));
 }
}
int main(){
 alignas(8) uint8_t target[0x1C08]{},owner[8]{},descriptor[1]{5};
 *reinterpret_cast<const uint8_t **>(target+0x28)=descriptor;
 *reinterpret_cast<uint32_t *>(target+0x50)=7;
 *reinterpret_cast<uint32_t *>(target+0x1C04)=9;
 auto &s=tglHost.submit[126];s.ready=1;s.q[1]=reinterpret_cast<uintptr_t>(target);
 s.q[46]=123;s.q[3]=5;s.q[47]=97;
 auto &r=tglHost.load[126];r.ready=1;r.q[1]=123;
 r.q[2]=reinterpret_cast<uintptr_t>(owner);r.q[3]=reinterpret_cast<uintptr_t>(descriptor);
 r.q[16]=reinterpret_cast<uintptr_t>(target);r.q[92]=1;
 // A matching but unpublished slot must not displace the published one.
 tglHost.submit[127].q[1]=s.q[1];tglHost.submit[127].q[46]=123;
 tglHost.submit[127].q[3]=5;tglHost.submit[127].q[47]=97;
 tglHost.load[127].q[1]=123;tglHost.load[127].q[2]=r.q[2];
 tglHost.load[127].q[3]=r.q[3];tglHost.load[127].q[16]=r.q[16];
 check(target,owner,descriptor,false);
 // Drive the actual helper across the boundary before any possible invalid index.
 tglHost.loads=127;crossingCounter=&tglHost.loads;crossingReads=0;
 const auto captured=tglHostHistoryLimit(tglHost.loads,arrsize(tglHost.load));
 if(captured!=127 || crossingReads!=1 || tglHost.loads!=129) {
  std::fputs("capacity crossing violated\n",stderr);return 41;
 }
 // Exercise the five original scan bodies with the same controlled transition.
 tglHost.submits=128;tglHost.loads=127;crossingReads=0;
 check(target,owner,descriptor,true);
 assert(crossingReads>=1 && tglHost.loads==129);
 crossingCounter=nullptr;
 tglHost.submits=tglHost.loads=128;
 check(target,owner,descriptor,true);
 alignas(8) uint8_t hws[0xC0]{};
 *reinterpret_cast<uint32_t *>(hws+0xBC)=123;
 *reinterpret_cast<uint64_t *>(hws+0x40)=456;
 *reinterpret_cast<uint64_t *>(hws+0x98)=789;
 *reinterpret_cast<volatile uint8_t **>(target+0x68)=hws;
 check(target,owner,descriptor,true);
 std::thread writer([]{
  for(unsigned i=0;i<100000;++i){
   __atomic_fetch_add(&tglHost.submits,1,__ATOMIC_RELAXED);
   __atomic_fetch_add(&tglHost.loads,1,__ATOMIC_RELAXED);
  }
 });
 for(unsigned i=0;i<1000;++i)check(target,owner,descriptor,true);
 writer.join();
 check(target,owner,descriptor,true);
}
'''.replace("RECORD", record_type).replace("BOUND", bound)
for i, scan in enumerate(scans):
    scan_fixture = scan_fixture.replace(f"SCAN{i}", scan)
with tempfile.TemporaryDirectory(prefix="wex-host-production-scans-") as directory:
    out = Path(directory)
    cpp, exe = out / "test.cpp", out / "test"
    cpp.write_text(scan_fixture)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
                    "-pthread", str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    record_fixture(ROOT, "scans", scan_fixture, source, [record_type, bound, *scans])
    # Negative control: mutate only the helper in a separate executable.
    # Never import coverage from the mutant.
    old_return = "return observed<capacity ? observed : capacity;"
    assert bound.count(old_return) == 1
    mutant_bound = bound.replace(
        old_return,
        "return observed<capacity ? __atomic_load_n(&counter,__ATOMIC_ACQUIRE) : capacity;")
    assert scan_fixture.count(bound) == 1
    cpp.write_text(scan_fixture.replace(bound, mutant_bound))
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
                    "-pthread", str(cpp), "-o", str(exe)], check=True)
    mutant_result = subprocess.run([str(exe)], capture_output=True, text=True, check=False)
    assert mutant_result.returncode == 41, mutant_result.stderr
    assert "capacity crossing violated" in mutant_result.stderr
print("PASS controlled 127-to-129 capacity crossing rejects the two-read mutant")
print("PASS five production history scans select published records under counter advancement")


# Replay actual startup diagnostic publication with an in-memory IOKit boundary.
# Check ordering, record widths, unpublished slots, and fixed export limits.
state_start = source.index("struct TGLHostRecord {")
state_end = source.index("// Take one atomic snapshot", state_start)
host_state = source[state_start:state_end]
publish = native_function("void tglHostPublish()")
publish_fixture = r'''
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>
template<class T, size_t N> constexpr size_t arrsize(const T (&)[N]) {return N;}
STATE
CLAMP
struct Property {std::string name; uint64_t value; size_t width;};
struct IORegistryEntry {
 std::vector<Property> props;
 static IORegistryEntry *getRegistryRoot() {static IORegistryEntry root;return &root;}
 void setProperty(const char *name,uint32_t v,unsigned n) {props.push_back({name,v,n});}
 void setProperty(const char *name,const void *p,size_t n) {
  uint64_t value=0;memcpy(&value,p,sizeof(value));props.push_back({name,value,n});
 }
};
static void tglFBIRQPublish() {}
static int formatFault=0;
static const char *faultFormat="TGLHost%s%u";
static int fixtureSnprintf(char *out,size_t size,const char *format,...) {
 if (formatFault!=0 && strcmp(format,faultFormat)==0) {
  const int result=formatFault<0?-1:static_cast<int>(size);
  formatFault=0;
  out[0]='\0';
  return result;
 }
 va_list args;va_start(args,format);
 const int result=vsnprintf(out,size,format,args);
 va_end(args);return result;
}
#define snprintf fixtureSnprintf
PUBLISH
#undef snprintf
int main() {
 auto &props=IORegistryEntry::getRegistryRoot()->props;
 tglHost.maps=tglHost.submits=tglHost.waits=tglHost.loads=UINT32_MAX;
 tglHost.csbs=UINT32_MAX+1ULL;
 tglHost.irqCount[0]=33;
 auto set=[](TGLHostRecord &r,uint64_t id,uint32_t ready){r.q[0]=id;r.ready=ready;};
 set(tglHost.irq[0][31],1,1);
 set(tglHost.map[0],99,0);set(tglHost.map[255],2,1);set(tglHost.map[256],98,1);
 set(tglHost.submit[15],3,2);set(tglHost.submit[16],98,1);
 set(tglHost.wait[15],4,2);set(tglHost.wait[16],98,1);
 set(tglHost.csb[255],5,2);set(tglHost.csb[256],98,1);
 set(tglHost.load[15],6,2);set(tglHost.load[16],98,1);
 tglHostPublish();
 assert(props.size()==14);
 assert(props[0].name=="TGLHostIRQCount0" && props[0].value==33);
 assert(props[1].name=="TGLHostIRQ0_31" && props[1].width==128);
 assert(props[4].name=="TGLHostMapCount" && props[4].value==UINT32_MAX);
 assert(props[7].name=="TGLHostCSBCount" && props[7].value==UINT32_MAX);
 assert(props[9].name=="TGLHostMap255" && props[9].value==2 && props[9].width==128);
 assert(props[10].name=="TGLHostSubmit15" && props[10].value==3 && props[10].width==1024);
 assert(props[11].name=="TGLHostWait15" && props[11].value==4 && props[11].width==512);
 assert(props[12].name=="TGLHostCSB255" && props[12].value==5 && props[12].width==512);
 assert(props[13].name=="TGLHostLoad15" && props[13].value==6 && props[13].width==768);
 for(int fault:{-1,1}) {
  props.clear();formatFault=fault;tglHostPublish();
  assert(props.size()==13 && props[9].name=="TGLHostSubmit15");
  assert(formatFault==0 && props.back().name=="TGLHostLoad15");
 }
 for(const char *target:{"TGLHostIRQCount%u","TGLHostIRQ%u_%u"}) {
  faultFormat=target;
  for(int fault:{-1,1}) {
   props.clear();formatFault=fault;tglHostPublish();
   assert(formatFault==0);
   assert(props.size()==(strcmp(target,"TGLHostIRQCount%u")==0?12U:13U));
   for(const auto &property:props)assert(!property.name.empty() && property.name!="TGLHostIRQ0_31");
   assert(props.back().name=="TGLHostLoad15");
  }
 }
 tglHost.startupDone=true;props.clear();tglHostPublish();assert(props.empty());
}
'''.replace("STATE", host_state).replace("CLAMP", clamp).replace("PUBLISH", publish)
with tempfile.TemporaryDirectory(prefix="wex-host-publish-") as directory:
    out = Path(directory)
    cpp, exe = out / "test.cpp", out / "test"
    cpp.write_text(publish_fixture)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
                    str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    record_fixture(ROOT, "publish", publish_fixture, source, [host_state, clamp, publish])
print("PASS production host diagnostic publication preserves order, widths and limits")
