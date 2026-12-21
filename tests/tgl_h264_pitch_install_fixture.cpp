#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "kern_wxge_surface_pitch_receipt.hpp"

namespace {
unsigned cases;
void require(bool ok, const char *message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL scenario %u: %s\n", cases, message);
        std::abort();
    }
}
constexpr size_t Store = 0x77d13;
constexpr uint8_t Original[] {0x41,0x8b,0x4c,0x24,0xe0,0x01,0xc1,0x48,0x8b,0x55,0xa8,0x89,0x0c,0xb2};
enum class Fault {None, NoWrite, Partial, SilentPartial, ReportedFull, Retry, Permanent,
                  ForeignInitial, ForeignBeforeRestore, ForeignAfterRestore};
struct Plan {
    Fault fault {Fault::None};
    unsigned initial {7}, restore {3};
};
Plan plan;
unsigned writes, restores;
uint8_t foreign;
}

struct KernelPatcher {
    struct KextInfo {};
    struct LookupPatch {KextInfo *kext; const uint8_t *find, *replace; size_t size, count;};
    enum class Error {NoError, MemoryProtection};
    Error error {};
    bool wrongSymbol {};
    uintptr_t solveSymbol(size_t, const char *name, uintptr_t address, size_t) {
        return !wrongSymbol && !std::strcmp(name,
            "__ZN19IGAccelVideoContext29patch_codechal_command_bufferER24IOAccelCommandStreamInfoPj")
            ? address + 0x77a6e : 0;
    }
    void clearError() {error = Error::NoError;}
    Error getError() const {return error;}
    void restore(uint8_t *site, const uint8_t *bytes, size_t size) {
        ++restores;
        const bool partial = plan.fault == Fault::Permanent ||
            (plan.fault == Fault::Retry && restores == 1);
        std::memcpy(site, bytes, partial ? plan.restore : size);
        if (partial) error = Error::MemoryProtection;
        if (plan.fault == Fault::ForeignAfterRestore) site[0] = foreign;
    }
    void routeBlock(uintptr_t address, const uint8_t *bytes, size_t size) {
        auto *site = reinterpret_cast<uint8_t *>(address);
        ++writes;
        if (writes > 1) {restore(site, bytes, size); return;} // Baseline writer boundary.
        require(size == sizeof(Original), "unexpected production patch length");
        foreign = 0xa5;
        while (foreign == bytes[0] || foreign == Original[0]) ++foreign;
        if (plan.fault == Fault::None || plan.fault == Fault::ReportedFull)
            std::memcpy(site, bytes, size);
        else if (plan.fault != Fault::NoWrite)
            std::memcpy(site, bytes, plan.initial);
        if (plan.fault == Fault::ForeignInitial) site[0] = foreign;
        if (plan.fault != Fault::None && plan.fault != Fault::SilentPartial)
            error = Error::MemoryProtection;
    }
    void applyLookupPatch(const LookupPatch *patch, uint8_t *site, size_t length) {
        ++writes;
        require(patch->kext && length == sizeof(Original) + 1 &&
            patch->size == sizeof(Original) && patch->count == 1,
            "rollback exceeded its one-site boundary");
        require(!std::memcmp(patch->replace, Original, sizeof(Original)),
            "rollback did not request the independently recorded native bytes");
        if (plan.fault == Fault::ForeignBeforeRestore) site[0] = foreign;
        if (!std::memcmp(site, patch->find, patch->size))
            restore(site, patch->replace, patch->size);
        else error = Error::MemoryProtection;
    }
};

#include "kern_tgl_h264_surface_pitch.inc"

namespace {
KernelPatcher::KextInfo graphics;
// Independent fixed-donor instruction windows. The separate native replay
// verifies these against the exact Tahoe accelerator and VA driver digests.
struct Window {size_t offset; const char *hex;};
constexpr Window Windows[] {
    {0x77ac6,"498d4f184839c10f86c4000000"},
    {0x77bd2,"ff93780b000084c00f842b0200008b45d485c00f842f020000418b7424d889f1d1e983e107ffc983f905774c488d152302000048630c8a4801d1ffe1"},
    {0x77c53,"ffc8eb7c"},
    {0x77cd3,"418b7424d885f60f88a100000089f1c1e91980e11f4889c248d3e248d3e80fbae61e480f43c2c1ee0581e6ffff0f00488b4d90488d0cb14c39e90f8707010000"},
    {0x77d13,"418b4c24e001c1488b55a8890cb2"},
    {0x77d21,"418b4c24d889cad1ea83e20783fa057728be310000000fa3d6731e418b5424e04801d048c1e82048c1e90381e1fcff3f00488b55a889441104"},
    {0x77d5a,"4d3ba6280600000f87b3000000418b4424ec4983c414a801488b75c80f8535feffffe956fdffff"},
    {0x77e28,"2bfeffff2ffeffff3fffffffe6fdffffe6fdffff68feffff"},
};
unsigned nibble(char c) {return c <= '9' ? unsigned(c - '0') : unsigned(c - 'a' + 10);}
std::vector<uint8_t> image() {
    std::vector<uint8_t> data(0x77e40, 0xcc);
    for (const auto &window : Windows) {
        size_t at = window.offset;
        for (auto p = window.hex; *p;) {
            if (*p == ' ') {++p; continue;}
            data.at(at++) = static_cast<uint8_t>((nibble(p[0]) << 4) | nibble(p[1]));
            p += 2;
        }
    }
    return data;
}
void reset(Plan next = {}) {
    ++cases;
    plan = next;
    writes = restores = 0;
    TGLH264SurfacePitch::resume = 0;
}
TGLH264SurfacePitch::Status install(KernelPatcher &patcher, std::vector<uint8_t> &data,
                                  bool enabled = true, uint32_t pci = 0x46a38086) {
#ifdef H264_LEGACY_INSTALLER
    return TGLH264SurfacePitch::install(patcher, 0, reinterpret_cast<uintptr_t>(data.data()),
                                      data.size(), enabled, pci);
#else
    return TGLH264SurfacePitch::install(patcher, &graphics, 0, reinterpret_cast<uintptr_t>(data.data()),
                                      data.size(), enabled, pci);
#endif
}
bool original(const std::vector<uint8_t> &data) {
    return !std::memcmp(data.data() + Store, Original, sizeof(Original));
}
}

