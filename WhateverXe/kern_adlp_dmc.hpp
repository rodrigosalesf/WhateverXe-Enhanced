// SPDX-License-Identifier: MIT
#ifndef KERN_ADLP_DMC_HPP
#define KERN_ADLP_DMC_HPP

#include <stddef.h>
#include <stdint.h>

namespace ADLPDMC {

// Display 13 package v2 / payload v3 as described by Linux i915 intel_dmc.c.
// Firmware storage stays with the caller and must remain immutable for the
// lifetime of the returned views. Parsing performs no display register access.
constexpr unsigned ImageCount = 5;
constexpr size_t CSSSize = 128;
constexpr size_t PackageSize = 16 + 32 * 12;
constexpr size_t HeaderSize = 256;
constexpr unsigned MaxMMIO = 20;

inline uint32_t le32(const uint8_t *p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

struct Program {
    const uint8_t *payload {};
    uint32_t address {};
    uint32_t words {};
    unsigned mmioCount {};
    struct Register { uint32_t offset, value; } mmio[MaxMMIO] {};
};

struct Firmware {
    uint32_t version {};
    Program programs[ImageCount] {};
};

inline bool parseProgram(const uint8_t *bytes, size_t size, unsigned id, Program &out) {
    constexpr uint32_t ramStart[] {0x80000, 0x90000, 0x98000, 0x52000, 0x59000};
    constexpr uint32_t ramEnd[] {0x87000, 0x97000, 0x9F000, 0x54000, 0x5B000}; // Exclusive
    if (id >= ImageCount || size < HeaderSize || le32(bytes) != 0x40403E3E ||
        bytes[4] * 4 != HeaderSize || bytes[5] != 3 || le32(bytes + 8) != 0xC0A)
        return false;
    const auto words = le32(bytes + 12);
    const auto address = le32(bytes + 20);
    const auto count = le32(bytes + 92);
    if (!words || words > (size - HeaderSize) / 4 || (address & 3) || address < ramStart[id] ||
        address >= ramEnd[id] || words > (ramEnd[id] - address) / 4 || !count || count > MaxMMIO)
        return false;

    const uint32_t mmioStart = id ? 0x5F000 + (id - 1) * 0x400 : 0x8F000;
    const uint32_t mmioEnd = mmioStart + (id ? 0x400 : 0x1000);
    for (unsigned i = 0; i < count; ++i) {
        const auto offset = le32(bytes + 96 + 4 * i);
        if ((offset & 3) || offset < mmioStart || offset >= mmioEnd) return false;
        out.mmio[i] = {offset, le32(bytes + 176 + 4 * i)};
    }
    out.payload = bytes + HeaderSize;
    out.address = address;
    out.words = words;
    out.mmioCount = count;
    return true;
}

inline bool parse(const uint8_t *bytes, size_t size, char step, char substep, Firmware &out) {
    out = {};
    constexpr size_t DataOffset = CSSSize + PackageSize;
    if (!bytes || size < DataOffset || (size & 3) || le32(bytes) != 9 ||
        le32(bytes + 4) != CSSSize / 4 || le32(bytes + 8) != 0x10000 ||
        le32(bytes + 24) != size / 4)
        return false;
    const auto version = le32(bytes + 88);
    if (version != 0x20010 && version != 0x20014) return false;
    const auto package = bytes + CSSSize;
    const auto entries = le32(package + 12);
    if (package[0] * 4 != PackageSize || package[1] != 2 || !entries || entries > 32)
        return false;

    Firmware firmware {};
    firmware.version = version;
    size_t previousEnd = DataOffset;
    unsigned selected = 0;
    for (unsigned i = 0; i < entries; ++i) {
        const auto info = package + 16 + 12 * i;
        const unsigned id = info[1];
        const auto offset = le32(info + 4);
        if (id >= ImageCount || offset > (size - DataOffset) / 4) return false;
        const auto start = DataOffset + size_t(offset) * 4;
        // The supported Intel ADL-P packages store non-overlapping records
        // in directory order. Check alternate steppings as well.
        if (start < previousEnd) return false;
        Program program {};
        if (!parseProgram(bytes + start, size - start, id, program)) return false;
        previousEnd = start + HeaderSize + size_t(program.words) * 4;
        const bool matches = (info[2] == step && (info[3] == substep || info[3] == '*')) ||
            (info[2] == '*' && info[3] == '*');
        if (matches && !(selected & (1U << id))) {
            selected |= 1U << id;
            firmware.programs[id] = program;
        }
    }
    if (!(selected & 1)) return false;
    out = firmware;
    return true;
}
}

#endif
