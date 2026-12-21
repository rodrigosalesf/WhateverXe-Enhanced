// Execute the production pre/post-gamma wrappers and their real GMBus writer.
// Native table generation, callbacks, object bytes and MMIO are boundaries;
// source curves and expected endpoint units are independent fixed fixtures.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <vector>
#include "kern_display13_color.hpp"
#include "kern_display13_fb_memory.hpp"
#include "kern_display13_cursor.hpp"
#include "kern_display13_wm.hpp"
#include "kern_tgl_port_map.hpp"
#include "kern_xelp_platform.hpp"

static void require(bool condition, const char *message) {
    if (!condition) {
        std::fprintf(stderr, "E6 gamma contract: %s\n", message);
        std::abort();
    }
}
template<class T> static void put(void *object, size_t offset, T value) {
    std::memcpy(static_cast<uint8_t *>(object) + offset, &value, sizeof(value));
}
template<class T, size_t N> constexpr size_t arrsize(const T (&)[N]) { return N; }
#define FunctionCast(fn, pointer) reinterpret_cast<decltype(&fn)>(pointer)

uintptr_t threadIdentity = 1;
void *current_thread() { return reinterpret_cast<void *>(threadIdentity); }
struct IORegistryEntry {
    static IORegistryEntry *getRegistryRoot() { static IORegistryEntry root; return &root; }
    template<class... T> void setProperty(T...) {}
};
struct Map {};
struct Display13FBDBUFIO {
    Map *map;
    uint32_t read(uint32_t) { require(false, "gamma upload reached unrelated arbitration MMIO"); return 0; }
};
struct Context {
    void *access {};
    Map *map {};
    volatile uintptr_t arbitrationWriterBase {};
    bool engineEnabled {};
} display13FBPower;
bool display13TraceEnabled = false;
void adlnObserveGMBus(bool, uint64_t, uint32_t, uintptr_t, uintptr_t) {}

struct XE {
    bool display13FramebufferRequested {true}, display13BootReady {true};
    XELP::Profile xeProfile;
    uintptr_t adlnComboPLLFractionCaller {}, adlnGMBusFunction {};
    void *adlnTopologyController {};
    uintptr_t orgAlderLakeNPreGamma {}, orgAlderLakeNGamma10 {}, adlnGammaTableUpdate {}, orgDisplay13GMBusWrite {};
    static void wrapAlderLakeNPreGamma(void *, void *, uint32_t);
    static void wrapAlderLakeNGammaTable(void *, uint16_t *);
    static void wrapAlderLakeNGamma10(void *, void *, uint32_t);
    static void wrapDisplay13GMBusWrite(void *, uint64_t, uint32_t);
    static bool display13DeferClock(void *, uint64_t, uint32_t, uintptr_t) { return false; }
    static void comboClockTranslateWrite(void *, unsigned long &, uint32_t &, uintptr_t) {}
} state, *callbackXE = &state;

// PRODUCTION_STATE
// PRODUCTION_METHODS

struct Write { void *access; uint64_t reg; uint32_t value; };
std::vector<Write> writes;
void nativeWrite(void *access, uint64_t reg, uint32_t value) { writes.push_back({access, reg, value}); }
void nativeTable(void *, uint16_t *) {}

enum class Fault {
    None, MissingTable, DoubleTable, MissingWrite, ExcessWrite, MismatchedWrite,
    LateTable, Nested, ForeignThread, ForeignAccess, ForeignPipe, WrongEndpoint
};
Fault fault = Fault::None;
std::array<uint16_t, 3072> postGammaSource;
std::array<uint32_t, 35> preGamma;
void *foreignAccess {};
bool nested = false;

