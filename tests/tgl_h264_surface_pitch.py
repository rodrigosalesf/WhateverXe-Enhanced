"""Pinned Tahoe producer audit and native Intel sideband/store replay for issue #235."""

import ctypes as C
import hashlib
from pathlib import Path
import platform
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

from native_macho import Image, address, get, put

ROOT = Path(__file__).resolve().parents[1]
SYMBOL = "__ZN19IGAccelVideoContext29patch_codechal_command_bufferER24IOAccelCommandStreamInfoPj"
ACCELERATOR_SHA256 = "6c8ab6cce50b9529679ee4fdf5b1c37d091677d945076f41cb4b7f8196c51449"
VA_SHA256 = "3eb19591d8b00c84771f3055f33c4765c33916bf56ea203283de9e6fe2a1cffd"
DCD = 0xDEADCAFE
P = C.c_void_p
U = C.c_uint32
Q = C.c_uint64

SHIM = r"""
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "kern_wxge_surface_pitch_receipt.hpp"

struct KernelPatcher {
    struct KextInfo {};
    struct LookupPatch {
        KextInfo *kext;
        const uint8_t *find, *replace;
        size_t size, count;
    };
    enum class Error {NoError, MemoryProtection};
    Error error {};
    bool wrongSymbol {};
    unsigned mode {}, writes {};
    uintptr_t solveSymbol(size_t, const char *name, uintptr_t address, size_t) {
        const char *symbol = "__ZN19IGAccelVideoContext29patch_codechal_command_bufferER24IOAccelCommandStreamInfoPj";
        return !wrongSymbol && !strcmp(name, symbol) ? address + 0x77a6e : 0;
    }
    void clearError() { error = Error::NoError; }
    Error getError() const { return error; }
    void routeBlock(uintptr_t site, const uint8_t *bytes, size_t size) {
        ++writes;
        auto *dst = reinterpret_cast<void *>(site);
        if (mode && writes == 1) {
            if (mode != 3) memcpy(dst, bytes, mode == 4 ? size : 7);
            error = Error::MemoryProtection;
        } else if (mode == 2) {
            memcpy(dst, bytes, 3);
            error = Error::MemoryProtection;
        } else {
            memcpy(dst, bytes, size);
        }
    }
    void applyLookupPatch(const LookupPatch *patch, uint8_t *site, size_t length) {
        if (patch->kext && length == patch->size + 1 && patch->count == 1 &&
            !memcmp(site, patch->find, patch->size))
            routeBlock(reinterpret_cast<uintptr_t>(site), patch->replace, patch->size);
    }
};

#include "kern_tgl_h264_surface_pitch.inc"

extern "C" void reset() { TGLH264SurfacePitch::resume = 0; }

extern "C" unsigned install(uintptr_t address, size_t size, bool enable, uint32_t pci,
                            bool wrongSymbol, unsigned mode, unsigned *writes) {
    KernelPatcher patcher;
    KernelPatcher::KextInfo graphics;
    patcher.wrongSymbol = wrongSymbol;
    patcher.mode = mode;
    const auto status = TGLH264SurfacePitch::install(patcher, &graphics, 0, address, size, enable, pci);
    *writes = patcher.writes;
    return static_cast<unsigned>(status);
}

namespace XELP {
enum class OS {Tahoe, Other};
OS kernelOS(OS version) { return version; }
}

static unsigned properties;
static WXGESurfacePitch::Receipt observedReceipt;
void WXGESurfacePitch::publish(bool requested, State state, uint32_t physicalPCI) {
    observedReceipt = encode(requested, state, physicalPCI, Configuration::Release,
                             "0123456789012345678901234567890123456789");
}

extern "C" const uint8_t *surfacePitchReceipt() { return observedReceipt.bytes; }

struct IORegistryEntry {
    static IORegistryEntry *getRegistryRoot() {
        static IORegistryEntry root;
        return &root;
    }
    void setProperty(const char *name, bool value) {
        if (!strcmp(name, "TGLH264SurfacePitchReady")) properties |= value ? 1U : 4U;
        if (!strcmp(name, "TGLH264SurfacePitchRollbackFailed")) properties |= value ? 2U : 8U;
    }
};

extern "C" unsigned admission(uintptr_t address, size_t size, bool requested,
                              bool tahoe, bool overridden, bool candidateReady,
                              unsigned mode) {
    KernelPatcher patcher;
    KernelPatcher::KextInfo graphics;
    auto *currentGraphics = &graphics;
    patcher.mode = mode;
    size_t index = 0;
    const auto version = tahoe ? XELP::OS::Tahoe : XELP::OS::Other;
    const struct Profile {
        uint32_t identity = 0x46A38086;
        bool override;
        bool overridden() const { return override; }
    } xeProfile {0x46A38086, overridden};
    const auto checkKernelArgument = [requested](const char *arg) {
        return requested && !strcmp(arg, "-wex-h264-pitch-fix");
    };
    properties = 0;
    observedReceipt = {};
    // ADMISSION
    return properties | (candidateReady ? 16U : 0U) | (patcher.writes << 8);
}
"""


