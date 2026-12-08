"""Replay the pinned Tahoe CCS0 diagnostic dispatch with modeled ForceWake and MMIO."""
import ctypes as c
import hashlib
from pathlib import Path
import platform
import subprocess
import sys
import tempfile

from native_macho import Image, address, put


if platform.machine() != "x86_64" or not __debug__:
    raise SystemExit("CCS0 replay requires x86_64 Python with assertions enabled")

with Path(sys.argv[1]).open("rb") as donor:
    data = donor.read(4 * 1024 * 1024 + 1)
if hashlib.sha256(data).hexdigest() != "6c8ab6cce50b9529679ee4fdf5b1c37d091677d945076f41cb4b7f8196c51449":
    raise SystemExit("Unqualified Tahoe accelerator digest")

symbol = "__ZN16IntelAccelerator17gatherKeyRingDataE10IGHwCsType"
call_site = 0x2E44C
harness = r'''
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "kern_tgl_ccs0_forcewake.inc"
struct Patcher {
    enum class Error {NoError, Write};
    Error error {Error::NoError};
    uintptr_t symbol;
    int mode, writes {};
    template<class T> T solveSymbol(size_t, const char *, uintptr_t, size_t) {return symbol;}
    void clearError() {error=Error::NoError;}
    Error getError() {return error;}
    void routeBlock(uintptr_t target, uint8_t *input, size_t count) {
        ++writes;
        if (mode && (writes==1 || mode==3)) error=Error::Write;
        if (writes==1 ? mode!=1 : mode!=3) memcpy(reinterpret_cast<void *>(target), input, count);
    }
};
struct IORegistryEntry {
    int ready = -1;
    int rollbackFailed = -1;
    static IORegistryEntry *getRegistryRoot() {
        static IORegistryEntry root;
        return &root;
    }
    void setProperty(const char *name, bool value) {
        if (!strcmp(name, "TGLCCS0DiagnosticWakeReady")) ready = value;
        if (!strcmp(name, "TGLCCS0DiagnosticWakeRollbackFailed")) rollbackFailed = value;
    }
};
extern "C" int install(uintptr_t image, size_t size, uintptr_t symbol, bool eligible, int mode) {
    Patcher patcher {Patcher::Error::NoError, symbol, mode};
    const auto result = TGLCCS0ForceWake::install(patcher, 0, image, size, eligible);
    return (patcher.writes<<8)|static_cast<int>(result);
}
extern "C" bool admit(uintptr_t address, size_t size, uintptr_t symbol, int mode,
                      bool candidateReady, bool tahoeTrialScope, uint32_t identity,
                      bool overrideDevice, int *result) {
    const size_t index = 0;
    Patcher patcher {Patcher::Error::NoError, symbol, mode};
    struct {
        uint32_t identity;
        bool overrideDevice;
        bool overridden() const { return overrideDevice; }
    } xeProfile {identity, overrideDevice};
    auto *registry = IORegistryEntry::getRegistryRoot();
    *registry = {};
    uintptr_t tglMTLBlitReplay = address + 0x5ADAC;
    bool tglAcceleratorReady = true;
    PRODUCTION_ADMISSION
    result[0] = patcher.writes;
    result[1] = registry->ready;
    result[2] = registry->rollbackFailed;
    result[3] = tglMTLBlitReplay == address + 0x5ADAC;
    return tglAcceleratorReady;
}
'''

