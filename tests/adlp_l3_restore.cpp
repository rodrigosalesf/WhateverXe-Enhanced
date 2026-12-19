#include "kern_adlp_l3_restore.hpp"

#include <cassert>
#include <map>
#include <vector>

using namespace ADLPL3Restore;

struct MMIO {
    std::map<uint32_t, uint32_t> reg;
    std::vector<uint32_t> writes;
    uint32_t refuseWrite {}, unstable {};
    unsigned instability {};

    MMIO() {
        for (unsigned i = 0; i < 32; ++i) reg.emplace(0xB020 + 4 * i, i & 7);
        reg.emplace(0x1A0B4, 0);
    }

    uint32_t read(uint32_t offset) {
        const auto value = reg.at(offset);
        return offset == unstable ? value ^ instability++ : value;
    }

    void write(uint32_t offset, uint32_t value) {
        writes.push_back(offset);
        if (offset != refuseWrite) reg.at(offset) = value;
    }
};

int main() {
    assert(renderDomain(0x229C) && renderDomain(0x1A29C) && !renderDomain(0x2229C));
    for (const bool ccs : {false, true}) {
        MMIO io;
        Snapshot state;
        assert(state.capture(io, ccs) == Result::Captured);
        state.beginReset();
        assert(!state.canCapture());
        assert(state.restore(io) == Result::Unchanged && io.writes.empty());
        io.reg[0xB024] = 0;
        io.reg[0xB09C] = UINT32_MAX;
        assert(state.restore(io) == Result::Unavailable && io.writes.empty());
        io.reg[0xB09C] = 2;
        io.reg[0x1A0B4] = 9;
        io.refuseWrite = 0xB024;
        assert(state.restore(io) == Result::VerifyFailed && io.writes.size() == 1);
        io.refuseWrite = 0;
        io.writes.clear();
        assert(state.restore(io) == Result::Restored);
        auto expected = std::vector<uint32_t> {0xB024, 0xB09C};
        if (ccs) expected.push_back(0x1A0B4);
        assert(io.writes == expected);
        assert(io.reg[0xB024] == 1 && io.reg[0xB09C] == 7);
        assert(io.reg[0x1A0B4] == (ccs ? 0U : 9U));
        assert(state.restore(io) == Result::Unchanged);
    }
    {
        MMIO io;
        Snapshot state;
        io.reg[0xB09C] = UINT32_MAX;
        assert(state.capture(io, true) == Result::Unavailable && !state.captured());
        io.reg[0xB09C] = 7;
        io.unstable = 0xB03C;
        assert(state.capture(io, false) == Result::Unavailable && !state.captured());
        state.beginReset();
        io.unstable = 0;
        assert(!state.canCapture() && state.capture(io, false) == Result::Unchanged);
        assert(state.restore(io) == Result::Unavailable && io.writes.empty());
    }
    {
        MMIO io;
        for (auto &item : io.reg) item.second = 0;
        io.reg[0x1A0B4] = 1;
        Snapshot state;
        assert(state.capture(io, true) == Result::Unavailable);
    }
}
