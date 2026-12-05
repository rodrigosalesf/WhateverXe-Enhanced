#!/usr/bin/env python3
"""Host replay of the actual native CSB admission guard and schema contract."""
from pathlib import Path
import re
import signal
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from checked_exec import compile_host_fixture, run_host_fixture

from gpu_telemetry_probe import CSB_ERRORS

source = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
header = (ROOT / "WhateverXe/kern_tgl_csb.hpp").read_text()
start = source.index("void XE::wrapTGLCSBProcess(")
end = source.index("namespace {", start)
wrapper = source[start:end]
admit_start = wrapper.index(" auto admit=")
consume_start = wrapper.index(" auto consume=")
admission = wrapper[admit_start:consume_start]
handler_start = admission.index("  handler=4;")
handler_end = admission.index("  // Record both decisions", handler_start)
handler_selection = admission[handler_start:handler_end]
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
assert tuple(CSB_ERRORS) == (
    "none", "not-initialized", "invalid-pointer", "unavailable",
    "rejected", "conflicting-sample", "reentrant-drain", "reset-during-drain",
)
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
# Extract the exact production predicate, not a replica of its arguments.
ownership = re.search(r"if\(submitEngine && !(TGLCSB::submissionStillOwned\(.*?\))\)\s*PANIC\(", submit[ownership_guard_offset:], re.S)
if ownership is None:
    raise RuntimeError("native submit ownership predicate missing")
ownership_expression = ownership[1]
finish_trace = submit.index("if(queueTraceMask)adlnQueueTraceSubmitFinish(queueTraceMask,renderWakeOwner);")
assert native < finish_trace < submit.index("if(executionSlot!=UINT32_MAX)", native)

def native_function(signature):
    start = source.index(signature)
    return source[start:source.index("\n}", start)+2]

# Assert the actual production capture gate encloses both dependent reads.
# CPU predicate fixtures independently reject UINT32_MAX, including NDEBUG.
def capture_contract(body):
    gate = re.search(
        r'if\(TGLSubmitHistory::captureReadable\(static_cast<uint32_t>\(r\.q\[14\]\)\)\)\s*\{(.*?)\n \}',
        body, re.S)
    if gate is None:
        raise RuntimeError("production capture gate missing")
    for operation in ("TGLSubmitHistory::contextSlots(r,read);", "r.registers[i]="):
        if body.count(operation) != 1 or operation not in gate[1]:
            raise RuntimeError("dependent read escaped the capture gate")
    if not (body.index("r.q[14]=") < gate.start() < gate.end() <
            body.index("tglSubmitHistory.append(r);")):
        raise RuntimeError("incorrect capture gate ordering")


capture_body = native_function("static void tglSubmitHistoryRecord(")
capture_contract(capture_body)
mutant_capture = capture_body.replace(
    "if(TGLSubmitHistory::captureReadable(static_cast<uint32_t>(r.q[14])))", "if(true)")
if mutant_capture == capture_body:
    raise RuntimeError("capture mutation anchor changed")
try:
    capture_contract(mutant_capture)
except RuntimeError:
    pass
else:
    raise RuntimeError("removed production ACK gate was not rejected")

regs_start = source.index("static const uint32_t tglExecutionRegs[]")
execution_regs = source[regs_start:source.index(";", regs_start)+1]
observations = "\n".join(native_function(signature) for signature in (
    "static void tglExecutionSample(", "static void tglFaultSample("))

