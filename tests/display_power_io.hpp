#pragma once
#include <cstdint>
#include <vector>
#include <map>

// Power-register values are a stable device snapshot, not a hardware timing
// model. The native owner lock covers both lease admission and these reads.
struct PowerIO {
    std::map<uint32_t, uint32_t> regs {{0x45404, 0}, {0x45454, 0}, {0x45444, 0},
                                      {0x42000, 0x8E380000}};
    std::vector<uint32_t> reads;
    unsigned writes {};
    uint32_t unreadable {};

    bool readable(uint32_t reg) { return reg != unreadable && regs.count(reg); }
    uint32_t read(uint32_t reg) {
        reads.push_back(reg);
        return regs.at(reg);
    }
    void write(uint32_t reg, uint32_t value) {
        ++writes;
        const uint32_t requests = reg == 0x45404 ? 0xA80A : 0x2AAA;
        const uint32_t states = reg == 0x45404 ? 0x5405 : 0x1555;
        regs[reg] = (value & ~states) | ((value & requests) >> 1);
    }
    void delayUs(unsigned) {}
};
