#include "kern_display13_dbuf.hpp"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

namespace {
using Display13DBUF::On;
using Display13DBUF::Request;
using Display13DBUF::State;
using Display13DBUF::Status;

void check(bool result, const char *message) {
    if (!result) {
        std::fprintf(stderr, "DBUF efficiency: %s\n", message);
        std::exit(1);
    }
}

struct Event {
    char kind;
    uint32_t reg;
    uint32_t value;
};

struct IO {
    std::map<uint32_t, uint32_t> values;
    std::map<uint32_t, unsigned> counts;
    std::vector<Event> events;
    uint32_t rejected {UINT32_MAX};
    uint32_t failRegister {UINT32_MAX};
    uint32_t failValue {UINT32_MAX};
    unsigned failRead {};
    bool stalled {};
    unsigned reads {}, writes {}, delays {};

    explicit IO(uint32_t requested = 3) {
        values[0x45404] = 0xFC0F;
        values[0x4438C] = 0x1C000700;
        values[0x7027C] = 0x07FF0028;
        values[0x7017C] = 0x00270000;
        for (unsigned i = 0; i < 4; ++i)
            values[Display13DBUF::regs[i]] = 0x00400000 |
                ((requested & (1U << i)) != 0 ? Request | On : 0);
        for (unsigned i = 0; i < 3; ++i)
            values[0x7003C + 0x1000 * i] = 0xA1A50A05 + i;
    }

    bool readable(uint32_t reg) const { return values.count(reg) != 0; }

    uint32_t read(uint32_t reg) {
        check(readable(reg), "unexpected register read");
        ++reads;
        const auto ordinal = ++counts[reg];
        const auto value = reg == failRegister && ordinal == failRead ?
            failValue : values.at(reg);
        events.push_back({'r', reg, value});
        return value;
    }

    void write(uint32_t reg, uint32_t value) {
        check(readable(reg), "unexpected register write");
        ++writes;
        events.push_back({'w', reg, value});
        if (reg != rejected)
            values[reg] = (value & ~On) | (values.at(reg) & On);
    }

    void delayUs(unsigned us) {
        check(us == 10, "changed slice must retain the full settling delay");
        delays += us;
        events.push_back({'d', 0, us});
        if (!stalled) {
            for (auto reg : Display13DBUF::regs)
                values[reg] = (values.at(reg) & ~On) | ((values.at(reg) & Request) >> 1);
        }
    }

