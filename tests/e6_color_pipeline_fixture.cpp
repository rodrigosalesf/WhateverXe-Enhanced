// Production EDID -> port admission -> mode plan -> retained-mode consumer.
// Native objects, boot arguments, serialized MMIO and power acknowledgements
// are host boundaries. The existing donor replay tests the native pipe writer.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "kern_e6_display_quality.hpp"
#include "kern_alderlake_s.hpp"
#include "kern_display13_fb_topology.hpp"
#include "kern_display13_handoff.hpp"
#include "kern_display13_power_bridge.hpp"

static void require(bool condition, const char *message) {
    if (!condition) {
        std::fprintf(stderr, "E6 contract: %s\n", message);
        std::abort();
    }
}

template<class T> static void put(void *object, size_t offset, T value) {
    std::memcpy(static_cast<uint8_t *>(object) + offset, &value, sizeof(value));
}

struct OSObject {
    uint32_t bytes;
    const OSObject *getMetaClass() const { return this; }
    uint32_t getClassSize() const { return bytes; }
};

struct Map {
    std::map<uint32_t, uint32_t> words;
    std::vector<uint32_t> reads;
    std::vector<std::pair<uint32_t, uint32_t>> writes;

    uint32_t read(uint32_t reg) {
        reads.push_back(reg);
        const auto entry = words.find(reg);
        return entry == words.end() ? UINT32_MAX : entry->second;
    }
    void write(uint32_t reg, uint32_t value) {
        writes.emplace_back(reg, value);
        // Independent model of Request/State pairs in the power wells.
        if (reg == 0x45404)
            value = (value & ~0x5405U) | ((value & 0xA80AU) >> 1);
        if (reg == 0x45454 || reg == 0x45444)
            value = (value & ~0x1555U) | ((value & 0x2AAAU) >> 1);
        words[reg] = value;
    }
    void clearTrace() { reads.clear(); writes.clear(); }
};

struct Display13FBBootIO {
    Map *map;
    bool tcAuxSupported() { return false; }
    bool prepareTCAux(unsigned) { return false; }
    bool tcAuxHealthy(unsigned) { return false; }
    bool readable(uint32_t reg) { return map && map->words.count(reg); }
    uint32_t read(uint32_t reg) { return map->read(reg); }
    void write(uint32_t reg, uint32_t value) { map->write(reg, value); }
    void delayUs(unsigned) {}
};
using Display13FBSSTIO = Display13FBBootIO;

struct Context {
    void *controller {}, *access {};
    Map *map {};
    Display13Power::NativeBridge bridge;
    struct Pipe { void *memoryFramebuffer {}; bool destroyingPath {}; } pipe[3];
    bool clockFaulted {}, memoryFaulted {}, panelFaulted {}, clockStopped {};
} display13FBPower;

bool writerBound = true;
bool adlnWriterMappingBound() { return writerBound; }

struct SimpleLock { unsigned depth {}; } auxLock;
SimpleLock *tglAUXLock = &auxLock;
void IOSimpleLockLock(SimpleLock *lock) {
    require(lock && !lock->depth, "invalid panel cache lock");
    ++lock->depth;
}
void IOSimpleLockUnlock(SimpleLock *lock) {
    require(lock && lock->depth == 1, "unbalanced panel cache lock");
    --lock->depth;
}

struct IORegistryEntry {
    static IORegistryEntry *getRegistryRoot() { static IORegistryEntry root; return &root; }
    template<class... T> void setProperty(T...) {}
};

std::set<std::string> bootArguments;
bool checkKernelArgument(const char *name) { return bootArguments.count(name); }

struct XE {
    uint16_t tglDeviceId {0x46A3};
    bool tglActive {true}, tglPanelDepthReady {true}, adlsDisplaySelected {};
    bool display13FramebufferRequested {true}, display13FBSSTHooksReady {true};
    XELP::Profile xeProfile;
    XELP::VBT::Ports firmwarePorts;
    AlderLakeS::Wiring adlsWiring;
    Display13OutputWiring adlnOutputWiring;
    void *adlnPlatform {}, *adlnTopologyController {}, *tglObservationController {}, *tglPlatformCopy {};

