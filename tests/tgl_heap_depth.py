"""Production installer and native dirty/replay/resolve blocks in CPU RAM.

Entry selection is an input. The exact donor consumes its dirty state and the
selected entry reaches the real depthStencilResolve adapter. Queue replay and
submitDepthResolve are recording leaves. No GPU, kernel write protection or
whole command decoder is executed here. Without a donor, only the production
installer, admission state and publication run, against synthetic data in RAM.
"""
import ctypes as C
import hashlib
import platform
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from native_macho import Image, address, put

root = Path(__file__).resolve().parents[1]
native = len(sys.argv) > 1 and sys.argv[1] != '--rollback-fixture'
if native and platform.machine() != 'x86_64':
    raise SystemExit('Heap replay requires an x86_64 Python process')
donor_data = Path(sys.argv[1]).read_bytes() if native else None
if native and hashlib.sha256(donor_data).hexdigest() not in {
    # Monterey and Ventura from Graphics 85767abf; same __TEXT as Tahoe.
    '630ae465b0d0ea8fad72ad4eb1be3d56da361fe8f4ae69acfd59a125e6831ca1',
    'ee7cc11bac5281733239824d71eed6f968bef4e5148395caf3e61407d7f2ce89',
    '6c8ab6cce50b9529679ee4fdf5b1c37d091677d945076f41cb4b7f8196c51449',
    'b4893d74f6a52ba01bcf7c18b019445c61f39b754a7cfab62d9d97ff5b5338a0',
    'bd1a21f5e622aadabdab6441f6b5c38ed73fa3053c783fdf0fb7e4b309f273d0',
}:
    raise SystemExit('Unqualified heap donor digest')
if not __debug__:
    raise SystemExit('Heap replay requires Python assertions')
source = (root/'WhateverXe/kern_xe.cpp').read_text()
installer = re.search(r'static bool installTGLHeapDepthResolve\(.*?\n}', source, re.S)[0]
mutation = sys.argv[2] if len(sys.argv) > 2 else None
if mutation and mutation not in {'early_install', 'lost_rollback_publication', 'publish_rejected_replay'}:
    mutations = {
        'render_parent': ('0x83,0x7B,0x1C,0,0x90,0x90,0x90,0x90', '0x41,0x83,0xBF,0x9C,0x01,0,0,0'),
        'compute_parent': ('0x41,0x83,0x7E,0x1C,0,0x90,0x90', '0x83,0xBF,0x9C,0x01,0,0,0'),
        'wrong_entry_field': ('0x7E,0x1C', '0x7E,0x20'),
        'omit_rollback': ('if (!ready) {', 'if (false) {'),
        'reject_partial_restore': (
            'memcpy(observed,site,sizeof(observed));',
            'if (memcmp(site,replacement,sizeof(observed))) return; '
            'memcpy(observed,site,sizeof(observed));',
        ),
    }
    before, after = mutations[mutation]
    assert before in installer
    installer = installer.replace(before, after)
production_gate = re.search(r'const bool candidateReady = resourcesReady &&[^;]+;', source)[0]
production_gate = production_gate.replace('installTGLBlitCopy(patcher,index,address,size)', 'blitCopyReady')
publication = re.search(
    r'__atomic_store_n\(&tglMTLBlitReplay,[^;]+;\s*'
    r'tglAcceleratorReady = candidateReady;\s*'
    r'IORegistryEntry::getRegistryRoot\(\)->setProperty\("TGLBlitCopyReplayReady"[^;]+;\s*'
    r'IORegistryEntry::getRegistryRoot\(\)->setProperty\("TGLHeapDepthResolveReady"[^;]+;\s*'
    r'IORegistryEntry::getRegistryRoot\(\)->setProperty\("TGLHeapDepthRollbackFailed"[^;]+;',
    source,
)[0]
if mutation == 'lost_rollback_publication':
    publication = publication.replace('heapRollbackFailed);', 'false);')
if mutation == 'publish_rejected_replay':
    publication = publication.replace('candidateReady ? address+0x5ADAC : 0', 'address+0x5ADAC')
if mutation == 'early_install':
    production_gate = (
        'installTGLHeapDepthResolve(patcher,currentGraphics,index,address,size,heapRollbackFailed); '
        + production_gate
    )
