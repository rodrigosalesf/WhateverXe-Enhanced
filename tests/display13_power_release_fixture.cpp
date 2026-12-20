#include "kern_display13_power_bridge.hpp"
#include "kern_display13_dbuf.hpp"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

static void require(bool value, const char *message) {
    if (!value) {
        std::fprintf(stderr, "WEX_PG_CREDIT: %s\n", message);
        std::exit(1);
    }
}

struct Map {
    std::map<uint32_t, uint32_t> regs {{0x45404, 0}, {0x45454, 0}, {0x45444, 0},
                                      {0x42000, 0x8E380000}, {0x4438C, 0x1C000700}};
    std::vector<uint32_t> reads;
    unsigned writes {};
    Display13DBUF::State *credits {};
    uint32_t mustCapture {};
    Map() {
        for (unsigned pipe = 0; pipe < 3; ++pipe) {
            const auto bank = pipe * 0x1000;
            for (unsigned reg : {0x70008U, 0x60400U, 0x70080U, 0x7003CU, 0x7027CU, 0x7017CU})
                regs[reg + bank] = 0;
            for (unsigned plane = 0; plane < 5; ++plane)
                regs[0x70180 + bank + plane * 0x100] = 0;
            for (unsigned dsb = 0; dsb < 3; ++dsb)
                regs[0x70B08 + bank + dsb * 0x100] = 0;
        }
    }
    bool readable(uint32_t reg) { return regs.count(reg); }
    uint32_t read(uint32_t reg) {
        reads.push_back(reg);
        return regs.at(reg);
    }
    void write(uint32_t reg, uint32_t value) {
        if (reg == 0x45404 || reg == 0x45454 || reg == 0x45444) {
            require(!mustCapture || (credits && (credits->creditSaved & mustCapture) == mustCapture),
                    "physical release preceded retained credit capture");
            const uint32_t requests = reg == 0x45404 ? 0xA80A : 0x2AAA;
            const uint32_t states = reg == 0x45404 ? 0x5405 : 0x1555;
            regs[reg] = (value & ~states) | ((value & requests) >> 1);
        } else {
            regs[reg] = value;
        }
        ++writes;
    }
    void delayUs(unsigned) {}
};

struct Display13FBDBUFIO {
    Map *map;
    bool readable(uint32_t reg) { return map->readable(reg); }
    uint32_t read(uint32_t reg) { return map->read(reg); }
    void write(uint32_t reg, uint32_t value) { map->write(reg, value); }
    void delayUs(unsigned us) { map->delayUs(us); }
};
using Display13FBPowerIO = Display13FBDBUFIO;

struct Context {
    Map *map;
    bool *lock;
    Display13Power::NativeBridge bridge;
    Display13DBUF::State dbuf;
};

static void IOLockUnlock(bool *lock) {
    require(*lock, "unbalanced owner lock");
    *lock = false;
}

static bool put(Context &c, uint32_t operation, uint32_t domain) {
    require(*c.lock, "credit/release boundary outside owner lock");
    // CAPTURE_BOUNDARY
    Display13FBPowerIO io {c.map};
    Display13Power::Result result;
    if (operation == 2) {
        // PG_CONSUMER
    }
    IOLockUnlock(c.lock);
    return result.status == Display13Power::Status::Complete;
}

static void setup(Context &context, unsigned pg = 1, bool borrowed = false) {
    auto &map = *context.map;
    if (borrowed) {
        map.regs[0x45404] = 0xFC0F;
        map.regs[0x45454] = 0xC;
    }
    Display13FBPowerIO io {&map};
    require(context.bridge.begin(io).status == Display13Power::Status::Complete, "initial leases");
    require(context.bridge.adoptBootPath(1, 0, 1).status == Display13Power::Status::Complete,
            "boot lease handoff");
    if (pg != 1)
        require(context.bridge.getPG(io, pg).status == Display13Power::Status::Complete,
                "selected native PG scope");
    context.dbuf.begun = true;
    context.dbuf.selected = pg == 4 ? 7 : pg == 3 ? 3 : 1;
    context.dbuf.capacity = 7;
    context.dbuf.mbus = 0x1C000700;
    for (unsigned pipe = 0; pipe < 3; ++pipe) {
        if (!(context.dbuf.selected & (1U << pipe)))
            continue;
        const auto plan = Display13DBUF::plannedLayout(7, pipe);
        context.dbuf.pipe[pipe].primary = plan.primary;
        context.dbuf.pipe[pipe].cursor = plan.cursor;
        map.regs[0x7003C + pipe * 0x1000] = 0xB1038C04 + pipe;
    }
    map.credits = &context.dbuf;
    map.reads.clear();
    map.writes = 0;
}

