#!/usr/bin/env python3
"""Exercise the scanout observer with modeled MMIO and nofault copying."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'WhateverXe/kern_xe.cpp').read_text()
begin = source.index('static bool adlnObserveScanoutPixels(')
end = source.index('\nvoid XE::wrapDisplay13WMArmUpdate(', begin)
fixture = r'''
#include "kern_display13_fb_memory.hpp"
#include "kern_display13_wm.hpp"
#include "test_check.hpp"
#include <vector>

constexpr uint32_t Surface = 0x200000;
constexpr uint64_t Physical = 0x400000;
constexpr uint64_t DirectBase = 0x100000000;
constexpr uint64_t PixelPattern = 0x0102030405060708;
constexpr auto SecondSamplePTE = 0x800000 / 8 + (Surface + 256 * 7680 + 960 * 4) / 4096;

struct IOMemoryMap {
    std::vector<uint64_t> bar = std::vector<uint64_t>(0x1000000 / 8, Physical | 1);
    uint64_t length = 0x1000000;
    uint64_t getLength() const { return length; }
    uintptr_t getVirtualAddress() const { return reinterpret_cast<uintptr_t>(bar.data()); }
};
static bool display13TraceEnabled = true;
static struct { bool engineEnabled = true; IOMemoryMap *map; } display13FBPower;
static struct { uint32_t sharedPoolPrefix = 0x100000; } display13FBGTT;
// Model the already bound BAR independently of the observation's own PTE bounds.
static bool adlnWriterMappingBound() { return true; }
static uint32_t frame = 60, stride = 120;
static bool changeStride;
struct Display13FBDBUFIO {
    IOMemoryMap *map;
    uint32_t read(uint32_t reg) const {
        if (reg == 0x45404) return 0x5407;
        switch (reg % 0x1000) {
        case 0x180: return (1U << 31) | (8U << 23);
        case 0x19c:
        case 0x1ac: return Surface;
        case 0x040: return frame;
        case 0x188: return stride;
        case 0x190: return (1079U << 16) | 1919U;
        default: return 0;
        }
    }
};
static struct {
    bool enabled = true;
    uint64_t (*nofault)(uint64_t, uintptr_t, uint64_t);
    uint64_t directBase = DirectBase, directEnd = DirectBase + Physical + 4096;
} tglVM;
// PRODUCTION
static unsigned copies;
static uint64_t copyPixels(uint64_t src, uintptr_t target, uint64_t bytes) {
    TEST_REQUIRE(src >= DirectBase + Physical && bytes == 16);
    ++copies;
    if (changeStride) ++stride;
    const uint64_t pixels[] {PixelPattern, PixelPattern};
    const auto copied = copies == 1 ? 8 : bytes;
    memcpy(reinterpret_cast<void *>(target), pixels, copied);
    if (copies == 2) {
        // Second sample, (960,256), changes its GGTT identity during the copy.
        display13FBPower.map->bar[SecondSamplePTE] += 4096;
    }
    return copied;
}
int main() {
    IOMemoryMap map;
    display13FBPower.map = &map;
    tglVM.nofault = copyPixels;
    uint64_t damaged[88] {};
    TEST_REQUIRE(adlnObserveScanoutPixels(0, damaged));
    TEST_REQUIRE(copies == 9 && damaged[3] == 2 && damaged[13] == 8 && damaged[14] == 0x1fc);
    TEST_REQUIRE(damaged[16 + 4] == 8 && !damaged[16 + 6] && !damaged[16 + 7]);
    TEST_REQUIRE(damaged[24 + 4] == 16 && damaged[24 + 2] != damaged[24 + 5]);
    TEST_REQUIRE(!damaged[24 + 6] && !damaged[24 + 7]);
    TEST_REQUIRE(damaged[32 + 6] == PixelPattern && damaged[32 + 7] == PixelPattern);

    map.bar[SecondSamplePTE] = Physical | 1;
    frame += 30;
    uint64_t stable[88] {};
    TEST_REQUIRE(adlnObserveScanoutPixels(0, stable));
    TEST_REQUIRE(copies == 18 && stable[3] == 1 && stable[13] == 9 && stable[14] == 511);
    TEST_REQUIRE(stable[16 + 6] == PixelPattern && stable[16 + 7] == PixelPattern);

    constexpr auto firstGPU = Surface + 256 * 7680 + 256 * 4;
    constexpr auto firstPTE = 0x800000 + (firstGPU / 4096) * 8;
    for (const auto length : {uint64_t(7), uint64_t(firstPTE + 7)}) {
        map.length = length;
        uint64_t truncated[88] {};
        TEST_REQUIRE(adlnObserveScanoutPixels(length == 7 ? 1 : 2, truncated));
        TEST_REQUIRE(copies == 18 && !truncated[16 + 2]);
    }
    frame += 30;
    map.length = firstPTE + 8;
    uint64_t lastPTE[88] {};
    TEST_REQUIRE(adlnObserveScanoutPixels(0, lastPTE));
    TEST_REQUIRE(copies == 20 && lastPTE[14] == 3 && lastPTE[16 + 6] == PixelPattern);

    frame += 30;
    map.length = 0x1000000;
    changeStride = true;
    uint64_t changed[88] {};
    TEST_REQUIRE(adlnObserveScanoutPixels(0, changed));
    TEST_REQUIRE(copies == 29 && changed[13] == 9 && !changed[15] && changed[3] == 2);
    TEST_REQUIRE(!changed[14]);
    for (unsigned j = 0; j < 9; ++j) {
        TEST_REQUIRE(!changed[16 + j * 8 + 6] && !changed[16 + j * 8 + 7]);
    }

    frame += 30;
    changeStride = false;
    stride = 110; // 1760 pixels per row. The rightmost sample is at 1664.
    uint64_t badStride[88] {};
    TEST_REQUIRE(adlnObserveScanoutPixels(0, badStride));
    TEST_REQUIRE(copies == 29 && !badStride[14] && badStride[3] == 2);
}
'''
with tempfile.TemporaryDirectory(prefix='wex-scanout-') as tmp:
    cpp = Path(tmp) / 'fixture.cpp'
    exe = Path(tmp) / 'fixture'
    cpp.write_text(fixture.replace('// PRODUCTION', source[begin:end]))
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-DNDEBUG',
                    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                    '-I' + str(root / 'WhateverXe'), '-I' + str(root / 'tests'),
                    str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