resources = (root/'tests/accelerator_resources.py').read_text()
prerequisites = re.search(r'prerequisites = """(.*?)"""\.split\(\)', resources, re.S)[1].split()
modeled = 'bool ' + ','.join(
    n+'=true' for n in prerequisites if n not in {'heapDepthReady', 'blitCopyReady'}
) + ';'

# Seed the two original instruction windows and symbol addresses independently
# of the extracted installer. No bytes in this synthetic image are executed.
class RollbackImage:
    def __init__(self):
        self.buffer = C.create_string_buffer(0x6c44b)
        self.base = C.addressof(self.buffer)
        self.mem = memoryview(self.buffer).cast('B')
        self.mem[0x500c1:0x500cb] = bytes.fromhex('4183bf9c01000000744a')
        self.mem[0x6c407:0x6c410] = bytes.fromhex('83bf9c01000000743a')
        self.symbols = {
            '__ZN23IntelMTLRenderFunctions7executeEN14IntelMTLRender7eTokens'
            'ER19IGAccelCommandQueueR26IGAccelSegmentResourceListRK20IOAccelKernelCommand'
            'R24IGAccelCommandDescriptorR13IGHeapsAccessR22IOGraphicsAccelerator'
            '2R17IGHardwareContextR12IOAccelEvent': 0x4f1f0,
            '__ZN24IntelMTLComputeFunctions7executeEN15IntelMTLCompute7eTokens'
            'ER19IGAccelCommandQueueR26IGAccelSegmentResourceListRK20IOAccelKernelCommand'
            'R24IGAccelCommandDescriptorR22IOGraphicsAccelerator2R17IGHardwareContext'
            'R12IOAccelEvent': 0x6bf20,
        }


harness = r'''
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <map>
#include <string>
using mach_vm_address_t=uintptr_t;
struct KernelPatcher {
    struct KextInfo {};
    enum class Error {NoError,Failed};
    struct LookupPatch {void *info;const uint8_t *find,*replace;size_t size,count;};
    std::map<std::string,uintptr_t> symbols;
    Error error=Error::NoError;
    int writes=0,fail=0,restoreFailures=0;size_t failedBytes=0,restoreBytes=0;
    template<class T> T solveSymbol(size_t,const char *name,uintptr_t,size_t) {return symbols[name];}
    void clearError() {error=Error::NoError;}
    Error getError() {return error;}
    void applyLookupPatch(LookupPatch *p,uint8_t *site,size_t range) {
        ++writes;
        if (range!=p->size+1 || memcmp(site,p->find,p->size)) {error=Error::Failed;return;}
        if (writes>fail && fail!=0 && restoreFailures>0) {
            --restoreFailures;
            memcpy(site,p->replace,restoreBytes);
            error=Error::Failed;return;
        }
        if (writes==fail) {
            memcpy(site,p->replace,failedBytes);
            error=Error::Failed;
        } else {
            memcpy(site,p->replace,p->size);
        }
    }
};
INSTALLER
static KernelPatcher patcher;
static bool heapRollbackFailed;
static bool resourcesReady=true,blitCopyReady=true,tglAcceleratorReady;
static uintptr_t tglMTLBlitReplay;
static int publishedReady=-1,publishedRollback=-1,publishedBlit=-1;
struct IORegistryEntry {
    static IORegistryEntry *getRegistryRoot() {static IORegistryEntry root;return &root;}
    void setProperty(const char *name,bool value) {
        if (!strcmp(name,"TGLHeapDepthResolveReady")) publishedReady=value;
        if (!strcmp(name,"TGLHeapDepthRollbackFailed")) publishedRollback=value;
        if (!strcmp(name,"TGLBlitCopyReplayReady")) publishedBlit=value;
    }
};
extern "C" int rollbackPublication() {return publishedRollback;}
extern "C" int readinessPublication() {return publishedReady;}
extern "C" void setResourcesReady(bool ready) {resourcesReady=ready;}
extern "C" void setBlitCopyReady(bool ready) {blitCopyReady=ready;}
extern "C" bool acceleratorReady() {return tglAcceleratorReady;}
extern "C" uintptr_t replayTarget() {return __atomic_load_n(&tglMTLBlitReplay,__ATOMIC_ACQUIRE);}
extern "C" int blitPublication() {return publishedBlit;}
extern "C" int writes() {return patcher.writes;}
extern "C" void setRestoreFailures(int n,size_t bytes) {
    patcher.restoreFailures=n;patcher.restoreBytes=bytes;
}
extern "C" bool rollbackFailed() {return heapRollbackFailed;}
extern "C" void symbol(const char *name,uintptr_t value) {patcher.symbols[name]=value;}
extern "C" bool install(uintptr_t base,size_t size,int fail,size_t failedBytes) {
    patcher.writes=0;patcher.fail=fail;patcher.failedBytes=failedBytes;
    auto *currentGraphics=static_cast<KernelPatcher::KextInfo *>(nullptr);
    const size_t index=0; const auto address=base;
    heapRollbackFailed=false;
    publishedReady=publishedRollback=publishedBlit=-1;
    MODELED_PREREQUISITES
    PRODUCTION_GATE
    PUBLICATION
    return candidateReady;
}
'''
native_shims = r'''
extern "C" __attribute__((naked)) void render(void*,void*,void*,void*) {
    asm("pushq %rbp\n pushq %rbx\n pushq %r12\n pushq %r13\n pushq %r14\n pushq %r15\n subq $0x28,%rsp\n"
        "movq %rdi,%rax\n movq %rcx,%rbp\n movq %rsi,%r15\n movq %rdx,%rbx\n jmpq *%rax");
}
extern "C" __attribute__((naked)) void compute(void*,void*,void*,void*) {
    asm("pushq %rbp\n pushq %rbx\n pushq %r12\n pushq %r13\n pushq %r14\n pushq %r15\n subq $0x28,%rsp\n"
        "movq %rdi,%rax\n movq %rcx,%rbp\n movq %rsi,%rdi\n movq %rdx,%r14\n"
        "leaq 0x100(%rbp),%r15\n movq %r15,%r10\n leaq 0x200(%rbp),%rdx\n leaq 0x300(%rbp),%r12\n jmpq *%rax");
}
'''
harness = harness.replace('INSTALLER', installer).replace('MODELED_PREREQUISITES', modeled).replace(
    'PRODUCTION_GATE', production_gate,
).replace('PUBLICATION', publication)