int main() {
    unsigned cases = 0, eliminated = 0;
    for (bool borrowed : {false, true}) {
        for (unsigned pg : {1U, 2U, 3U, 4U}) {
            Map map;
            bool locked = true;
            Context c {&map, &locked, {}, {}};
            setup(c, pg, borrowed);
            Display13FBPowerIO io {&map};
            require(c.bridge.getPG(io, pg).status == Display13Power::Status::Complete,
                    "nested native get");
            map.reads.clear();
            map.writes = 0;
            auto previousMap = map;
            auto previousCredits = c.dbuf;
            Display13FBDBUFIO previousIO {&previousMap};
            require(Display13DBUF::captureCredits(previousIO, previousCredits) ==
                        Display13DBUF::Status::Complete,
                    "baseline credit capture");
            const unsigned expectedReads = pg == 4 ? 4 : pg == 3 ? 3 : 2;
            require(previousMap.reads.size() == expectedReads,
                    "baseline snapshot count differs from selected powered banks");
            eliminated += expectedReads;
            require(put(c, 2, pg), "nonfinal native put failed");
            require(!locked && c.bridge.pgRefs[pg - 1] == 1 && !c.dbuf.creditSaved,
                    "nonfinal put changed retained credits or reference balance");
            require(map.reads.empty() && !map.writes, "nonfinal PG put performs unnecessary MMIO");
            ++cases;

            locked = true;
            map.mustCapture = c.dbuf.selected;
            require(put(c, 2, pg), "final native put failed");
            require(!locked && !c.bridge.pgRefs[pg - 1] && c.dbuf.creditSaved == c.dbuf.selected,
                    "final put lost retained credits or reference balance");
            for (unsigned pipe = 0; pipe < 3; ++pipe)
                if (c.dbuf.selected & (1U << pipe))
                    require(c.dbuf.credit[pipe] == ((0xB1038C04U + pipe) & 0x01FFDF0F),
                            "snapshot changed the writable credit fields");
            ++cases;

            // Native reacquisition and the production allocation restorer
            // consume the saved credit image after this modeled power loss.
            map.mustCapture = 0;
            require(c.bridge.getPG(io, pg).status == Display13Power::Status::Complete,
                    "reacquisition after final put");
            c.dbuf.restorePending = c.dbuf.selected;
            for (unsigned pipe = 0; pipe < 3; ++pipe) {
                if (!(c.dbuf.selected & (1U << pipe)))
                    continue;
                map.regs[0x7003C + pipe * 0x1000] = 0xD0000000;
                require(Display13DBUF::restoreAllocation(io, c.dbuf, pipe) ==
                            Display13DBUF::Status::Complete,
                        "retained allocation did not restore");
                require(map.regs[0x7003C + pipe * 0x1000] ==
                            (0xD0000000 | ((0xB1038C04U + pipe) & 0x01FFDF0F)),
                        "restore failed to consume final-put credit snapshot");
            }
            require(!c.dbuf.restorePending, "successful restore left a pending bank");
            ++cases;
        }
    }

    for (unsigned pg : {0U, 5U, UINT32_MAX}) {
        Map map;
        bool locked = true;
        Context c {&map, &locked, {}, {}};
        setup(c);
        require(put(c, 2, pg) == (pg == 0), "no-op/invalid native PG result changed");
        require(!locked && map.reads.empty() && !map.writes && !c.dbuf.creditSaved &&
                    c.bridge.pgRefs[0] == 1,
                "no-op/invalid native PG touched MMIO or references");
        ++cases;
    }

    // A missing final snapshot remains a release failure. Nonfinal puts may
    // still balance references, but cannot conceal that later final failure.
    for (unsigned bad : {0x45404U, 0x7003CU}) {
        Map map;
        bool locked = true;
        Context c {&map, &locked, {}, {}};
        setup(c);
        Display13FBPowerIO io {&map};
        require(c.bridge.getPG(io, 1).status == Display13Power::Status::Complete, "nested get");
        map.regs[bad] = UINT32_MAX;
        map.reads.clear();
        require(put(c, 2, 1) && map.reads.empty() && c.bridge.pgRefs[0] == 1,
                "nonfinal put inspected unavailable hardware");
        locked = true;
        require(!put(c, 2, 1) && !locked && c.bridge.pgRefs[0] == 1 && !map.writes &&
                    c.dbuf.faulted,
                "failed final snapshot released its live lease");
        ++cases;
    }
    for (unsigned pg : {0U, 1U, 5U, UINT32_MAX}) {
        Map map;
        bool locked = true;
        Context c {&map, &locked, {}, {}};
        setup(c);
        Display13FBPowerIO io {&map};
        require(c.bridge.getPG(io, 1).status == Display13Power::Status::Complete, "nested get");
        c.dbuf.faulted = true;
        map.reads.clear();
        require(!put(c, 2, pg) && !locked && c.bridge.pgRefs[0] == 2 && map.reads.empty() &&
                    !map.writes,
                "existing DBUF fault refusal was lost on a nonfinal/no-op PG put");
        ++cases;
    }
    {
        Map map;
        bool locked = true;
        Context c {&map, &locked, {}, {}};
        setup(c);
        Display13FBPowerIO io {&map};
        require(Display13DBUF::captureCredits(io, c.dbuf) == Display13DBUF::Status::Complete,
                "pre-sleep credit capture");
        const auto saved = c.dbuf.credit[0];
        c.dbuf.restorePending = 1;
        map.regs[0x7003C] = 0;
        require(c.bridge.getPG(io, 1).status == Display13Power::Status::Complete, "probe get");
        map.reads.clear();
        require(put(c, 2, 1) && map.reads.empty() && c.dbuf.credit[0] == saved,
                "nested probe put replaced retained sleep credits");
        locked = true;
        require(put(c, 2, 1) && c.dbuf.credit[0] == saved && c.dbuf.restorePending == 1,
                "final probe put replaced retained sleep credits");
        require(c.bridge.getPG(io, 1).status == Display13Power::Status::Complete &&
                    Display13DBUF::restoreAllocation(io, c.dbuf, 0) ==
                        Display13DBUF::Status::Complete &&
                    map.regs[0x7003C] == saved,
                "sleep-credit consumer failed after nested probe release");
        ++cases;
    }
    std::printf("PASS %u PG credit capture/release/restore cases; %u baseline reads -> 0 in "
                "eight nonfinal puts (2/3/4 per put), final capture/failure retention preserved\n",
                cases, eliminated);
}