def checked_bytes(path, expected):
    data = Path(path).read_bytes()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError(f"unqualified SHA-256 for {path}")
    return data


def audit_producer(data):
    # These windows independently locate the duplicate store, the PatchList
    # selector, and the type/op/shift/left/target-DW used by the MEDIA producer.
    windows = {
        0x5F04B: "81e20700e0ff09c2895108",
        0x5F1F8: "f64770010f8407010000",
        0x5F224: "c78504ffffff1e000000c78518ffffff01000000",
        0x5F248: "c78514ffffff00000000c78510ffffff03000000",
        0x5F263: "480508000000488985e8feffffc785f0feffff02000000",
        0x5F32C: "81e20700e0ff09ca895008",
    }
    for offset, encoding in windows.items():
        expected = bytes.fromhex(encoding)
        assert data[offset:offset + len(expected)] == expected, hex(offset)


def replay(image, records, pitch=1920, out_length=64, sideband_length=None, resource=True):
    obj, table, info, sideband, output = (
        C.create_string_buffer(size) for size in (0x630, 0xB80, 64, 4 + 20 * (len(records) + 1), 64)
    )
    for offset in range(0, len(output), 4):
        put(output, offset, DCD, "I")
    lookups = []

    def lookup(_, _info, handle, _allocation, gpu_va, resource_pitch, writable):
        lookups.append((handle, writable))
        gpu_va[0] = 0x100
        resource_pitch[0] = pitch
        return resource

    binding = image.callback(C.c_bool, (P, P, U, C.POINTER(P), C.POINTER(Q), C.POINTER(U), C.c_int), lookup)
    put(table, 0xB78, binding)
    put(obj, 0, address(table))
    if sideband_length is None:
        sideband_length = len(sideband)
    put(obj, 0x628, address(sideband) + sideband_length)
    put(info, 0, address(output))
    put(info, 8, address(output) + out_length)
    put(info, 0x3C, 1, "B")
    for index, (header, base) in enumerate(records):
        offset = 4 + index * 20
        put(sideband, offset, header, "I")
        put(sideband, offset + 4, 0x24, "I")
        put(sideband, offset + 8, base, "I")
    before = bytes(sideband)
    image.function(SYMBOL, None, P, P, P)(obj, info, sideband)
    assert bytes(sideband) == before, "native sideband input changed"
    return tuple(get(output, offset) for offset in range(0, len(output), 4)), get(info, 0x3C, "B"), lookups


def apply(library, image, enabled=True, pci=0x46A38086, length=None, wrong_symbol=False, mode=0):
    writes = C.c_uint()
    result = library.install(image.base, len(image.data) if length is None else length, enabled, pci,
                             wrong_symbol, mode, C.byref(writes))
    return result, writes.value


def qualify_installer(library, data):
    cases = (
        ({"enabled": False}, (0, 0)),
        ({"pci": 0x9A498086}, (0, 0)),
        ({"length": 0x77E3F}, (0, 0)),
        ({"wrong_symbol": True}, (0, 0)),
        ({"mode": 1}, (0, 2)),
        ({"mode": 2}, (2, 3)),
        ({"mode": 3}, (0, 1)),
        ({"mode": 4}, (0, 2)),
    )
    for settings, expected in cases:
        library.reset()
        image = Image(data)
        before = image.mem[0x77D13:0x77D21]
        assert apply(library, image, **settings) == expected, settings
        if expected[0] == 0:
            assert image.mem[0x77D13:0x77D21] == before, settings
        if settings.get("mode") == 2:
            assert apply(library, image) == (2, 0)
    for offset in (0x77AC6, 0x77BD2, 0x77C53, 0x77CE2, 0x77D0D, 0x77D13, 0x77D21, 0x77D5A, 0x77E28):
        library.reset()
        image = Image(data)
        image.mem[offset] ^= 1
        assert apply(library, image) == (0, 0), hex(offset)
    for pci in (0x46A38086, 0x46808086):
        library.reset()
        image = Image(data)
        other = Image(data)
        assert image.symbols[SYMBOL] == 0x77A6E
        assert apply(library, image, pci=pci) == (1, 1)
        assert apply(library, image, pci=pci) == (1, 0)
        assert apply(library, other, pci=pci) == (0, 0)