with tempfile.TemporaryDirectory(prefix='xe-heap-depth-') as temporary:
    directory = Path(temporary)
    (directory/'check.cpp').write_text(harness + (native_shims if native else ''))
    shared_flags = ['-dynamiclib'] if sys.platform == 'darwin' else ['-shared', '-fPIC']
    if sys.platform == 'darwin' and native:
        shared_flags += ['-arch', 'x86_64']
    subprocess.run(['clang++', *shared_flags, '-std=c++17', '-O1',
                    str(directory/'check.cpp'),'-o',str(directory/'check.dylib')], check=True)
    library = C.CDLL(str(directory/'check.dylib'))
    library.symbol.argtypes = [C.c_char_p,C.c_uint64]
    library.install.argtypes = [C.c_uint64,C.c_size_t,C.c_int,C.c_size_t]
    library.install.restype = C.c_bool
    library.setRestoreFailures.argtypes = [C.c_int, C.c_size_t]
    library.setRestoreFailures.restype = None
    library.setResourcesReady.argtypes = [C.c_bool]
    library.setResourcesReady.restype = None
    library.setBlitCopyReady.argtypes = [C.c_bool]
    library.setBlitCopyReady.restype = None
    library.acceleratorReady.argtypes = []
    library.acceleratorReady.restype = C.c_bool
    library.replayTarget.argtypes = []
    library.replayTarget.restype = C.c_size_t
    library.blitPublication.argtypes = []
    library.blitPublication.restype = C.c_int
    library.writes.argtypes = []
    library.writes.restype = C.c_int
    library.rollbackFailed.argtypes = []
    library.rollbackFailed.restype = C.c_bool
    library.rollbackPublication.argtypes = []
    library.rollbackPublication.restype = C.c_int
    library.readinessPublication.argtypes = []
    library.readinessPublication.restype = C.c_int
    if native:
        for path in ('render', 'compute'):
            getattr(library, path).argtypes = [C.c_void_p] * 4

    def configured():
        image = Image(donor_data) if native else RollbackImage()
        for name, offset in image.symbols.items():
            library.symbol(name.encode(),image.base+offset)
        return image

    if mutation in {None, 'early_install'}:
        for prerequisite in (library.setResourcesReady, library.setBlitCopyReady):
            image = configured()
            before = bytes(image.mem)
            prerequisite(False)
            assert not library.install(image.base, len(image.mem), 0, 0)
            assert not library.writes() and image.mem[:] == before, (
                'WEX_HEAP_EARLY_WRITE', library.writes(),
            )
            prerequisite(True)

    if mutation in {None, 'publish_rejected_replay'}:
        admitted = configured()
        assert library.install(admitted.base, len(admitted.mem), 0, 0)
        assert library.acceleratorReady() and library.blitPublication() == 1
        assert library.replayTarget() == admitted.base + 0x5adac

        blocked = configured()
        library.setRestoreFailures(2, 0)
        assert not library.install(blocked.base, len(blocked.mem), 2, 0)
        assert library.rollbackFailed()
        assert not library.acceleratorReady() and library.blitPublication() == 0
        assert library.replayTarget() == 0, ('WEX_HEAP_REJECTED_REPLAY', library.replayTarget())
        library.setRestoreFailures(0, 0)

    # Each guarded byte, either missing symbol, insufficient image and both
    # pre-write and post-write failures must preserve the entire input image.
    for site, length in ((0x500c1,10),(0x6c407,9)):
        for byte in range(length):
            image = configured()
            image.mem[site+byte] ^= 1
            before = bytes(image.mem)
            assert not library.install(image.base,len(image.mem),0,False)
            assert image.mem[:] == before
    for symbol in (name for name in image.symbols if 'Functions7execute' in name and ('Render' in name or 'Compute' in name)):
        image = configured()
        library.symbol(symbol.encode(),0)
        before = bytes(image.mem)
        assert not library.install(image.base,len(image.mem),0,False)
        assert image.mem[:] == before
    image = configured()
    before = bytes(image.mem)
    assert not library.install(image.base,0x6c44a,0,False)
    assert image.mem[:] == before
    for fail, length in ((1, 10), (2, 9)):
        for failed_bytes in range(length + 1):
            image = configured()
            before = bytes(image.mem)
            assert not library.install(image.base,len(image.mem),fail,failed_bytes)
            assert image.mem[:] == before, ('WEX_HEAP_ROLLBACK',fail,failed_bytes)
    # Failures during either restore may leave a partially restored instruction.
    # The other site must still be restored and admission must stay closed.
    if mutation in {None, 'lost_rollback_publication'}:
        for failed_bytes, unrestored_site in ((0, 0x500c1), (9, 0x6c407)):
            for failures in (1, 2):
                image = configured()
                before = bytes(image.mem)
                library.setRestoreFailures(failures, 2)
                assert not library.install(image.base, len(image.mem), 2, failed_bytes)
                assert library.rollbackFailed() == (failures == 2), (
                    'WEX_HEAP_RESTORE_STATUS', failed_bytes, failures,
                )
                assert (library.readinessPublication(), library.rollbackPublication()) == (
                    0, int(failures == 2),
                ), ('WEX_HEAP_RESTORE_PUBLICATION', failed_bytes, failures)
                changed = {i for i, (a, b) in enumerate(zip(before, image.mem[:])) if a != b}
                if failures == 2:
                    assert changed and changed <= set(range(unrestored_site + 2, unrestored_site + 8))
                else:
                    assert not changed
                library.setRestoreFailures(0, 0)
    print('PASS complete guards and transactional rollback')

    for patched in ((False, True) if native else ()):
        for path in ('render','compute'):
            image = configured()
            before = bytes(image.mem)
            if patched:
                assert library.install(image.base,len(image.mem),0,False)
                assert (library.readinessPublication(), library.rollbackPublication()) == (1, 0)
                changed = {i for i,(a,b) in enumerate(zip(before,image.mem[:])) if a!=b}
                assert changed <= set(range(0x500c1,0x500c9)) | set(range(0x6c407,0x6c40e))
                assert changed
            calls = []
            replay = image.callback(None,(),lambda calls=calls: calls.append(('replay',)))
            resolve = image.callback(C.c_bool,(C.c_void_p,C.c_void_p),
                lambda resource,entry,calls=calls: calls.append(('resolve',resource,entry)) or True)
            # The donor has four local copies with the same symbol name.
            image.symbols['__ZN19IGAccelCommandQueue19replayKernelCommandEb'] = 0x53910 if path=='render' else 0x6d474
            image.override('__ZN19IGAccelCommandQueue19replayKernelCommandEb',replay)
            image.override('__ZN15IGAccelResource18submitDepthResolveEPNS_17ResourceInfoEntryER16IntelAcceleratorP11IGAccelTask17EIntelResolveTypehhtt',resolve)
            # Return from the selected native block through the shim epilogue.
            stop = 0x50115 if path=='render' else 0x6c44a
            epilogue = bytes.fromhex('4883c428415f415e415d415c5b5dc3')
            image.mem[stop:stop+len(epilogue)] = epilogue
            resource, entry, frame, container = [C.create_string_buffer(n) for n in (0x400,0x100,0x800,0x20)]
            frame_base = address(frame)+0x200
            put(frame,0x200-0x88,address(container))
            put(frame,0x200-0x78,address(container))
            put(frame,0x200-0x40,address(resource))
            put(frame,0x200+0x100+0x14,1,'I')
            for parent in (0,0x4000):
                for selected in (0,0x8000):
                    for dirty in (False,True):
                        calls.clear()
                        put(resource,0x19c,parent,'I')
                        put(entry,0x1c,selected,'I')
                        put(entry,0x4c,int(dirty),'I')
                        start = 0x500b5 if path=='render' else 0x6c3e2
                        getattr(library,path)(image.base+start,address(resource),address(entry),frame_base)
                        expected = bool(dirty and (selected if patched else parent))
                        assert calls == ([('replay',),('resolve',address(resource),address(entry))] if expected else []), ('WEX_HEAP_SELECTED_ENTRY',patched,path,parent,selected,dirty,calls)
            print('PASS native selected-entry dirty/replay/resolve',path,'patched',patched)

