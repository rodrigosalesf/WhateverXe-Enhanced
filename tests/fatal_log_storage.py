#!/usr/bin/env python3
"""Exercise the production fatal-log storage under simultaneous/reentrant claims."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=(root/'WhateverXe/kern_xe.cpp').read_text()
a=source.index('struct TGLFatalLogStorage {')
b=source.index('static TGLFatalLogStorage tglFatalLogStorage;',a)
code='''#include <cstdint>
#include <cassert>
#include <atomic>
#include <thread>
#include <vector>
#include <cstring>
#include <cstdio>
#include "kern_tgl_csb_recent.hpp"
'''+source[a:b]+'''
int main() {
 TGLFatalLogStorage log;
 std::atomic<unsigned> winners{0},ready{0};std::atomic<bool> start{false};
 std::vector<std::thread> threads;
 for(unsigned i=0;i<16;++i)threads.emplace_back([&] {
  ++ready;while(!start.load())std::this_thread::yield();
  if(log.claim()) {
   ++winners;
   for(char c:log.bytes.csb.trail)assert(c==0);
   memset(log.bytes.csb.trail,'T',sizeof(log.bytes.csb.trail));
   memset(log.bytes.csb.vm,'V',sizeof(log.bytes.csb.vm));
   memset(log.bytes.csb.loads,'L',sizeof(log.bytes.csb.loads));
   memset(log.bytes.csb.recent,'R',sizeof(log.bytes.csb.recent));
   for(auto &r:log.bytes.csb.receipts) {assert(r.sequence==0);r.sequence=42;}
   assert(!log.claim()); // Same-thread reentry must never overwrite/wait.
  }
 });
 while(ready.load()!=16)std::this_thread::yield();start=true;
 for(auto &thread:threads)thread.join();
 assert(winners==1 && !log.claim());
 for(char c:log.bytes.csb.trail)assert(c=='T');
 for(char c:log.bytes.csb.vm)assert(c=='V');
 for(char c:log.bytes.csb.loads)assert(c=='L');
 for(char c:log.bytes.csb.recent)assert(c=='R');
 for(auto &r:log.bytes.csb.receipts)assert(r.sequence==42);
 TGLFatalLogStorage guc;assert(guc.claim());
 for(char c:guc.bytes.guc.detail)assert(c==0);
 for(char c:guc.bytes.guc.boundary)assert(c==0);
 for(char c:guc.bytes.guc.preStart)assert(c==0);
 static_assert(sizeof(log.bytes.csb.trail)==1800 && sizeof(log.bytes.csb.vm)==1800 && sizeof(log.bytes.csb.loads)==1000,"preserve legacy capacity");
 static_assert(sizeof(log.bytes.csb.recent)==1400 && sizeof(log.bytes.csb.receipts)==8*sizeof(TGLCSBRecent::Receipt),"bounded recent storage");
 static_assert(sizeof(log.bytes.csb)==6448 && sizeof(log.bytes.guc)==3440,"preserve bounded diagnostic capacity");
 puts("PASS fatal storage: one of 16 concurrent owners, no reentry, preserved capacities and first record");
}
'''
with tempfile.TemporaryDirectory(prefix='wex-fatal-storage-') as tmp:
 p=Path(tmp);(p/'test.cpp').write_text(code)
 subprocess.run(['clang++','-std=c++17','-O1','-fsanitize=address,undefined','-pthread','-I'+str(root/'WhateverXe'),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)

# Compile the actual terminal formatter without linking a donor or kernel.
# The ABI-shaped fixture is a regression screen; the full macOS SDK build
# and all-TU stack gate remain authoritative.
start = source.index('static void tglHostCSBFatal(const char *reason,const uint32_t *entry,void *failedStreamer,unsigned failedEngine) {')
end = source.index('\n}', start) + 2
with tempfile.TemporaryDirectory(prefix='wex-csb-fatal-stack-') as directory:
    out = Path(directory)
    (out / 'fatal.inc').write_text(source[start:end] + '\n')
    fixture = root / 'tests/tgl_csb_fatal_stack_fixture.inc'
    command = ['clang++', '-std=c++17', '-I' + str(out), '-I' + str(root / 'tests'), '-x', 'c++', str(fixture)]
    obj = out / 'fatal.o'
    subprocess.run(command + ['-target', 'x86_64-apple-macos10.15', '-O0', '-fstack-usage',
                              '-fno-exceptions', '-fno-rtti', '-c', '-o', str(obj)], check=True, timeout=60)
    symbol = '_ZL15tglHostCSBFatalPKcPKjPvj'
    rows = [line.split('\t') for line in obj.with_suffix('.su').read_text().splitlines()
            if line.split('\t')[0].rsplit(':', 1)[-1] == symbol]
    if len(rows) != 1 or rows[0][2] != 'static' or int(rows[0][1]) > 2048:
        raise RuntimeError(f'CSB fatal fixture exceeds 2048-byte frame budget: {rows}')
    print(f'PASS CSB fatal x86_64 Darwin fixture frame: {rows[0][1]} bytes (not SDK build)')
    for flags in (['-O0'], ['-O2', '-DNDEBUG'], ['-O1', '-DNDEBUG', '-fsanitize=address,undefined']):
        exe = out / 'fatal_test'
        subprocess.run(command + ['-DWEX_FATAL_RUNTIME', *flags, '-o', str(exe)], check=True, timeout=60)
        subprocess.run([str(exe)], check=True, timeout=15)