root = Path(__file__).resolve().parents[1]
kernel = (root / "WhateverXe" / "kern_xe.cpp").read_text()
start = kernel.index("const auto ccs0Wake = TGLCCS0ForceWake::install(")
end = kernel.index("tglAcceleratorReady = candidateReady;", start) + len("tglAcceleratorReady = candidateReady;")
harness = harness.replace("PRODUCTION_ADMISSION", kernel[start:end])
with tempfile.TemporaryDirectory(prefix="xe-ccs0-wake-") as directory:
    source = Path(directory) / "test.cpp"
    library = Path(directory) / "test.so"
    source.write_text(harness)
    subprocess.run(["clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
                    "-I" + str(root / "WhateverXe"), str(source), "-o", str(library)], check=True)
    compiled = c.CDLL(str(library))
    install = compiled.install
    install.argtypes = [c.c_size_t, c.c_size_t, c.c_size_t, c.c_bool, c.c_int]
    install.restype = c.c_int
    admit = compiled.admit
    admit.argtypes = [c.c_size_t, c.c_size_t, c.c_size_t, c.c_int, c.c_bool,
                      c.c_bool, c.c_uint32, c.c_bool, c.POINTER(c.c_int)]
    admit.restype = c.c_bool

    def admission(mode=0, *, ready=True, tahoe_host=True, identity=0x46A38086, overridden=False):
        candidate = Image(data)
        effects = (c.c_int * 4)()
        admitted = admit(candidate.base, len(candidate.mem), candidate.ptr(symbol), mode,
                         ready, tahoe_host, identity, overridden, effects)
        return admitted, tuple(effects)

    assert admission(3) == (False, (2, 0, 1, 0)), "failed restore is visible and blocks admission"
    assert admission() == (True, (1, 1, 0, 1)), "CCS0 install and publish"
    assert admission(ready=False) == (False, (0, 0, 0, 0))
    assert admission(tahoe_host=False) == (True, (0, 0, 0, 1))
    assert admission(identity=0x46A68086) == (True, (0, 0, 0, 1))
    assert admission(overridden=True) == (True, (0, 0, 0, 1))
    assert admission(2) == (True, (2, 0, 0, 1)), "restore permits native fallback"

    image = Image(data)
    base = image.base
    length = len(image.mem)
    entry = image.ptr(symbol)
    assert entry - base == 0x2DBAC

    wakes = []
    bzero = image.callback(None, (c.c_void_p, c.c_size_t), lambda ptr, n: c.memset(ptr, 0, n))
    wake = image.callback(None, (c.c_void_p, c.c_bool, c.c_uint32),
                          lambda _, enable, domain: wakes.append((enable, domain)))
    image.link(bindings={"_bzero": bzero})
    image.override("__ZN16IntelAccelerator13SafeForceWakeEbj", wake)
    gather = image.function(symbol, c.c_bool, c.c_void_p, c.c_uint32)

    def run(engine):
        wakes.clear()
        accelerator = c.create_string_buffer(0x3000)
        bar = c.create_string_buffer(0x200000)
        put(accelerator, 0x1240, address(bar))
        return gather(accelerator, engine), wakes.copy()

    assert run(1) == (True, [(False, 4)])
    assert run(0) == (True, [(True, 1), (False, 1)])
    assert run(4) == (False, [])
    assert install(base, length, entry, False, 0) == 0
    assert install(base, 0x43960, entry, True, 0) == 0
    assert install(base, length, entry + 1, True, 0) == 0
    for offset in (0x2DBAC, 0x2DBC1, 0x2DBE9, 0x2E3D1, 0x2E414, 0x2E431,
                   0x2E438, 0x2E44D, 0x4395F):
        original = image.mem[offset]
        try:
            image.mem[offset] = original ^ 1
            assert install(base, length, entry, True, 0) == 0, hex(offset)
        finally:
            image.mem[offset] = original
    assert install(base, length, entry, True, 1) == 0x100
    assert install(base, length, entry, True, 2) == 0x200
    assert image.mem[call_site] == 0x89 and run(1) == (True, [(False, 4)])
    failed = Image(data)
    assert install(failed.base, len(failed.mem), failed.ptr(symbol), True, 3) == 0x202

    table = image.mem[0x2E448:0x2E460]
    assert install(base, length, entry, True, 0) == 0x101
    assert image.mem[0x2E448:0x2E460] == table[:4] + bytes([0xF0]) + table[5:]
    assert run(1) == (False, [])
    assert run(0) == (True, [(True, 1), (False, 1)])
    assert run(4) == (False, [])
    assert run(7) == (False, [])

print("PASS: pinned Tahoe dispatch, native ForceWake calls, install rejection and rollback")