# For the native replay, subprocesses continue to use the exact verified bytes.
if mutation is None:
    with tempfile.TemporaryDirectory(prefix='wex-heap-mutants-') as tmp:
        fixture_input = '--rollback-fixture'
        cases = [
            ('omit_rollback', 'WEX_HEAP_ROLLBACK'),
            ('reject_partial_restore', 'WEX_HEAP_ROLLBACK'),
            ('lost_rollback_publication', 'WEX_HEAP_RESTORE_PUBLICATION'),
            ('early_install', 'WEX_HEAP_EARLY_WRITE'),
            ('publish_rejected_replay', 'WEX_HEAP_REJECTED_REPLAY'),
        ]
        if native:
            verified = Path(tmp) / 'verified-donor'
            verified.write_bytes(donor_data)
            fixture_input = str(verified)
            changed_donor = Path(tmp) / 'changed-donor'
            changed_donor.write_bytes(donor_data[:-1] + bytes([donor_data[-1] ^ 1]))
            result = subprocess.run(
                [sys.executable, '-O', str(Path(__file__).resolve()), str(changed_donor)],
                capture_output=True, text=True, check=False,
            )
            if result.returncode != 1 or result.stderr.strip() != 'Unqualified heap donor digest':
                raise AssertionError(('WEX_HEAP_DIGEST', result.returncode, result.stderr))
            print('DETECTED changed_donor')
            cases += [
                ('render_parent', 'WEX_HEAP_SELECTED_ENTRY'),
                ('compute_parent', 'WEX_HEAP_SELECTED_ENTRY'),
                ('wrong_entry_field', 'WEX_HEAP_SELECTED_ENTRY'),
            ]
        for mutant, marker in cases:
            result = subprocess.run(
                [sys.executable, str(Path(__file__).resolve()), fixture_input, mutant],
                capture_output=True, text=True, check=False,
            )
            last = result.stderr.strip().splitlines()[-1:]
            assert result.returncode == 1 and last and last[0].startswith('AssertionError: (\''+marker+'\','), (mutant,result.returncode,result.stderr)
            print('DETECTED', mutant)
