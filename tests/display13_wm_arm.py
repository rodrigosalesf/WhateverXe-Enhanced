#!/usr/bin/env python3
"""Check the production arm-update entry when a framebuffer loses its pipe."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'WhateverXe/kern_xe.cpp').read_text()
begin = source.index('void XE::display13WMArmUpdate(')
end = source.index('\n\t// Bounded, read-only color/scanout observation.', begin)
fixture = r'''
#include "kern_display13_fb_memory.hpp"
#include "kern_display13_wm.hpp"
#include "test_check.hpp"

struct IORecursiveLock { bool held {}; };
struct IOLock { bool held {}; };
struct IOService {
    struct Meta { size_t getClassSize() const { return 0x4B90; } };
    const Meta *getMetaClass() const { static Meta meta; return &meta; }
    uint8_t storage[0x4B90] {};
};
using OSObject = IOService;
IOService oldFB, nextFB;
IORecursiveLock framebufferLock;
IOLock bridgeLock;
struct Pipe {
    IOService *memoryFramebuffer {};
    unsigned wmPending {};
    bool wmCommitting {};
    uint32_t wmSurface[2] {};
};
static struct {
    Pipe pipe[3];
    IOLock *lock = &bridgeLock;
    bool watermarkFaulted {}, memoryFaulted {}, clockFaulted {}, engineEnabled = true;
    struct { struct { bool faulted {}; } state; } bridge;
    struct { bool updating {}, faulted {}; } dbuf;
    void *map = this, *access = this, *controller = this;
} display13FBPower;
static bool replaceBeforeLock, display13TraceEnabled;
static unsigned nativeCalls, observedOwnerReceipts;
void IORecursiveLockLock(IORecursiveLock *lock) {
    TEST_REQUIRE(!bridgeLock.held && !lock->held);
    if (replaceBeforeLock) {
        auto &pipe = display13FBPower.pipe[1];
        // The outgoing path was withdrawn and a peer already staged WM.
        __atomic_store_n(&pipe.memoryFramebuffer, &nextFB, __ATOMIC_RELEASE);
    }
    lock->held = true;
}
void IORecursiveLockUnlock(IORecursiveLock *lock) {
    TEST_REQUIRE(lock->held && !bridgeLock.held);
    lock->held = false;
}
void IOLockLock(IOLock *lock) {
    TEST_REQUIRE(framebufferLock.held && !lock->held);
    lock->held = true;
}
void IOLockUnlock(IOLock *lock) { TEST_REQUIRE(lock->held); lock->held = false; }
namespace TGLFBBinding { enum class Status { Complete, Unavailable }; }
auto adlnInspectPathBinding(IOService *, OSObject *, int, int) {
    struct Binding { TGLFBBinding::Status status; unsigned pipe; };
    return Binding {TGLFBBinding::Status::Unavailable, 1};
}
bool display13FBAssociations(void *, size_t, IOService *, size_t, unsigned) { return false; }
unsigned display13FBExpectedOwner(void *) { return 0; }
bool adlnWriterMappingBound() { return true; }
struct Display13FBDBUFIO {
    void *map;
    uint32_t read(uint32_t) { TEST_REQUIRE(false); return UINT32_MAX; }
};
void adlnPublishMemory(const char *, unsigned, const void *, size_t) { ++observedOwnerReceipts; }

void nativeArm(IOService *fb) {
    TEST_REQUIRE(fb == &oldFB && !bridgeLock.held);
    TEST_REQUIRE(display13FBPower.pipe[1].wmCommitting == !replaceBeforeLock);
    ++nativeCalls;
}
struct XE {
    int adlnPlatform {}, adlnOutputWiring {};
    decltype(&nativeArm) orgDisplay13WMArmUpdate = nativeArm;
    static void display13WMArmUpdate(IOService *);
};
XE instance;
XE *callbackXE = &instance;
#define FunctionCast(wrapper, original) (original)
// PRODUCTION ENTRY
    if (mutex) IORecursiveLockUnlock(mutex);
}
int main() {
    auto *mutex = &framebufferLock;
    memcpy(oldFB.storage + 0x4220, &mutex, sizeof(mutex));
    auto &pipe = display13FBPower.pipe[1];
    pipe.memoryFramebuffer = &oldFB;
    pipe.wmPending = 3;
    pipe.wmSurface[1] = 0x100000;
    replaceBeforeLock = true;
    XE::display13WMArmUpdate(&oldFB);
    TEST_REQUIRE(nativeCalls == 1 && observedOwnerReceipts == 0);
    TEST_REQUIRE(pipe.memoryFramebuffer == &nextFB && !pipe.wmCommitting);
    TEST_REQUIRE(pipe.wmPending == 3 && pipe.wmSurface[1] == 0x100000);
    TEST_REQUIRE(!framebufferLock.held && !bridgeLock.held);

    pipe.memoryFramebuffer = &oldFB;
    replaceBeforeLock = false;
    XE::display13WMArmUpdate(&oldFB);
    TEST_REQUIRE(nativeCalls == 2 && observedOwnerReceipts == 1 && pipe.wmCommitting);
    TEST_REQUIRE(!framebufferLock.held && !bridgeLock.held);
}
'''
with tempfile.TemporaryDirectory(prefix='wex-wm-arm-') as tmp:
    cpp = Path(tmp) / 'fixture.cpp'
    exe = Path(tmp) / 'fixture'
    cpp.write_text(fixture.replace('// PRODUCTION ENTRY', source[begin:end]))
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-DNDEBUG',
                    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                    '-I' + str(root / 'WhateverXe'), '-I' + str(root / 'tests'),
                    str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