    void resetTrace() {
        counts.clear();
        events.clear();
        reads = writes = delays = 0;
    }
};

State state(uint32_t initial = 3, uint32_t owned = 0) {
    State s;
    s.begun = true;
    s.mbus = 0x1C000700;
    s.initialRequests = initial;
    s.requested = s.powered = initial | owned;
    s.owned = owned;
    return s;
}

unsigned countBits(uint32_t value) {
    unsigned count = 0;
    for (unsigned i = 0; i < 4; ++i)
        if ((value & (1U << i)) != 0) ++count;
    return count;
}

void verifyWriteProtocol(const IO &io) {
    for (size_t i = 0; i < io.events.size(); ++i) {
        if (io.events[i].kind != 'w') continue;
        check(i + 3 < io.events.size(), "write lost its completion protocol");
        check(io.events[i + 1].kind == 'r' &&
            io.events[i + 1].reg == io.events[i].reg,
            "write requires its posting read before delay");
        check(io.events[i + 2].kind == 'd' && io.events[i + 2].value == 10,
            "posting read requires 10us settling");
        check(io.events[i + 3].kind == 'r' &&
            io.events[i + 3].reg == io.events[i].reg,
            "settling requires final state readback");
    }
}

void powerCases() {
    unsigned cases = 0;
    for (uint32_t initial = 0; initial < 16; ++initial) {
        for (uint32_t owned = 0; owned < 16; ++owned) {
            if ((initial & owned) != 0) continue;
            for (uint32_t wanted = 0; wanted < 16; ++wanted) {
                const auto before = initial | owned;
                // Independent 2x2 MBUS table: any demand keeps its whole pair.
                const auto expected = initial | ((wanted & 3U) != 0 ? 3U : 0U) |
                    ((wanted & 12U) != 0 ? 12U : 0U);
                const auto changes = countBits(before ^ expected);
                IO io(before);
                auto s = state(initial, owned);
                const auto result = Display13DBUF::power(io, s, wanted, 0);
                check(result == Status::Complete && !s.faulted, "stable power admission");
                check(s.requested == expected && s.powered == expected,
                    "observed power masks disagree with the independent table");
                check(s.owned == (expected & ~initial), "predecessor ownership changed");
                check(io.writes == changes && io.delays == changes * 10,
                    "write count or settling interval changed");
                if (io.reads != 14 + changes) {
                    std::fprintf(stderr, "power reads: before-mask=%u wanted=%u actual=%u expected=%u\n",
                        before, wanted, io.reads, 14 + changes);
                    check(false, "no-write slices performed a redundant posting read");
                }
                verifyWriteProtocol(io);
                ++cases;
            }
        }
    }

    // Exercise the real primary transaction and retirement consumers. Power
    // readback is still required on every call; no cross-call cache is allowed.
    IO io;
    auto s = state();
    s.selected = 1;
    s.pipe[0].primary = {40, 2048};
    s.pipe[0].cursor = {0, 40};
    s.pipe[0].consumers = s.consumers = 3;
    const auto prepared = Display13DBUF::preparePrimary(io, s, 40, 2047);
    check(prepared == Status::Complete && s.updating == 1 && io.reads == 17,
        "primary preparation must retain its transaction and 17 current reads");
    const auto finished = Display13DBUF::finishPrimary(io, s);
    check(finished == Status::Complete && s.unretired == 3 && s.updating == 0,
        "primary completion lost the old allocation obligation");
    io.resetTrace();
    const auto retired = Display13DBUF::retire(io, s, 0x07FF0028, 0x00270000, 9, 10);
    check(retired == Status::Complete && s.unretired == 0 && io.reads == 18,
        "qualified frame retirement must retain current hardware checks");
    io.resetTrace();
    io.values[Display13DBUF::regs[0]] &= ~On;
    check(Display13DBUF::power(io, s, 3, 3) == Status::Timeout && s.faulted,
        "a new call must observe lost power");

    // The final read is mandatory even for an unchanged request.
    for (unsigned slice = 0; slice < 4; ++slice) {
        IO bad;
        auto candidate = state();
        bad.failRegister = Display13DBUF::regs[slice];
        bad.failRead = 3;
        check(Display13DBUF::power(bad, candidate, 3, 0) == Status::Readback &&
            candidate.faulted && bad.writes == 0, "lost final no-write readback");
        IO changedRequest;
        auto changedState = state();
        changedRequest.failRegister = Display13DBUF::regs[slice];
        changedRequest.failRead = 3;
        changedRequest.failValue = changedRequest.values.at(changedRequest.failRegister) ^ Request;
        check(Display13DBUF::power(changedRequest, changedState, 3, 0) == Status::Readback &&
            changedState.faulted && changedRequest.writes == 0,
            "request change after current ownership check escaped final readback");
    }
    IO rejected;
    auto rejectedState = state();
    rejected.rejected = Display13DBUF::regs[2];
    check(Display13DBUF::power(rejected, rejectedState, 7, 0) == Status::Readback &&
        rejected.writes == 1 && rejected.delays == 0, "rejected write was not observed before delay");
    IO stalled;
    auto stalledState = state();
    stalled.stalled = true;
    check(Display13DBUF::power(stalled, stalledState, 7, 0) == Status::Timeout &&
        stalled.delays == 10, "transition timeout contract changed");
    IO conflict(15);
    auto conflictState = state(3, 12);
    conflict.values[Display13DBUF::regs[3]] &= ~Request;
    check(Display13DBUF::power(conflict, conflictState, 3, 0) == Status::Conflict &&
        conflict.writes == 0, "preflight allowed an earlier slice write");
    std::printf("DBUF power: %u independent ownership/demand cases; 18->14 reads for unchanged slices; primary/retirement and faults passed\n", cases);
}

void creditCases() {
    unsigned cases = 0;
    for (uint32_t selected = 0; selected < 8; ++selected) {
        for (uint32_t pending = 0; pending < 8; ++pending) {
            IO io;
            auto s = state();
            s.selected = selected;
            s.restorePending = pending;
            s.creditSaved = 7;
            s.credit[0] = 11;
            s.credit[1] = 22;
            s.credit[2] = 33;
            const auto candidates = selected & ~pending;
            const auto result = Display13DBUF::captureCredits(io, s);
            check(result == Status::Complete && !s.faulted && s.creditSaved == selected,
                "credit capture changed retained-bank ownership");
            check(io.reads == (candidates != 0 ? 1 + countBits(candidates) : 0),
                "empty credit capture performed unused power observation");
            for (unsigned pipe = 0; pipe < 3; ++pipe) {
                const auto expected = (candidates & (1U << pipe)) != 0 ?
                    (io.values.at(0x7003C + 0x1000 * pipe) & Display13DBUF::CreditMask) :
                    11 * (pipe + 1);
                check(s.credit[pipe] == expected, "reset or unselected bank replaced retained credits");
            }
            check(io.writes == 0 && io.delays == 0, "capture must remain read-only");
            ++cases;
        }
    }
    IO io;
    auto s = state();
    s.selected = s.restorePending = s.creditSaved = 1;
    s.credit[0] = 17;
    io.values[0x45404] = UINT32_MAX;
    check(Display13DBUF::captureCredits(io, s) == Status::Complete && io.reads == 0 &&
        s.credit[0] == 17, "empty capture is not a power-admission check");
    s.restorePending = 0;
    check(Display13DBUF::captureCredits(io, s) == Status::Power && s.faulted,
        "a newly eligible bank must perform fresh power validation");
    io.resetTrace();
    check(Display13DBUF::captureCredits(io, s) == Status::Faulted && io.reads == 0,
        "empty-path optimization bypassed sticky fault refusal");
    s = State {};
    check(Display13DBUF::captureCredits(io, s) == Status::Unavailable && io.reads == 0,
        "unbegun state admitted");
    std::printf("DBUF credits: %u selection/restore cases; empty capture 1->0 reads; retained credits and fresh re-entry passed\n", cases);
}
} // namespace

int main(int argc, char **argv) {
    if (argc == 1 || argv[1][0] == 'p') powerCases();
    if (argc == 1 || argv[1][0] == 'c') creditCases();
    return 0;
}
