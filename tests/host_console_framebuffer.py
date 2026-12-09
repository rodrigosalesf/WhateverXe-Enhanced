#!/usr/bin/env python3
"""Run the real boot-console wrapper with a modeled native framebuffer."""

from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "WhateverXe/kern_host.cpp").read_text()
wrapper = source[source.index("void XeHost::wrapFramebufferInit(") :]
fixture = r"""
#include "test_check.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

using IODisplayModeID = unsigned;
using IOIndex = unsigned;
constexpr int kIOReturnSuccess = 0;
constexpr int kIOFBSystemAperture = 0;
struct IOPixelInformation {
    unsigned bytesPerRow = 16, bytesPerPlane = 32, bitsPerPixel = 32;
    unsigned componentCount = 3, bitsPerComponent = 8;
    const char *pixelFormat = "RGB";
    unsigned flags = 0, activeWidth = 3, activeHeight = 2;
};
struct Map {
    uintptr_t address;
    size_t length;
    uintptr_t getVirtualAddress() const { return address; }
    size_t getLength() const { return length; }
};
struct IOFramebuffer {
    Map *map = nullptr;
    Map *nativeMap = nullptr;
    IOPixelInformation pixel;
    int getCurrentDisplayMode(IODisplayModeID *mode, IOIndex *depth) {
        *mode = 1;
        *depth = 0;
        return kIOReturnSuccess;
    }
    int getPixelInformation(IODisplayModeID, IOIndex, int, IOPixelInformation *out) {
        *out = pixel;
        return kIOReturnSuccess;
    }
};
struct FramebufferViewer {
    static Map *&getVramMap(IOFramebuffer *fb) { return fb->map; }
};
struct XeHost {
    static XeHost *callbackHost;
    enum { FB_RESET, FB_COPY, FB_ZEROFILL };
    unsigned resetFramebuffer = FB_COPY;
    struct { unsigned v_rowbytes = 16, v_width = 3, v_height = 2, v_depth = 32;
             uintptr_t v_baseaddr = 0; } consoleVinfo;
    bool gotConsoleVinfo = true;
    uint8_t *consoleBuffer = nullptr;
    uint8_t *gIOFBVerboseBootPtr = nullptr;
    void (*orgFramebufferInit)(IOFramebuffer *);
    static void wrapFramebufferInit(IOFramebuffer *);
};
XeHost *XeHost::callbackHost;
std::array<uint8_t, 32> saved;
unsigned allocations, copies, nativeCalls;
uint8_t nativeVerbose;
struct Buffer {
    template<class T> static T *create(size_t size) {
        ++allocations;
        TEST_REQUIRE(size == saved.size());
        return saved.data();
    }
};
#define DBGLOG(...) ((void)0)
#define SYSLOG(...) ((void)0)
#define FunctionCast(wrapper, original) (original)
void lilu_os_memcpy(void *dst, const void *src, size_t size) {
    ++copies;
    TEST_REQUIRE(size == 32);
    memcpy(dst, src, size);
}
void native(IOFramebuffer *fb) {
    ++nativeCalls;
    nativeVerbose = *XeHost::callbackHost->gIOFBVerboseBootPtr;
    fb->map = fb->nativeMap;
}
// PRODUCTION

int main() {
    uint8_t verbose = 0;
    std::array<uint8_t, 32> source;
    std::array<uint8_t, 40> dest;
    source.fill(0xab);
    Map full {reinterpret_cast<uintptr_t>(dest.data()), 32};
    Map shortMap {full.address, 31};
    Map absentAddress {0, 32};
    Map wrappingAddress {UINTPTR_MAX - 15, 32};
    XeHost host;
    host.gIOFBVerboseBootPtr = &verbose;
    host.orgFramebufferInit = native;
    XeHost::callbackHost = &host;
    IOFramebuffer fb;
    fb.map = &full;
    fb.nativeMap = &shortMap;
    dest.fill(0xcd);
    host.consoleVinfo.v_baseaddr = reinterpret_cast<uintptr_t>(source.data());
    XeHost::wrapFramebufferInit(&fb);
    TEST_REQUIRE(allocations == 1 && copies == 1 && nativeCalls == 1 && verbose == 0);
    for (auto byte : dest) TEST_REQUIRE(byte == 0xcd);
    fb.nativeMap = &full;
    XeHost::wrapFramebufferInit(&fb);
    TEST_REQUIRE(allocations == 1 && copies == 2 && nativeCalls == 2 && nativeVerbose == 0);
    for (size_t i = 0; i < dest.size(); ++i) TEST_REQUIRE(dest[i] == (i < 32 ? 0xab : 0xcd));

    dest.fill(0xcd);
    host.resetFramebuffer = XeHost::FB_ZEROFILL;
    for (auto map : {&shortMap, &absentAddress, &wrappingAddress}) {
        fb.nativeMap = map;
        XeHost::wrapFramebufferInit(&fb);
        for (auto byte : dest) TEST_REQUIRE(byte == 0xcd);
        TEST_REQUIRE(nativeVerbose == 1 && verbose == 0);
    }
    fb.nativeMap = &full;
    XeHost::wrapFramebufferInit(&fb);
    for (size_t i = 0; i < dest.size(); ++i) TEST_REQUIRE(dest[i] == (i < 32 ? 0 : 0xcd));

    dest.fill(0xcd);
    host.resetFramebuffer = XeHost::FB_COPY;
    host.consoleBuffer = nullptr;
    host.consoleVinfo.v_baseaddr = UINTPTR_MAX - 15;
    XeHost::wrapFramebufferInit(&fb);
    TEST_REQUIRE(allocations == 1 && copies == 2 && nativeCalls == 7);
    host.consoleVinfo.v_baseaddr = reinterpret_cast<uintptr_t>(source.data());
    host.consoleVinfo.v_rowbytes = 8;
    fb.pixel.bytesPerRow = 8;
    XeHost::wrapFramebufferInit(&fb);
    TEST_REQUIRE(allocations == 1 && copies == 2 && nativeCalls == 8);
    for (auto byte : dest) TEST_REQUIRE(byte == 0xcd);
}
"""
with tempfile.TemporaryDirectory(prefix="wex-console-") as temp:
    cpp = Path(temp) / "fixture.cpp"
    exe = Path(temp) / "fixture"
    cpp.write_text(fixture.replace("// PRODUCTION", wrapper))
    subprocess.run(
        [
            "clang++",
            "-std=c++17",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-fsanitize=address,undefined",
            "-fno-omit-frame-pointer",
            f"-I{root / 'tests'}",
            str(cpp),
            "-o",
            str(exe),
        ],
        check=True,
    )
    subprocess.run([str(exe)], check=True)