# The admission C++ fragment and ownership check offset are distinct.
# Do not pass a source offset to the C++ fixture substitution.
assert isinstance(guard, str) and guard.strip().startswith("if (admitted && handler==2)")
fixture = r'''
#include "kern_tgl_csb.hpp"
#include "test_check.hpp"
#include <cstdint>
#include <cstring>
using namespace TGLCSB;
struct IO {
 alignas(8) uint8_t bytes[128]{};
 uint8_t *streamer=bytes;
 uint64_t slots[12]{};
 uint32_t tail=0,writes=0,tailReads=0;
 uint32_t readTail(){++tailReads;return tail;}
 void readFence(){}
 uint64_t readEntry(uint32_t i){return slots[i];}
 uint64_t nowNs(){return 0;}
 void delayUs(unsigned){}
 uint64_t readMMIO64(uint32_t){return Sentinel;}
 void writeEntry(uint32_t i,uint64_t v){slots[i]=v;++writes;}
};
unsigned nativeHandler(const Event &event) {
 unsigned handler;
// NATIVE_HANDLER
 return handler;
}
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
// Replay the historical CI211 pair through the extracted handler selection
// and admission guards at every ring index, including index wrap. This is a
// CPU contract test; it does not reconstruct the native active/pending banks.
static void checkIncidentPair() {
 constexpr uint64_t previous=0x0004000500040001ULL;
 constexpr uint64_t rejected=0x0004000000040000ULL;
 for(uint32_t slot=0;slot<Capacity;++slot) {
  IO io;State state;state.error=Error::None;
  const uint32_t prior=(slot+Capacity-1)%Capacity;
  state.head=(prior+Capacity-1)%Capacity;io.tail=slot;
  for(auto &entry:io.slots)entry=Sentinel;
  io.slots[prior]=previous;io.slots[slot]=rejected;
  unsigned dispatched=0,admissions=0;
  auto admit=[&](const Sample &sample) {
   ++admissions;
   const auto event=classify(sample.raw);
   const unsigned handler=nativeHandler(event);
   return ready(io,hardwareAdmit(true,handler,event,0),handler);
  };
  auto consume=[&](const Sample &sample) {
   TEST_REQUIRE(sample.raw==previous && sample.index==prior);
   TEST_REQUIRE(nativeHandler(classify(sample.raw))==1);
   ++dispatched;return true;
  };
  TEST_REQUIRE(drain(state,io,admit,consume)==Error::Rejected);
  TEST_REQUIRE(dispatched==1 && admissions==2 && io.writes==1);
  TEST_REQUIRE(state.head==prior && io.slots[prior]==Sentinel && io.slots[slot]==rejected);
  TEST_REQUIRE(!state.draining && !submissionAllowed(state));
  const auto reads=io.tailReads;
  TEST_REQUIRE(drain(state,io,admit,consume)==Error::Rejected);
  TEST_REQUIRE(io.tailReads==reads && admissions==2 && dispatched==1 && io.writes==1);
 }
}
static void checkSubmitOwnership() {
 int first=0, second=0;
 void *streamer=&first;
 struct {void *streamer; bool hardwareReady; uint64_t resets; State state;} engine{};
 auto *submitEngine=&engine;
 const uint64_t submitGeneration=7;
 engine.hardwareReady=true;engine.resets=submitGeneration;
 engine.state.error=Error::None;engine.state.head=0;
 engine.streamer=streamer;
 auto allowed=[&] {return NATIVE_SUBMIT_OWNERSHIP;};
 TEST_REQUIRE(allowed());
 engine.streamer=&second;
 TEST_REQUIRE(!allowed());
 engine.streamer=streamer;
 TEST_REQUIRE(allowed());
}
int main(){
 checkSubmitOwnership();
 checkIncidentPair();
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
fixture = fixture.replace("assert(", "TEST_REQUIRE(")
fixture = fixture.replace("// NATIVE_HANDLER", handler_selection)
fixture = fixture.replace("NATIVE_SUBMIT_OWNERSHIP", ownership_expression)
with tempfile.TemporaryDirectory(prefix="wex-csb-integrated-") as directory:
    out = Path(directory)
    cpp = out / "test.cpp"
    def compile_fixture(text):
        cpp.write_text(text)
        compile_host_fixture(out, ["-std=c++17", "-O1", "-g", "-DNDEBUG", "-fsanitize=address,undefined",
                        "-I" + str(ROOT / "WhateverXe"), "-I" + str(ROOT / "tests"),
                        str(cpp)])

    compile_fixture(fixture)
    run_host_fixture(out)
    # Prove that the incident contract rejects a changed default handler.
    if handler_selection.count("default: break;") != 1:
        raise RuntimeError("native handler mutation anchor changed")
    mutant = handler_selection.replace("default: break;", "default: handler=0;break;", 1)
    compile_fixture(fixture.replace(handler_selection, mutant, 1))
    result = run_host_fixture(out, capture=True)
    output = (result.stdout + result.stderr).decode(errors="replace")
    if result.returncode != -signal.SIGABRT or "check failed:" not in output:
        raise RuntimeError(f"unsafe default-handler mutant not rejected: {result.returncode}: {output}")
print("PASS native CSB admission, error schema and one-shot observation fast paths (host-only)")