    static uint32_t tglPanelDepthPort(void *);
    static void cachePanelDepth(void *, uint32_t, const uint8_t *, uint32_t);
    static void resetPanelDepth();
    bool e6SpatialDither(void *, unsigned, unsigned, uint32_t &, bool, bool *, unsigned *);
    static uint8_t *display13SSTPort(void *);
    static bool prepareDisplay13RGBMode(void *, void *, void *, uint32_t *, const void *, bool);
} state, *callbackXE = &state;

// PRODUCTION_CACHE
// PRODUCTION_METHODS

struct Fixture {
    alignas(void *) uint8_t controller[0x1C20] {}, framebuffer[0x4B90] {}, path[0x3730] {};
    alignas(void *) uint8_t port[0x640] {}, access[0x68] {}, timing[160] {};
    alignas(void *) uint8_t platform[Display13FBTopology::Bytes] {}, donor[Display13FBTopology::Bytes] {};
    uint8_t edid[128] {};
    uint32_t mode[60] {};
    unsigned pipe, ddi;
    Map map;

    Fixture(unsigned selectedPipe, unsigned selectedDDI) : pipe(selectedPipe), ddi(selectedDDI) {
        state = {};
        display13FBPower.~Context();
        new (&display13FBPower) Context;
        writerBound = true;
        bootArguments = {"-wex-e6-spatial", "-wex-e6-trunc", "-wex-e6-st1"};
        XE::resetPanelDepth();
        state.xeProfile.family = XELP::Family::AlderLakeP;
        state.xeProfile.display = XELP::Display::XeLPD;
        state.adlnOutputWiring.valid = true;
        state.adlnOutputWiring.panel = 1U << ddi;
        donor[0x12] = 9;
        for (unsigned d = 0; d < 9; ++d) {
            const uint32_t record[] = {d, d < 3 ? d + 1 : d + 6, 1, d < 3 ? 0U : 1U, 0x400, 0x201};
            std::memcpy(donor + 0x20 + 24 * d, record, sizeof(record));
        }
        const uint32_t panelRecord[] = {0, 0, 0, 0, 2, 0x18};
        std::memcpy(donor + 0x20, panelRecord, sizeof(panelRecord));
        require(Display13FBTopology::apply(platform, sizeof(platform), donor, state.adlnOutputWiring),
                "fixture platform was not admitted");
        state.adlnPlatform = platform;
        state.adlnTopologyController = state.tglObservationController = controller;
        state.firmwarePorts.status = XELP::VBT::Status::Valid;
        state.firmwarePorts.present = 1U << ddi;
        state.firmwarePorts.port[ddi].type = 0x1014;
        put(port, 0, uint32_t(sizeof(port)));
        put(port, 0x120, ddi);
        put(port, 0x548, static_cast<void *>(platform + 0x20 + 24 * ddi));
        put(port, 0x578, static_cast<void *>(access));
        put(controller, 0xC40, static_cast<void *>(access));
        put(framebuffer, 0x3FD8, int32_t(-1));
        put(framebuffer, 0x49E8, 1U);
        put(framebuffer, 0x49F0, static_cast<void *>(path));
        put(path, 0x3640, pipe);
        put(path, 0x3644, 2U);
        put(path, 0x3648, static_cast<void *>(port));
        put(timing, 0x88, uint16_t(1));
        put(timing, 0x8A, uint16_t(1)); // Physical 6-bpc timing, not a 30-bit surface.
        put(timing, 0x8E, uint16_t(1));
        put(framebuffer, 0x44FC, 2U);
        put(framebuffer, 0x4334, 7680U); // 1920 physical RGB pixels, 32-bit storage.
        auto &context = display13FBPower;
        context.controller = controller;
        context.access = access;
        context.map = &map;
        context.pipe[pipe].memoryFramebuffer = framebuffer;
        map.words = {{0x45404, 0}, {0x45454, 0}, {0x45444, 0}, {0x42000, 0x8E380000}};
        Display13FBBootIO power {&map};
        using Display13Power::Status;
        require(context.bridge.begin(power, ddi, 1U << ddi).status == Status::Complete,
                "fixture boot power was not admitted");
        if (pipe)
            require(context.bridge.getPG(power, pipe + 2).status == Status::Complete,
                    "fixture pipe power was not admitted");
        require(context.bridge.outputHeld(power, ddi, pipe), "fixture output power unavailable");
        const uint8_t header[] = {0, 255, 255, 255, 255, 255, 255, 0, 0x0D, 0xAE, 0xF5, 0x15};
        std::memcpy(edid, header, sizeof(header));
        edid[18] = 1;
        edid[19] = 4;
        edid[20] = 0x95;
        edid[75] = 0xFE;
        std::memcpy(edid + 77, "N156HGA-EA3", 11);
        edid[88] = 10;
        edid[89] = 32;
        checksum();
        XE::cachePanelDepth(port, 1, edid, 0);
        require(tglPanelDepthCache[ddi].reference && tglPanelDepthCache[ddi].maximum == 6,
                "reference EDID did not reach the production cache");
        nativePlan();
    }

