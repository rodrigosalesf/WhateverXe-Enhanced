#!/usr/bin/env python3
"""Exercise coupled IOSurface ABI writes with a modeled Lilu writer."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import checked_exec

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler")
args = parser.parse_args()
compiler = args.compiler or checked_exec.find_compiler()

source = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
installer = re.search(r"static bool tglInstallSonomaSurfaceABI\(.*?\n\}", source, re.S)[0]
harness = r"""
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using mach_vm_address_t = uintptr_t;
namespace XELPNative {
enum class SurfaceABI { Unknown, Original, Attachment6A, Attachment6E };
}
static XELPNative::SurfaceABI tglHostSurfaceABI[2];
uintptr_t tglSonomaMatrixZero, tglSonomaMatrixOne, tglSonomaMatrixOther;
void tglSonomaMatrixBridge() {}
void tglTahoeMatrixBridge() {}

void require(bool valid, const char *message) {
    if (!valid) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

// Independently transcribed from the qualified byte windows.
struct Window {
    size_t offset;
    std::vector<uint8_t> before, after;
};
using Windows = std::vector<Window>;
Windows windows(bool fb, bool tahoe) {
    if (fb)
        return {
            {0x2b5e8, {0x8b,0x80,0xa4,0,0,0}, {0x8b,0x80,0x80,0,0,0}},
            {0x3a029, {0x8b,0x50,0x0c}, {0x8b,0x50,0x10}},
        };
    const auto bridge = reinterpret_cast<uintptr_t>(tahoe ? tglTahoeMatrixBridge : tglSonomaMatrixBridge);
    std::vector<uint8_t> jump {0xff,0x25,0,0,0,0,0,0,0,0,0,0,0,0,0x90};
    std::memcpy(jump.data()+6, &bridge, sizeof(bridge));
    return {
        {0x7287d, {0x8b,0x83,0xb0,0,0,0}, {0x8b,0x83,0x98,0,0,0}},
        {0x81361, {0x8b,0x83,0xa4,0,0,0}, {0x8b,0x83,0x80,0,0,0}},
        {0x812f6, {0x8b,0x80,0xb4,0,0,0,0x85,0xc0,0x74,0x0e,0x83,0xf8,1,0x75,0x5c}, jump},
    };
}

struct KernelPatcher {
    enum class Error { NoError, Fail };
    struct KextInfo {};
    struct LookupPatch { KextInfo *kext; const uint8_t *find, *replace; size_t length, count; };
    std::vector<uint8_t> image = std::vector<uint8_t>(0x82000, 0xa5);
    const Windows &guards;
    bool framebuffer, badSymbol = false, report = true, foreign = false, disturb = false;
    unsigned writes = 0, failAt = 0, refusedRestores = 0, restores = 0;
    size_t prefix = 0;
    Error error = Error::NoError;

    KernelPatcher(const Windows &expected, bool fb) : guards(expected), framebuffer(fb) {
        for (const auto &entry : expected)
            std::memcpy(image.data()+entry.offset, entry.before.data(), entry.before.size());
    }
    uintptr_t base() const { return reinterpret_cast<uintptr_t>(image.data()); }
    Error getError() const { return error; }
    void clearError() { error = Error::NoError; }
    template<class T>
    T solveSymbol(size_t, const char *symbol, uintptr_t address, size_t) {
        if (badSymbol) return 0;
        if (framebuffer)
            return address + (std::strstr(symbol, "ValidateTransaction") ? 0x2b4ba : 0x39fba);
        return address + (std::strstr(symbol, "calculateIOSurface") ? 0x72834 : 0x80ef0);
    }
    void write(uint8_t *site, const uint8_t *replacement, size_t length) {
        ++writes;
        for (const auto &guard : guards) {
            if (site != image.data()+guard.offset) continue;
            require(length == guard.before.size(), "wrong write span");
            if (std::memcmp(replacement, guard.before.data(), length) == 0) {
                if (++restores <= refusedRestores) return;
            } else {
                require(std::memcmp(replacement, guard.after.data(), length) == 0,
                        "wrong patched instructions");
                if (writes == failAt) {
                    std::memcpy(site, replacement, prefix);
                    if (foreign) site[0] = 0xcb;
                    if (report) error = Error::Fail;
                    return;
                }
            }
            std::memcpy(site, replacement, length);
            if (disturb && site == image.data()+guards.back().offset)
                image[guards.front().offset] = 0xcb;
            return;
        }
        require(false, "write outside guarded windows");
    }
    void routeBlock(uintptr_t address, uint8_t *replacement, size_t length) {
        write(reinterpret_cast<uint8_t *>(address), replacement, length);
    }
    void applyLookupPatch(LookupPatch *patch, uint8_t *site, size_t size) {
        require(size == patch->length+1 && patch->count == 1, "unbounded patch search");
        if (std::memcmp(site, patch->find, patch->length) != 0) {
            error = Error::Fail;
            return;
        }
        write(site, patch->replace, patch->length);
    }
};
static KernelPatcher::KextInfo kextIntelTGLFb, kextIntelTGL;

INSTALLER

bool install(KernelPatcher &patcher) {
    return tglInstallSonomaSurfaceABI(patcher, 0, patcher.base(),
                                     patcher.image.size(), patcher.framebuffer);
}

int main() {
    unsigned cases = 0;
    for (auto layout : {XELPNative::SurfaceABI::Attachment6A, XELPNative::SurfaceABI::Attachment6E}) {
        for (bool fb : {false,true}) {
            tglHostSurfaceABI[fb ? 0 : 1] = layout;
            const auto guards = windows(fb, layout == XELPNative::SurfaceABI::Attachment6E);
            auto verify = [&](const KernelPatcher &patcher, bool patched) {
                for (const auto &entry : guards) {
                    const auto &expected = patched ? entry.after : entry.before;
                    require(std::memcmp(patcher.image.data()+entry.offset, expected.data(),
                                        expected.size()) == 0, "coupled window differs");
                }
            };
            KernelPatcher control(guards, fb);
            require(install(control), "valid donor refused");
            verify(control, true);
            ++cases;
            for (unsigned i=0; i<guards.size(); ++i) {
                const auto length = guards[i].before.size();
                for (size_t prefix=0; prefix<length; ++prefix) {
                    for (bool report : {false,true}) {
                        KernelPatcher failed(guards, fb);
                        failed.failAt = i+1;
                        failed.prefix = prefix;
                        failed.report = report;
                        // A silent prefix can reproduce all changed bytes. In that
                        // case exact joint readback is sufficient for admission.
                        auto partial = guards[i].before;
                        std::memcpy(partial.data(), guards[i].after.data(), prefix);
                        const bool complete = !report && partial == guards[i].after;
                        require(install(failed) == complete, "wrong partial-write admission");
                        verify(failed, complete);
                        if (!complete) {
                            require(install(failed), "fully restored donor could not retry");
                            verify(failed, true);
                        }
                        ++cases;
                    }
                }
                KernelPatcher foreign(guards, fb);
                foreign.failAt = i+1;
                foreign.foreign = true;
                require(!install(foreign), "foreign window admitted");
                require(foreign.image[guards[i].offset] == 0xcb, "foreign byte overwritten");
                for (size_t j=0; j<i; ++j) {
                    const auto &other = guards[j];
                    require(std::memcmp(foreign.image.data()+other.offset, other.before.data(),
                                        other.before.size()) == 0, "owned peer not restored");
                }
                require(!install(foreign), "foreign window admitted on retry");
                ++cases;
            }
            KernelPatcher retry(guards, fb);
            retry.failAt = 2;
            retry.refusedRestores = 1;
            require(!install(retry), "failure admitted before retry");
            verify(retry, false);
            require(retry.restores == 2, "restore was not retried exactly once");
            ++cases;
            KernelPatcher blocked(guards, fb);
            blocked.failAt = 2;
            blocked.refusedRestores = 2;
            require(!install(blocked), "irrecoverable donor admitted");
            require(blocked.restores == 2, "restore exceeded retry bound");
            require(!install(blocked), "irrecoverable donor admitted on retry");
            ++cases;
            KernelPatcher disturbed(guards, fb);
            disturbed.disturb = true;
            require(!install(disturbed), "stale coupled readback admitted");
            require(disturbed.image[guards.front().offset] == 0xcb, "late foreign byte overwritten");
            ++cases;
            KernelPatcher wrong(guards, fb);
            wrong.badSymbol = true;
            require(!install(wrong) && wrong.writes == 0, "unknown symbol reached writer");
            wrong.badSymbol = false;
            wrong.image[guards.back().offset] ^= 1;
            require(!install(wrong) && wrong.writes == 0, "wrong native bytes reached writer");
            tglHostSurfaceABI[fb ? 0 : 1] = XELPNative::SurfaceABI::Unknown;
            require(!install(wrong) && wrong.writes == 0, "unknown host ABI reached writer");
            tglHostSurfaceABI[fb ? 0 : 1] = XELPNative::SurfaceABI::Original;
            require(install(wrong) && wrong.writes == 0, "original host ABI touched donor text");
            cases += 4;
        }
    }
    std::printf("PASS: %u coupled IOSurface ABI installer scenarios\n", cases);
}
"""

with tempfile.TemporaryDirectory() as temp:
    folder = Path(temp)
    cpp = folder / "fixture.cpp"
    binary = folder / "fixture"
    cpp.write_text(harness.replace("INSTALLER", installer))
    for config in ([], ["-DNDEBUG"]):
        subprocess.run(
            [
                compiler,
                "-std=c++17",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-fsanitize=address,undefined",
                "-fno-omit-frame-pointer",
                *config,
                str(cpp),
                "-o",
                str(binary),
            ],
            check=True,
        )
        subprocess.run(
            [str(binary)], env={**os.environ, "UBSAN_OPTIONS": "halt_on_error=1"}, check=True
        )