void nativePost(void *path, void *, uint32_t control) {
    if (control == 99) return;
    using Display13FBMemory::field;
    auto fb = field<void *>(path, 0x32B0);
    auto access = field<void *>(fb, 0x4A40);
    auto index = field<uint32_t>(path, 0x14);
    auto data = field<uint32_t>(path, 0x18);
    if (fault != Fault::MissingTable && fault != Fault::LateTable)
        XE::wrapAlderLakeNGammaTable(path, postGammaSource.data());
    if (fault == Fault::DoubleTable)
        XE::wrapAlderLakeNGammaTable(path, postGammaSource.data());
    if (fault == Fault::Nested && !nested) {
        nested = true;
        XE::wrapAlderLakeNGamma10(path, nullptr, 99);
        nested = false;
    }
    if (fault == Fault::ForeignThread) threadIdentity = 2;
    if (fault == Fault::ForeignAccess) access = foreignAccess;
    if (fault == Fault::ForeignPipe) { index += 0x800; data += 0x800; }
    XE::wrapDisplay13GMBusWrite(access, index, 0);
    const auto count = fault == Fault::MissingWrite ? 1023U : fault == Fault::ExcessWrite ? 1025U : 1024U;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned at = i % 1024;
        uint32_t packed = (uint32_t(postGammaSource[at]) << 20) |
                          (uint32_t(postGammaSource[1024 + at]) << 10) | postGammaSource[2048 + at];
        if (fault == Fault::MismatchedWrite && i == 511) packed ^= 1;
        XE::wrapDisplay13GMBusWrite(access, data, packed);
    }
    if (fault == Fault::LateTable)
        XE::wrapAlderLakeNGammaTable(path, postGammaSource.data());
    for (unsigned group = 0; group < 2; ++group)
        for (unsigned channel = 0; channel < 3; ++channel) {
            const auto endpoint = index + (group ? 0x30 : 0x20) + 4 * channel;
            const auto value = fault == Fault::WrongEndpoint ? 1024U : postGammaSource[1024 * channel + 1023];
            XE::wrapDisplay13GMBusWrite(access, endpoint, value);
        }
    threadIdentity = 1;
}

void nativePre(void *path, void *, uint32_t) {
    using Display13FBMemory::field;
    const auto fb = field<void *>(path, 0x32B0);
    const auto access = field<void *>(fb, 0x4A40);
    const auto index = field<uint32_t>(path, 0xC);
    const auto data = field<uint32_t>(path, 0x10);
    XE::wrapDisplay13GMBusWrite(access, index, 0);
    for (auto value : preGamma) XE::wrapDisplay13GMBusWrite(access, data, value);
}

struct Fixture {
    alignas(void *) uint8_t path[0x3730] {}, framebuffer[0x4B90] {}, access[0x68] {}, otherAccess[0x68] {};
    unsigned pipe;
    explicit Fixture(unsigned selectedPipe) : pipe(selectedPipe) {
        state = {};
        state.xeProfile.display = XELP::Display::XeLPD;
        state.orgAlderLakeNPreGamma = reinterpret_cast<uintptr_t>(nativePre);
        state.orgAlderLakeNGamma10 = reinterpret_cast<uintptr_t>(nativePost);
        state.adlnGammaTableUpdate = reinterpret_cast<uintptr_t>(nativeTable);
        state.orgDisplay13GMBusWrite = reinterpret_cast<uintptr_t>(nativeWrite);
        display13FBPower.access = access;
        foreignAccess = otherAccess;
        put(path, 0x32B0, static_cast<void *>(framebuffer));
        put(framebuffer, 0x4A40, static_cast<void *>(access));
        put(path, 0x3640, pipe);
        put(path, 0xC, 0x4A484U + 0x800 * pipe);
        put(path, 0x10, 0x4A488U + 0x800 * pipe);
        put(path, 0x14, 0x4A400U + 0x800 * pipe);
        put(path, 0x18, 0x4A404U + 0x800 * pipe);
        framebuffer[0x4232] = 6;
        for (unsigned i = 0; i < 1024; ++i) {
            postGammaSource[i] = uint16_t(i);
            postGammaSource[1024 + i] = uint16_t((i + 1) / 2);
            postGammaSource[2048 + i] = uint16_t((i + 3) / 4);
        }
        for (unsigned i = 0; i < 33; ++i) preGamma[i] = i * i * 61;
        preGamma[33] = 3 * 65536;
        preGamma[34] = 7 * 65536;
        fault = Fault::None;
        writes.clear();
    }
};