    void checksum() {
        unsigned sum = 0;
        for (unsigned i = 0; i < 127; ++i) sum += edid[i];
        edid[127] = uint8_t(0U - sum);
    }
    void nativePlan(unsigned depth = 2) {
        for (unsigned i = 0; i < 60; ++i) mode[i] = 0x13570000U + i;
        mode[1] = 0x82000006U | ((ddi + 1) << 27) | (depth << 20);
        mode[3] = 1;
        mode[12] = 0x01000040;
        map.clearTrace();
    }
    bool plan(bool retained) {
        return XE::prepareDisplay13RGBMode(controller, framebuffer, path, mode, timing, retained);
    }
    void live(uint32_t value) {
        map.words[0x60400 + 0x1000 * pipe] = mode[1];
        map.words[0x60410 + 0x1000 * pipe] = mode[3];
        map.words[0x70030 + 0x1000 * pipe] = value;
        map.clearTrace();
    }
};

static void checkReference(unsigned pipe, unsigned ddi, bool st2) {
    Fixture f(pipe, ddi);
    if (st2) bootArguments.insert("-wex-e6-st2");
    const uint32_t expected = st2 ? 0x01800158 : 0x01800154;
    uint32_t before[60];
    std::memcpy(before, f.mode, sizeof(before));
    require(f.plan(false) && f.mode[12] == expected, "reference precision plan was lost");
    before[12] = expected;
    require(!std::memcmp(before, f.mode, sizeof(before)), "E6 altered link or unrelated mode parameters");
    require(f.map.reads.empty() && f.map.writes.empty(), "planning touched live registers");
    require(Display13FBMemory::field<uint16_t>(f.timing, 0x8A) == 1 &&
            Display13FBMemory::field<uint32_t>(f.framebuffer, 0x44FC) == 2 &&
            Display13FBMemory::field<uint32_t>(f.framebuffer, 0x4334) == 7680,
            "internal precision changed physical depth or framebuffer geometry");

    f.live(expected);
    require(f.plan(true), "valid reference mode was not retained");
    require(f.map.writes.empty(), "matching reference mode caused live writes");
    // Independent CI829 invariants: precision bit 23, truncation bit 8 and
    // dither type bits 3:2. A stale field requires the native full modeset.
    for (uint32_t lost : {0x800000U, 0x100U, 0x0CU, 0x10U, 0x800100U}) {
        f.live(expected ^ lost);
        require(!f.plan(true), "retained mode ignored color register loss");
        require(f.map.words[0x70030 + 0x1000 * pipe] == (expected ^ lost) && f.map.writes.empty(),
                "color recovery wrote the live pipe outside native modeset");
        // The native writer is separately executed in display13_boot_handoff_native.
        f.live(f.mode[12]);
        require(f.plan(true), "restored reference mode was not retained");
    }
    f.live(expected);
    f.map.words[0x45454] = 0;
    require(!f.plan(true) && f.map.writes.empty(), "power loss authorized a color write");
}

