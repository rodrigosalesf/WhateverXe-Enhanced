// Exercise the production two-call transaction, with only the Lilu writer and
// lid-route leaves modeled. Native AGDC single-path calls target 0x91672 in the
// pinned c004fc1a donor; both must remain native if the optional route fails.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "kern_framebuffer_training_native.hpp"

using Calls = FramebufferTrainingNative::SinglePathCalls;

static void check(bool value, const char *message) {
    if (!value) {
        std::fprintf(stderr, "PANEL_PATHS_CONTRACT: %s\n", message);
        std::abort();
    }
}

struct Fixture {
    std::vector<uint8_t> image = std::vector<uint8_t>(0x92000, 0xA5);
    static constexpr unsigned offsets[] = {0x6B97D, 0x6B98F};
    uint8_t original[2][8] {};
    Calls calls;
    unsigned writes {}, lidCalls {}, failAt {}, partial {};
    bool silent {}, lidReady {true}, refuseRestore {}, foreign {}, foreignOnRestore {};

    Fixture() {
        for (unsigned i = 0; i < 2; ++i) {
            const uint8_t tail[] = {0x85, 0xC0, 0x74};
            const int32_t delta = 0x91672 - (offsets[i] + 5);
            image[offsets[i]] = 0xE8;
            std::memcpy(image.data() + offsets[i] + 1, &delta, 4);
            std::memcpy(image.data() + offsets[i] + 5, tail, sizeof(tail));
            std::memcpy(original[i], image.data() + offsets[i], sizeof(original[i]));
        }
    }

    uintptr_t base() const { return reinterpret_cast<uintptr_t>(image.data()); }

    // A backward target varies every displacement byte independently of the
    // original forward call. A silent prefix must not accidentally be a full
    // semantic write merely because untouched bytes happen to match.
    bool prepare() { return calls.prepare(base(), base() - 0x1000000); }

    Calls::Install run() {
        return calls.install(base(), [&](uintptr_t address, const uint8_t *bytes, size_t length) {
            ++writes;
            const unsigned slot = address == base() + offsets[0] ? 0 : 1;
            check(address == base() + offsets[slot] && length == 5, "bounded call write");
            const bool restoring = !std::memcmp(bytes, original[slot], 5);
            if (restoring && foreignOnRestore) {
                image[offsets[slot]] = 0xCC;
                foreignOnRestore = false;
                return false;
            }
            if (restoring && refuseRestore)
                return false;
            if (writes == failAt) {
                std::memcpy(reinterpret_cast<void *>(address), bytes, partial);
                if (foreign)
                    image[offsets[slot]] = 0xCC;
                return silent;
            }
            std::memcpy(reinterpret_cast<void *>(address), bytes, length);
            return true;
        }, [&]() { ++lidCalls; return lidReady; });
    }

    void nativeCalls() const {
        for (unsigned i = 0; i < 2; ++i)
            check(!std::memcmp(image.data() + offsets[i], original[i], sizeof(original[i])),
                  "failed optional install preserves native calls and neighboring instructions");
    }

    void installedCalls() const {
        for (unsigned i = 0; i < 2; ++i) {
            int32_t delta {};
            std::memcpy(&delta, image.data() + offsets[i] + 1, 4);
            check(image[offsets[i]] == 0xE8 && int64_t(offsets[i]) + 5 + delta == -0x1000000,
                  "successful call reaches optional-path consumer");
            check(!std::memcmp(image.data() + offsets[i] + 5, original[i] + 5, 3),
                  "preserve native condition and branch");
        }
    }
};

int main() {
    {
        Fixture f;
        check(f.run() == Calls::Install::Restored && !f.writes && !f.lidCalls,
              "unprepared transaction is inert");
        check(f.prepare(), "fixed donor call admission");
        check(f.run() == Calls::Install::Complete && f.writes == 2 && f.lidCalls == 1,
              "complete install requires both calls and lid route");
        f.installedCalls();
    }
    for (unsigned site = 1; site <= 2; ++site) {
        for (unsigned prefix = 0; prefix <= 5; ++prefix) {
            for (bool silent : {false, true}) {
                if (silent && prefix == 5)
                    continue;
                Fixture f;
                check(f.prepare(), "admit baseline before injected writer fault");
                f.failAt = site; f.partial = prefix; f.silent = silent;
                check(f.run() == Calls::Install::Restored && !f.lidCalls,
                      "reported or silent partial write must reject and roll back");
                f.nativeCalls();
                f.failAt = 0; f.writes = 0;
                check(f.prepare() && f.run() == Calls::Install::Complete,
                      "clean rollback permits a fresh complete installation");
                f.installedCalls();
            }
        }
    }
    {
        Fixture f;
        check(f.prepare(), "admit baseline for lid failure");
        f.lidReady = false;
        check(f.run() == Calls::Install::Restored && f.lidCalls == 1,
              "lid failure restores both already-written native callers");
        f.nativeCalls();
    }
    for (bool duringRestore : {false, true}) {
        Fixture f;
        check(f.prepare(), "admit baseline for foreign bytes");
        f.failAt = 2; f.partial = 5;
        f.foreign = !duringRestore; f.foreignOnRestore = duringRestore;
        check(f.run() == Calls::Install::Faulted, "foreign instruction keeps shared startup closed");
        check(f.image[Fixture::offsets[1]] == 0xCC, "never overwrite a foreign instruction");
        check(!std::memcmp(f.image.data() + Fixture::offsets[0], f.original[0], 8),
              "restore the independent owned caller");
    }
    {
        Fixture f;
        check(f.prepare(), "admit baseline for restoration failure");
        f.lidReady = false; f.refuseRestore = true;
        check(f.run() == Calls::Install::Faulted && f.writes == 6,
              "bounded failed restoration cannot authorize external-only startup");
    }
    for (unsigned site = 0; site < 2; ++site) {
        Fixture f;
        f.image[Fixture::offsets[site] + 6] ^= 1;
        check(!f.prepare() && f.run() == Calls::Install::Restored && !f.writes && !f.lidCalls,
              "changed donor guard rejects before all writes");
    }
    std::puts("PASS: optional panel call transaction, lid failure, ownership and bounded rollback");
}