static void postCase(unsigned pipe, Fault selected, bool userGamma = true) {
    Fixture f(pipe);
    fault = selected;
    if (!userGamma) f.framebuffer[0x4232] = 2;
    XE::wrapAlderLakeNGamma10(f.path, nullptr, 6);
    const unsigned count = fault == Fault::MissingWrite ? 1023 : fault == Fault::ExcessWrite ? 1025 : 1024;
    require(writes.size() == 1 + count + 6, "post-gamma changed native write count");
    // Foreign traffic must retain the native destination as well as its data.
    const auto expectedAccess = selected == Fault::ForeignAccess ? f.otherAccess : f.access;
    const auto expectedIndex = 0x4A400U + 0x800 * (pipe + (selected == Fault::ForeignPipe ? 1U : 0U));
    require(writes[0].access == expectedAccess && writes[0].reg == expectedIndex && writes[0].value == 0,
            "post-gamma index destination or value changed");
    const uint32_t expected[] = {65536, 32800, 16400};
    for (unsigned i = 0; i < 6; ++i) {
        const auto endpoint = expectedIndex + (i < 3 ? 0x20 : 0x30) + 4 * (i % 3);
        require(writes[1 + count + i].access == expectedAccess && writes[1 + count + i].reg == endpoint,
                "post-gamma endpoint changed pipe or owner");
        const auto wanted = selected == Fault::WrongEndpoint ? 1024U :
            selected == Fault::None && userGamma ? expected[i % 3] : postGammaSource[(i % 3) * 1024 + 1023];
        require(writes[1 + count + i].value == wanted,
                selected == Fault::None ? "valid endpoint units changed" : "incomplete upload changed endpoint units");
    }
    for (unsigned i = 0; i < count; ++i) {
        require(writes[1 + i].access == expectedAccess && writes[1 + i].reg == expectedIndex + 4,
                "post-gamma packed data changed pipe or owner");
        const auto at = i % 1024;
        auto expectedWord = (uint32_t(postGammaSource[at]) << 20) |
                            (uint32_t(postGammaSource[1024 + at]) << 10) | postGammaSource[2048 + at];
        if (selected == Fault::MismatchedWrite && i == 511) expectedWord ^= 1;
        require(writes[1 + i].value == expectedWord, "post-gamma altered color channel precision");
    }
    for (const auto &slot : adlnGammaObservations)
        require(!slot.thread, "post-gamma retained upload ownership");
}

int main() {
    for (unsigned pipe = 0; pipe < 3; ++pipe) {
        // Always follow a full upload with damaged/partial uploads. Dirty
        // slot storage from an earlier success cannot authorize a new one.
        postCase(pipe, Fault::None);
        postCase(pipe, Fault::None, false);
        for (const auto invalid : {Fault::MissingTable, Fault::DoubleTable, Fault::MissingWrite,
                                  Fault::ExcessWrite, Fault::MismatchedWrite, Fault::LateTable,
                                  Fault::Nested, Fault::ForeignThread, Fault::ForeignAccess,
                                  Fault::ForeignPipe, Fault::WrongEndpoint})
            postCase(pipe, invalid);

        Fixture f(pipe);
        XE::wrapAlderLakeNPreGamma(f.path, nullptr, 6);
        require(writes.size() == 132, "pre-gamma upload lost extended knots or subdivision");
        const auto index = 0x4A484U + 0x800 * pipe;
        require(writes[0].reg == index && writes[0].value == 0, "pre-gamma index changed");
        for (unsigned i = 0; i < 131; ++i)
            require(writes[1 + i].reg == index + 4 && writes[1 + i].access == f.access,
                    "pre-gamma wrote another pipe or owner");
        for (unsigned i = 0; i < 33; ++i)
            require(writes[1 + 4 * i].value == i * i * 61, "pre-gamma replaced a reference curve knot");
        const uint32_t dark[] = {0, 15, 31, 46, 61, 107, 153, 198, 244};
        for (unsigned i = 0; i < 9; ++i)
            require(writes[1 + i].value == dark[i], "near-black gamma precision was truncated");
        require(writes[130].value == 196608 && writes[131].value == 458752,
                "pre-gamma clipped extended dynamic range");
        for (const auto &slot : adlnPreGammaUploads)
            require(!slot.thread, "pre-gamma retained upload ownership");

        // An unbound owner must preserve the native upload, with no invented
        // successful conversion from two equal null access identities.
        writes.clear();
        display13FBPower.access = nullptr;
        put(f.framebuffer, 0x4A40, static_cast<void *>(nullptr));
        XE::wrapAlderLakeNPreGamma(f.path, nullptr, 6);
        require(writes.size() == 36, "missing access owner authorized LUT conversion");
        for (unsigned i = 0; i < 35; ++i)
            require(writes[1 + i].value == preGamma[i], "unbound LUT was modified");
    }
    std::puts("PASS production gamma wrappers: complete verified RGB tables, nonlinear near-black LUT, full 3.16 endpoints and owner isolation");
}
