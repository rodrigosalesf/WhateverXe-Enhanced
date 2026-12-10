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
#include "kern_xelp_platform.hpp"
#include "kern_tgl_ccs0_forcewake.inc"
struct Patcher {
    enum class Error {NoError, Write};
    Error error {Error::NoError};
    uintptr_t symbol;
    int mode, failAt, writes {};
    size_t rejectSymbol {};
    size_t solves {};
    template<class T> T solveSymbol(size_t, const char *name, uintptr_t image, size_t) {
        if (++solves == rejectSymbol)
            return 0;
        if (!strcmp(name, "__ZN16IntelAccelerator17gatherKeyRingDataE10IGHwCsType"))
            return symbol;
        if (!strcmp(name, "__ZN16IntelAccelerator15encodeDebugInfoE15IGTimeoutReason"))
            return image + 0x2E460;
        if (!strcmp(name, "__ZN20IGHardwareRingBuffer14doHangAnalysisEv"))
            return image + 0x438C6;
        return 0;
    }
    void clearError() {error=Error::NoError;}
    Error getError() {return error;}
    void routeBlock(uintptr_t target, const uint8_t *input, size_t count) {
        ++writes;
        if (mode == 3 && writes == failAt + 1) {
            error = Error::Write;
            return;
        }
        if (mode && writes == failAt) {
            if (mode != 4)
                error = Error::Write;
            if (mode == 1 || mode == 4)
                return;
            memcpy(reinterpret_cast<void *>(target), input, count == 1 ? 1 : count / 2);
            return;
        }
        memcpy(reinterpret_cast<void *>(target), input, count);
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
extern "C" int install(uintptr_t image, size_t size, uintptr_t symbol, bool eligible, int mode, int failAt, size_t rejectSymbol) {
    Patcher patcher {Patcher::Error::NoError, symbol, mode, failAt, 0, rejectSymbol};
    const auto result = TGLCCS0ForceWake::install(patcher, 0, image, size, eligible);
    return (patcher.writes<<8)|static_cast<int>(result);
}
extern "C" bool admit(uintptr_t address, size_t size, uintptr_t symbol, int mode,
                      bool candidateReady, bool tahoeTrialScope, uint32_t identity,
                      bool overrideDevice, uint32_t revision, int *result) {
    const size_t index = 0;
    Patcher patcher {Patcher::Error::NoError, symbol, mode, 3};
    const auto xeProfile = XELP::identify(identity, revision, overrideDevice ? 0x9A498086U : identity);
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
    compiled.install.argtypes = [c.c_size_t, c.c_size_t, c.c_size_t, c.c_bool, c.c_int, c.c_int, c.c_size_t]
    compiled.install.restype = c.c_int

    def install(base, size, entry, eligible, mode=0, fail_at=1, reject_symbol=0):
        return compiled.install(base, size, entry, eligible, mode, fail_at, reject_symbol)
    admit = compiled.admit
    admit.argtypes = [c.c_size_t, c.c_size_t, c.c_size_t, c.c_int, c.c_bool,
                      c.c_bool, c.c_uint32, c.c_bool, c.c_uint32, c.POINTER(c.c_int)]
    admit.restype = c.c_bool

    def admission(mode=0, *, ready=True, tahoe_host=True, identity=0x46A38086, overridden=False, revision=0):
        candidate = Image(data)
        effects = (c.c_int * 4)()
        admitted = admit(candidate.base, len(candidate.mem), candidate.ptr(symbol), mode,
                         ready, tahoe_host, identity, overridden, revision, effects)
        return admitted, tuple(effects)

    assert admission(3) == (False, (6, 0, 1, 0)), "failed restore is visible and blocks admission"
    assert admission() == (True, (6, 1, 0, 1)), "CCS0 install and publish"
    assert admission(ready=False) == (False, (0, 0, 0, 0))
    assert admission(tahoe_host=False) == (True, (0, 0, 0, 1))
    assert admission(identity=0x46A68086) == (True, (0, 0, 0, 1))
    assert admission(revision=0x100) == (True, (0, 0, 0, 1))
    assert admission(overridden=True) == (True, (0, 0, 0, 1))
    assert admission(2) == (True, (6, 0, 0, 1)), "restore permits native fallback"

    image = Image(data)
    base = image.base
    length = len(image.mem)
    entry = image.ptr(symbol)
    assert entry - base == 0x2DBAC

    wakes = []
    bzero = image.callback(None, (c.c_void_p, c.c_size_t), lambda ptr, n: c.memset(ptr, 0, n))
    wake = image.callback(None, (c.c_void_p, c.c_bool, c.c_uint32),
                          lambda _, enable, domain: wakes.append((enable, domain)))
    triage = []
    registry = c.create_string_buffer(8)
    registry_vtable = c.create_string_buffer(0x278)
    put(registry, 0, address(registry_vtable))
    put(registry_vtable, 0x28, image.callback(None, (c.c_void_p,), lambda _: None))
    put(registry_vtable, 0x270, image.callback(
        None, (c.c_void_p, c.c_char_p, c.c_char_p),
        lambda _, key, value: triage.append((key, value))))
    lookup = image.callback(c.c_void_p, (c.c_void_p, c.c_void_p), lambda *_: address(registry))
    canary = c.c_uint64(0xABCDEF)

    def snprintf(buffer, capacity, fmt, first, second, third):
        fields = (first, second, third) if fmt == b"%x %lx %lx" else (first,)
        digits = b" ".join(format(word, "x").encode() for word in fields)
        if fmt == b" %x":
            digits = b" " + digits
        c.memmove(buffer, digits[:capacity - 1] + b"\0", min(capacity, len(digits) + 1))
        return len(digits)

    image.link(bindings={
        "_bzero": bzero,
        "___stack_chk_guard": c.addressof(canary),
        "_snprintf": image.callback(
            c.c_int, (c.c_void_p, c.c_size_t, c.c_char_p, c.c_uint32, c.c_uint64, c.c_uint64),
            snprintf),
        "__ZN9IOService12nameMatchingEPKcP12OSDictionary": lookup,
        "__ZN9IOService19copyMatchingServiceEP12OSDictionary": lookup,
    })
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
                   0x2E438, 0x2E44D, 0x2E460, 0x2E46D, 0x2E488, 0x2E4AB, 0x2E4FE, 0x2E55B,
                   0x2E522, 0x2E565, 0x2E590, 0x2E5F2, 0x2E5F9, 0x4395F):
        original = image.mem[offset]
        try:
            image.mem[offset] = original ^ 1
            assert install(base, length, entry, True, 0) == 0, hex(offset)
        finally:
            image.mem[offset] = original
    # The header advertises 0x20 GuC bytes and, on RCS success, 0x108 RCS
    # bytes. A changed native loop bound would make that report inconsistent.
    accepted_drift = []
    for offset, label in ((0x2E558, "GuC word count"), (0x2E58D, "RCS word count")):
        incompatible = Image(data)
        incompatible.mem[offset] ^= 1
        if install(incompatible.base, len(incompatible.mem), incompatible.ptr(symbol), True) != 0:
            accepted_drift.append(label)
    assert not accepted_drift, accepted_drift
    for rejected in (1, 2, 3):
        assert install(base, length, entry, True, reject_symbol=rejected) == 0
    for fail_at in range(1, 7):
        original = image.mem[0x2E448:0x2E604]
        for mode in (1, 2, 4):
            result = install(base, length, entry, True, mode, fail_at)
            assert result & 0xFF == 0, (mode, fail_at, hex(result))
            assert image.mem[0x2E448:0x2E604] == original, (mode, fail_at)
    assert run(1) == (True, [(False, 4)])
    failed = Image(data)
    assert install(failed.base, len(failed.mem), failed.ptr(symbol), True, 3, 6) == 0xC02

    table = image.mem[0x2E448:0x2E460]
    assert install(base, length, entry, True, 0) == 0x601
    assert install(base, length, entry, True) == 1
    assert image.mem[0x2E448:0x2E460] == table[:4] + bytes([0xF0]) + table[5:]
    assert run(1) == (False, [])
    assert run(0) == (True, [(True, 1), (False, 1)])
    assert run(4) == (False, [])
    assert run(7) == (False, [])
    assert not gather(c.create_string_buffer(0x3000), 1), "CCS0 must return without even a BAR mapping"

    encode = image.function("__ZN16IntelAccelerator15encodeDebugInfoE15IGTimeoutReason",
                            None, c.c_void_p, c.c_uint32)
    hang_analysis = image.function("__ZN20IGHardwareRingBuffer14doHangAnalysisEv", None, c.c_void_p)
    accelerator = c.create_string_buffer(0x3000)
    bar = c.create_string_buffer(0x200000)
    put(accelerator, 0x1240, address(bar))
    put(bar, 0xC184, 0xCAFE, "I")
    put(bar, 0x2034, 0x1234, "I")
    put(bar, 0xCEB8, 0x5678, "I")
    put(accelerator, 0x1600, 0xBAD, "I")

    def report(mask):
        put(accelerator, 0x1300, mask)
        wakes.clear()
        triage.clear()
        encode(accelerator, 0xA)
        assert len(triage) == 1 and triage[0][0] == b"Triage"
        return [int(word, 16) for word in triage[0][1].split()]

    common = [0xA, 0x20, 0, 0xCAFE, *([0] * 7)]
    assert report(1 << 1) == common, "CCS0-only triage must omit an old RCS record"
    assert wakes == [(True, 7), (False, 7)]
    fresh = report((1 << 0) | (1 << 1) | (1 << 5))
    assert fresh[:11] == [0xA, 0x20, 0x108, *common[3:]]
    assert len(fresh) == 11 + 66 and fresh[11] == 0x1234 and fresh[11 + 39] == 0x5678
    assert wakes == [(True, 7), (False, 7), (True, 1), (False, 1), (True, 3), (False, 3)], wakes
    assert report((1 << 1) | (1 << 5)) == common, "VCS2 success cannot validate old RCS"
    assert wakes == [(True, 7), (False, 7), (True, 3), (False, 3)], wakes
    assert report(0) == common, "a previous report cannot validate the next report"

    checked_rings = []
    generated = []
    ring = c.create_string_buffer(0x900)
    power = c.create_string_buffer(8)
    power_vtable = c.create_string_buffer(0x160)
    put(power, 0, address(power_vtable))
    put(power_vtable, 0x158, image.callback(c.c_bool, (c.c_void_p, c.c_uint32), lambda *_: False))
    put(accelerator, 0x1250, address(power))
    put(ring, 0x10, address(accelerator))
    put(ring, 0x8B8, 0xA00)
    put(ring, 0x8C0, 0xA01)
    put(ring, 0x8E0, 0xA05)
    image.override("__ZN20IGHardwareRingBuffer17checkEngineStatusER14debugRegisters",
                   image.callback(None, (c.c_void_p, c.c_void_p), lambda _, record: checked_rings.append(record)))
    image.override("__ZN20IGHardwareRingBuffer15generateHangSigEv",
                   image.callback(None, (c.c_void_p,), lambda _: generated.append(True)))
    put(accelerator, 0x1300, (1 << 0) | (1 << 1) | (1 << 5))
    wakes.clear()
    hang_analysis(ring)
    assert checked_rings == [0xA00, 0xA05] and generated == [True]
    assert wakes == [(True, 1), (False, 1), (True, 3), (False, 3)], wakes

    # Force RCS itself to return the donor's unavailable status. Selection in
    # the bitmap is insufficient evidence, even after a successful report.
    image.override(symbol, image.callback(c.c_bool, (c.c_void_p, c.c_uint32), lambda *_: False))
    assert report(1) == common, "an unavailable RCS cannot validate old RCS data"

print("PASS: pinned Tahoe diagnostic consumers, ForceWake balance, admission and rollback")
