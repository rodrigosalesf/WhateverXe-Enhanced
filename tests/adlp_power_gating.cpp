#include "kern_adlp_power_gating.hpp"

#include <cassert>
#include <map>
#include <utility>
#include <vector>

using namespace ADLPPowerGating;

// Literal register inputs and physical VCS fuse patterns are from the Gen12
// i915 tables. A modeled readback failure must never leave a silent success.
struct MMIO {
    std::map<uint32_t, uint32_t> reg {
        {0x9138, 1}, {0x913C, 7}, {0x9134, 0}, {0x9118, 0xF0}, {0x9140, 0xE00FE},
        {0xA090, 0x80040000}, {0xA210, 0x80000000}, {0xA0C4, 0}, {0xA0C8, 25}
    };
    std::vector<std::pair<uint32_t, uint32_t>> writes;
    uint32_t corruptOnce {};

    uint32_t read(uint32_t offset) const { return reg.at(offset); }

    void write(uint32_t offset, uint32_t value) {
        writes.emplace_back(offset, value);
        reg.at(offset) = value;
        if (corruptOnce == offset) {
            reg.at(offset) ^= 4;
            corruptOnce = 0;
        }
    }
};

int main() {
    {
        MMIO io;
        Policy policy;
        assert(policy.apply(io) == Result::Applied);
        assert((io.writes == decltype(io.writes) {{0xA0C4, 60}, {0xA210, 0x8000001F}}));
        assert(policy.apply(io) == Result::Unchanged && io.writes.size() == 2);
        io.reg[0xA210] = 0x40000000; // Power transition cleared the trial bits.
        io.reg[0xA0C4] = 0;
        assert(policy.apply(io) == Result::Applied);
        assert(io.reg[0xA210] == 0x4000001F);
        assert(policy.rollback(io) == Result::Restored);
        assert(io.reg[0xA210] == 0x40000000 && io.reg[0xA0C4] == 0 && io.reg[0xA0C8] == 25);
    }
    {
        MMIO io;
        Policy policy;
        io.reg[0x9140] = 0xE00FB; // Physical VCS2 only: HCP/MFX bits 7 and 8.
        io.reg[0xA210] = 1;     // Render was already enabled by the donor.
        assert(policy.apply(io) == Result::Applied && io.reg[0xA210] == 0x187);
        assert(policy.rollback(io) == Result::Restored && io.reg[0xA210] == 1);
    }
    {
        MMIO io;
        Policy policy;
        io.reg[0xA090] = 1U << 18; // Host hardware RC6 control absent.
        assert(policy.apply(io) == Result::Unavailable && io.writes.empty());
        io.reg[0xA090] = 0x80040000;
        io.reg[0x9140] = UINT32_MAX;
        assert(policy.apply(io) == Result::Unavailable && io.writes.empty());
    }
    for (const auto fault : {0xA0C4U, 0xA210U}) {
        MMIO io;
        Policy policy;
        io.corruptOnce = fault;
        assert(policy.apply(io) == Result::WriteFailed);
        assert(io.reg[0xA0C4] == 0 && io.reg[0xA210] == 0x80000000);
        const auto count = io.writes.size();
        assert(policy.apply(io) == Result::Unavailable && io.writes.size() == count);
    }
}