int main() {
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (unsigned ddi = 0; ddi < 2; ++ddi)
            for (bool st2 : {false, true}) checkReference(pipe, ddi, st2);

    for (unsigned failure = 0; failure < 10; ++failure) {
        Fixture f(0, 0);
        switch (failure) {
        case 0: f.edid[10] ^= 1; f.checksum(); break;
        case 1: f.edid[8] ^= 1; f.checksum(); break;
        case 2: f.edid[77] = 'X'; f.checksum(); break;
        case 3: f.edid[20] = 0xA5; f.checksum(); break;
        case 4: f.edid[127] ^= 1; break;
        case 5: f.edid[89] = 'X'; f.checksum(); break;
        case 6: f.edid[18] = 2; f.checksum(); break;
        case 7: f.edid[20] = 0x91; f.checksum(); break;
        case 8: break; // unsuccessful read must revoke the old reference identity
        case 9: break; // explicit cache reset, e.g. controller lifecycle
        }
        if (failure == 9) XE::resetPanelDepth();
        else XE::cachePanelDepth(f.port, 1, f.edid, failure == 8 ? 1 : 0);
        require(f.plan(false) && f.mode[12] == 0x01000040,
                "unqualified panel received reference policy");
        require(f.map.writes.empty(), "unqualified panel caused register writes");
    }

    for (unsigned failure = 0; failure < 10; ++failure) {
        Fixture f(1, 1);
        switch (failure) {
        case 0: state.tglDeviceId = 0x46A2; break;
        case 1: bootArguments.erase("-wex-e6-spatial"); break;
        case 2: state.tglPanelDepthReady = false; break;
        case 3: state.tglActive = false; break;
        case 4: state.firmwarePorts.port[1].type = 0x14; break; // external DP
        case 5: state.firmwarePorts.status = XELP::VBT::Status::Missing; break;
        case 6: tglPanelDepthCache[1].port = f.controller; break;
        case 7: put(f.port, 0x578, static_cast<void *>(f.controller)); break;
        case 8: put(f.timing, 0x8E, uint16_t(2)); break; // HDR
        case 9: f.port[0x117] = 1; break; // MST
        }
        require(f.plan(false) && f.mode[12] == 0x01000040,
                "foreign or disabled path received reference policy");
        require(f.map.writes.empty(), "foreign path caused register writes");
    }

    // A legitimate replacement 8/10/12-bpc stream follows the native output
    // code. The 6-bpc physical profile never forces a 10-bpc framebuffer/link.
    constexpr unsigned depthCodes[] = {0, 1, 3};
    constexpr uint32_t outputBits[] = {0, 0x20, 0x80};
    for (unsigned i = 0; i < 3; ++i) {
        Fixture f(2, 0);
        f.nativePlan(depthCodes[i]);
        const auto link = f.mode[1];
        require(f.plan(false) && f.mode[12] == (0x01000000U | outputBits[i]) && f.mode[1] == link,
                "reference policy forced unrelated stream depth");
    }

    for (uint32_t precision : {0U, 0x800000U})
        for (uint32_t truncate : {0U, 0x100U}) {
            Fixture f(2, 1);
            bootArguments = {"-wex-e6-spatial"};
            f.mode[12] |= precision | truncate;
            require(f.plan(false), "spatial control plan failed");
            const auto target = 0x01000050U | precision | truncate;
            require(f.mode[12] == target, "spatial policy changed native precision");
            f.live(target);
            require(f.plan(true), "matching spatial control was not retained");
            for (uint32_t lost : {0x800000U, 0x100U}) {
                f.live(target ^ lost);
                require(!f.plan(true), "spatial retention ignored native precision or rounding");
            }
        }

    require(!auxLock.depth, "panel cache lock leaked");
    std::puts("PASS E6 production EDID, port admission, ST1/ST2, independent pipe/DDI, depth isolation and register-loss recovery");
}
