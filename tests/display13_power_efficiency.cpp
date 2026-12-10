#include "kern_display13_power_bridge.hpp"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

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

static void require(bool value, const char *message) {
    if (!value) {
        std::fprintf(stderr, "WEX_POWER_EFFICIENCY: %s\n", message);
        std::abort();
    }
}

using Display13Power::NativeBridge;
using Display13Power::Status;

static unsigned comparisons;

static bool compare(const NativeBridge &bridge, const PowerIO &device, unsigned port,
                    unsigned pipe) {
    auto before = device;
    auto after = device;
    before.reads.clear();
    after.reads.clear();
    const auto writes = device.writes;
    // The earlier public composition is an independent differential oracle.
    // These two component predicates keep their existing contracts.
    const bool expected = bridge.pipeHeld(before, pipe) && bridge.ddiHeld(before, port);
    const bool actual = bridge.outputHeld(after, port, pipe);
    require(actual == expected, "composite admission differs from component lease predicates");
    require(before.writes == writes && after.writes == writes,
            "read-only power admission wrote a register");
    require(before.regs == after.regs, "read-only power admission changed device state");
    if (actual) {
        require(before.reads == std::vector<uint32_t> {0x45404, 0x42000, 0x45404, 0x45454,
                                                     0x42000},
                "component oracle no longer observes the established power registers");
        require(after.reads == std::vector<uint32_t> {0x45404, 0x45454, 0x42000},
                "composite admission repeats a shared power-register read");
    }
    ++comparisons;
    return actual;
}

int main() {
    PowerIO device;
    NativeBridge bridge;
    require(bridge.begin(device, 0, 0x7F).status == Status::Complete, "boot power admission");
    require(bridge.adoptBootPath(1, 0, 0).status == Status::Complete, "boot lease handoff");
    require(bridge.getPG(device, 4).status == Status::Complete, "all pipe leases");
    for (unsigned port = 1; port < 7; ++port)
        require(bridge.getDDI(device, port).status == Status::Complete, "selected DDI lease");

    for (unsigned port = 0; port < 7; ++port) {
        for (unsigned pipe = 0; pipe < 3; ++pipe) {
            require(compare(bridge, device, port, pipe), "valid output rejected");
            // Request, enabled and fuse bits are independent observations.
            // Clear every bit separately, and retain positive irrelevant-bit cases.
            for (const auto reg : {0x45404U, 0x45454U, 0x42000U}) {
                for (unsigned bit = 0; bit < 32; ++bit) {
                    auto changed = device;
                    changed.regs[reg] &= ~(1U << bit);
                    compare(bridge, changed, port, pipe);
                }
                auto inaccessible = device;
                inaccessible.regs[reg] = UINT32_MAX;
                require(!compare(bridge, inaccessible, port, pipe), "all-ones MMIO admitted");
                inaccessible = device;
                inaccessible.unreadable = reg;
                require(!compare(bridge, inaccessible, port, pipe), "unmapped MMIO admitted");
            }
            // Every invocation must read the current registers. No readback
            // receipt may authorize an output after power loss or across wake.
            auto lost = device;
            lost.regs[0x45404] = 0;
            require(!compare(bridge, lost, port, pipe), "prior receipt survived power loss");
            require(compare(bridge, device, port, pipe), "restored output rejected");
        }
    }

    for (unsigned bad : {3U, 7U, UINT32_MAX})
        require(!compare(bridge, device, 0, bad), "invalid pipe admitted");
    for (unsigned bad : {7U, 32U, UINT32_MAX})
        require(!compare(bridge, device, bad, 0), "invalid port admitted");

    bridge.state.faulted = true;
    require(!compare(bridge, device, 0, 0), "faulted owner admitted");
    bridge.state.faulted = false;
    bridge.state.suspended = true;
    require(!compare(bridge, device, 0, 0), "suspended owner admitted");
    bridge.state.suspended = false;
    bridge.state.ready = false;
    require(!compare(bridge, device, 0, 0), "unready owner admitted");
    bridge.state.ready = true;
    bridge.begun = false;
    require(!compare(bridge, device, 0, 0), "unbegun native owner admitted");
    bridge.begun = true;

    const auto selected = bridge.selectedPorts;
    bridge.selectedPorts = 0;
    require(!compare(bridge, device, 0, 0), "unselected port admitted");
    bridge.selectedPorts = selected;
    auto *owner = bridge.ddiLease[0].owner;
    bridge.ddiLease[0].owner = nullptr;
    require(!compare(bridge, device, 0, 0), "foreign DDI lease admitted");
    bridge.ddiLease[0].owner = owner;
    const auto domains = bridge.ddiLease[0].domains;
    bridge.ddiLease[0].domains ^= 1U;
    require(!compare(bridge, device, 0, 0), "incomplete DDI lease admitted");
    bridge.ddiLease[0].domains = domains;
    const auto references = bridge.ddiRefs[0];
    bridge.ddiRefs[0] = 0;
    require(!compare(bridge, device, 0, 0), "unretained DDI admitted");
    bridge.ddiRefs[0] = references;

    const auto pg = bridge.pgRefs[3];
    bridge.pgRefs[3] = 0;
    require(!compare(bridge, device, 1, 2), "unretained pipe admitted");
    bridge.pgRefs[3] = pg;
    owner = bridge.pgLease[3].owner;
    bridge.pgLease[3].owner = nullptr;
    require(!compare(bridge, device, 1, 2), "foreign pipe lease admitted");
    bridge.pgLease[3].owner = owner;

    for (unsigned domain = 0; domain < Display13Power::Count; ++domain) {
        const auto refs = bridge.state.refs[domain];
        const auto owned = bridge.state.owned;
        bridge.state.refs[domain] = 0;
        for (unsigned port = 0; port < 7; ++port)
            for (unsigned pipe = 0; pipe < 3; ++pipe)
                compare(bridge, device, port, pipe);
        bridge.state.refs[domain] = refs;
        bridge.state.owned &= ~(1U << domain);
        for (unsigned port = 0; port < 7; ++port)
            for (unsigned pipe = 0; pipe < 3; ++pipe)
                compare(bridge, device, port, pipe);
        bridge.state.owned = owned;
    }
    std::printf("PASS %u composite power comparisons; successful output proof: 5 -> 3 MMIO "
                "reads, no writes/refcount changes; physical transitions remain unmodeled\n",
                comparisons);
}