def qualify_admission(library, data):
    cases = (
        # request, Tahoe, override, previous admission, fault mode, old result, v1 status
        (False, True, False, True, 0, 16, None),
        (True, False, False, True, 0, 16 | 4 | 8, 2),
        (True, True, True, True, 0, 16 | 4 | 8, 2),
        (True, True, False, False, 0, 4 | 8, 2),
        (True, True, False, True, 0, 256 | 16 | 1 | 8, 3),
        (True, True, False, True, 1, 512 | 16 | 4 | 8, 5),
        (True, True, False, True, 2, 768 | 4 | 2, 4),
    )
    for *settings, expected, status in cases:
        library.reset()
        image = Image(data)
        assert library.admission(image.base, len(data), *settings) == expected, settings
        prefix = ((1, 1, status, 0x46A38086, 2) if status is not None else (0,) * 5)
        wire = b"".join(word.to_bytes(4, "little") for word in prefix)
        wire += (b"0123456789012345678901234567890123456789" if status is not None else bytes(40))
        assert C.string_at(library.surfacePitchReceipt(), 60) == wire, settings


def qualify_native(library, data):
    native = Image(data)
    patched = Image(data)
    library.reset()
    assert apply(library, patched) == (1, 1)
    header = 0x06000023  # left-by-3 SurfacePitch at destination DWORD 1
    for pitch, base in ((1920, 0x24003BFB), (3840, 0x240077FB), (1280, 0x24100003),
                        (2560, 0x24004FFB), (2048, 0x24003FFB), (4096, 0x24007FFB)):
        old, old_ok, old_lookups = replay(native, [(header, base)], pitch)
        new, new_ok, new_lookups = replay(patched, [(header, base)], pitch)
        assert old_ok == new_ok == 1 and old_lookups == new_lookups == [(0x24, 0)]
        assert old[1] == base + 8 * (pitch - 1)
        assert new[1] == 0x24000003 + 8 * (pitch - 1)
        assert old[1] != new[1] and new[:1] + new[2:] == (DCD,) * 15

    # A mixed list contains an affected MEDIA DW2, already clear MFX DW3,
    # right shift, another left shift, another opcode and a producer-fixed DW2.
    records = [
        (header, 0x24003BFB),
        (0x06000043, 0x48000003),
        (0x46000063, 0x24003BFB),
        (0x04000083, 0x24003BFB),
        (0x060000AF, 0x24003BFB),
        (0x060000C3, 0x24000003),
    ]
    old, ok, lookups = replay(native, records)
    new, patched_ok, patched_lookups = replay(patched, records)
    assert ok == patched_ok == 1 and lookups == patched_lookups == [(0x24, 0)] * len(records)
    assert new[1] == 0x24003BFB and old[1] == 0x240077F3
    assert old[:1] + old[2:] == new[:1] + new[2:]
    assert new[2] == 0x48003BFB and new[6] == 0x24003BFB

    for settings in ({"out_length": 4}, {"sideband_length": 23}, {"resource": False}):
        original = replay(native, [(header, 0x24003BFB)], **settings)
        fixed = replay(patched, [(header, 0x24003BFB)], **settings)
        assert original == fixed and original[0] == (DCD,) * 16, settings
    print("PASS pinned native store: duplicate pitch corrected, other records and native rejection preserved")


def main():
    if sys.flags.optimize or platform.machine() != "x86_64":
        raise SystemExit("requires x86_64 Python with assertions enabled")
    data = checked_bytes(sys.argv[1], ACCELERATOR_SHA256)
    audit_producer(checked_bytes(sys.argv[2], VA_SHA256))
    driver = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
    admission = re.search(r'if \(checkKernelArgument\("-wex-h264-pitch-fix"\)\) \{.*?\n {12}\}', driver, re.S)
    assert admission is not None, "missing SurfacePitch activation at accelerator admission"
    with TemporaryDirectory(prefix="wex-h264-pitch-") as temporary:
        source = Path(temporary) / "shim.cpp"
        binary = Path(temporary) / "shim.so"
        source.write_text(SHIM.replace("// ADMISSION", admission[0]))
        subprocess.run([
            "clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
            "-I", str(ROOT / "WhateverXe"), str(source), "-o", str(binary),
        ], check=True)
        library = C.CDLL(str(binary))
        library.install.argtypes = (C.c_size_t, C.c_size_t, C.c_bool, U, C.c_bool, C.c_uint, C.POINTER(C.c_uint))
        library.install.restype = C.c_uint
        library.admission.argtypes = (C.c_size_t, C.c_size_t, C.c_bool, C.c_bool, C.c_bool, C.c_bool, C.c_uint)
        library.admission.restype = C.c_uint
        library.surfacePitchReceipt.restype = P
        qualify_installer(library, data)
        qualify_admission(library, data)
        qualify_native(library, data)


if __name__ == "__main__":
    main()