namespace XELP {
enum class OS {Tahoe, Other};
OS kernelOS(OS version) {return version;}
}
static unsigned properties;
static WXGESurfacePitch::State receipt;
void WXGESurfacePitch::publish(bool, State state, uint32_t) {receipt = state;}
struct IORegistryEntry {
    static IORegistryEntry *getRegistryRoot() {static IORegistryEntry root; return &root;}
    void setProperty(const char *name, bool value) {
        if (!std::strcmp(name, "TGLH264SurfacePitchReady") && value) properties |= 1U;
        if (!std::strcmp(name, "TGLH264SurfacePitchRollbackFailed") && value) properties |= 2U;
    }
};
bool admission(std::vector<uint8_t> &data, bool requested, bool tahoe,
               bool overridden, bool candidateReady) {
    KernelPatcher patcher;
    auto *currentGraphics = &graphics;
    (void)currentGraphics;
    const size_t index = 0, size = data.size();
    const uintptr_t address = reinterpret_cast<uintptr_t>(data.data());
    const auto version = tahoe ? XELP::OS::Tahoe : XELP::OS::Other;
    const struct Profile {
        uint32_t identity;
        bool override;
        bool overridden() const {return override;}
    } xeProfile {0x46a38086, overridden};
    const auto checkKernelArgument = [requested](const char *name) {
        return requested && !std::strcmp(name, "-wex-h264-pitch-fix");
    };
    properties = 0;
    // PRODUCTION_ADMISSION
    return candidateReady;
}

int main() {
    using Status = TGLH264SurfacePitch::Status;
    for (uint32_t pci : {0x46a38086U, 0x46808086U}) {
        reset(); auto data = image(); KernelPatcher patcher;
        require(install(patcher, data, true, pci) == Status::Installed && writes == 1,
                "valid pinned instruction windows must install");
        require(install(patcher, data, true, pci) == Status::Installed && writes == 1,
                "valid repeated installation must be read-only");
    }
    for (const auto fault : {Fault::NoWrite, Fault::Partial, Fault::SilentPartial, Fault::ReportedFull}) {
        reset({fault}); auto data = image(); KernelPatcher patcher;
        require(install(patcher, data) == Status::Unavailable && original(data) &&
                    !TGLH264SurfacePitch::resume, "failed route did not restore native bytes");
        plan = {}; writes = restores = 0;
        require(install(patcher, data) == Status::Installed,
                "successful restoration did not allow an independent install retry");
    }
    unsigned recovered = 0;
    for (unsigned prefix = 1; prefix <= sizeof(Original); ++prefix) {
        for (unsigned restored = 0; restored < sizeof(Original); ++restored) {
            reset({Fault::Retry, prefix, restored}); auto data = image(); KernelPatcher patcher;
            require(install(patcher, data) == Status::Unavailable && original(data) &&
                        !TGLH264SurfacePitch::resume, "owned partial rollback was not recovered");
            require(writes >= 2 && writes <= 3 && restores <= 2,
                    "rollback exceeded two bounded attempts");
            ++recovered;
        }
    }
    for (const auto fault : {Fault::Permanent, Fault::ForeignInitial,
                             Fault::ForeignBeforeRestore, Fault::ForeignAfterRestore}) {
        reset({fault}); auto data = image(); KernelPatcher patcher;
        require(install(patcher, data) == Status::RollbackFailed && !original(data) &&
                    TGLH264SurfacePitch::resume != 0, "incomplete rollback was not explicit");
        if (fault != Fault::Permanent)
            require(data.at(Store) == foreign, "rollback overwrote a foreign byte");
        const auto attempts = writes;
        require(install(patcher, data) == Status::RollbackFailed && writes == attempts,
                "failed rollback was treated as a fresh installation");
    }
    for (const auto &window : Windows) {
        reset(); auto data = image(); data.at(window.offset) ^= 1U; KernelPatcher patcher;
        require(install(patcher, data) == Status::Unavailable && writes == 0,
                "unsupported instruction window reached a writer");
    }
    for (unsigned gate = 0; gate < 5; ++gate) {
        reset(); auto data = image();
        const bool ready = admission(data, gate != 0, gate != 1, gate == 2, gate != 3);
        require(ready == (gate != 3) && writes == unsigned(gate == 4),
                "production eligibility changed");
    }
    for (const auto fault : {Fault::Retry, Fault::Permanent, Fault::ForeignInitial,
                             Fault::ForeignBeforeRestore, Fault::ForeignAfterRestore}) {
        reset({fault}); auto data = image();
        const bool recoveredRoute = fault == Fault::Retry;
        require(admission(data, true, true, false, true) == recoveredRoute,
                "production candidate admission ignored rollback result");
        require(properties == (recoveredRoute ? 0U : 2U),
                "readiness property disagreed with rollback state");
        require(receipt == WXGESurfacePitch::routeState(true, recoveredRoute ?
            WXGESurfacePitch::RouteResult::Unavailable : WXGESurfacePitch::RouteResult::RollbackFailed),
            "Graphics receipt disagreed with production admission");
    }
    std::printf("PASS H264 installer: %u scenarios, %u partial-route/restore combinations, bounded rollback and production admission\n",
                cases, recovered);
}
