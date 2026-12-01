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
int main(){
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
with tempfile.TemporaryDirectory(prefix="wex-csb-integrated-") as directory:
    out = Path(directory)
    cpp, exe = out / "test.cpp", out / "test"
    cpp.write_text(fixture)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-g", "-fsanitize=address,undefined",
                    "-I" + str(ROOT / "WhateverXe"), str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("PASS native CSB admission wiring and error schema (host-only)")
