"""Exercise the production VCS2 installer with bounded patch-write failures.

Lilu's byte writer and the IORegistry sink are modeled. The native fuse-to-ring
replay remains adlp_video_route_native; this host check does not establish
kernel writer serialization, page protection or physical engine execution.
"""

import argparse
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import checked_exec

FIXTURE = r'''
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static void require(bool condition, const char *message) {
    if (!condition) {
        std::fprintf(stderr, "VCS2 install contract: %s\n", message);
        std::abort();
    }
}

struct IORegistryEntry {
    unsigned publications {0};
    bool rollbackFailed {false};

    static IORegistryEntry *getRegistryRoot() {
        static IORegistryEntry entry;
        return &entry;
    }

    void setProperty(const char *name, bool value) {
        require(std::strcmp(name, "TGLVideoRoutingRollbackFailed") == 0,
                "rollback status uses the native registry key");
        ++publications;
        rollbackFailed = value;
    }
};

// Immutable native inputs and expected replacements, independent of the
// source extractor. Context type and physical instance must change together.
static constexpr std::array<size_t, 3> Offsets {0x25C8E, 0xB09B0, 0xBE8A0};
static constexpr uint8_t Startup[] {0x41, 0xF6, 0x85, 0, 0x13, 0, 0, 8};
static constexpr uint8_t RoutedStartup[] {0x41, 0xF6, 0x85, 0, 0x13, 0, 0, 16};
static constexpr uint8_t Context[] {3, 0, 8, 0, 1, 0, 0, 0, 0, 0, 0, 0};
static constexpr uint8_t RoutedContext[] {4, 0, 8, 0, 1, 0, 0, 0, 2, 0, 0, 0};

enum class Fault { None, Ignore, IgnoreSuccess, Prefix, PrefixSuccess, CompleteError, Foreign };
enum class RestoreFault { None, Ignore, PrefixOnce, ForeignBeforeCompare };
enum class PriorFault { None, Original, Foreign };

struct KernelPatcher {
    enum class Error { NoError, Failed };
    struct LookupPatch {
        void *owner;
        const uint8_t *from, *to;
        size_t length, count;
    };

    uint8_t *base;
    Fault fault {Fault::None};
    unsigned faultSite {0};
    RestoreFault restoreFault {RestoreFault::None};
    unsigned restoreSite {0};
    PriorFault priorFault {PriorFault::None};
    unsigned priorSite {0};
    bool foreignAfterStartupRestore {false};
    Error error {Error::NoError};
    std::array<unsigned, 3> writes {}, restores {};
    std::vector<unsigned> order {};

    void clearError() { error = Error::NoError; }
    Error getError() const { return error; }

    void applyLookupPatch(LookupPatch *patch, uint8_t *site, size_t span) {
        size_t index = 0;
        while (index < Offsets.size() && site != base + Offsets[index])
            ++index;
        require(index < Offsets.size(), "write stays within the three owned sites");
        const auto *original = index == 0 ? Startup : Context;
        const auto *replacement = index == 0 ? RoutedStartup : RoutedContext;
        const auto length = index == 0 ? sizeof(Startup) : sizeof(Context);
        require(patch->length == length && span == length + 1 && patch->count == 1,
                "bounded Lilu replacement preserves the native span");
        const bool restoring = std::memcmp(patch->to, original, length) == 0;
        require(restoring || std::memcmp(patch->to, replacement, length) == 0,
                "replacement preserves native context type and physical instance");
        if (restoring) {
            ++restores[index];
            order.push_back(static_cast<unsigned>(index) + 3);
            // A different writer changes a byte after the restore snapshot.
            // The expected-from comparison must reject the stale snapshot.
            if (index == restoreSite && restoreFault == RestoreFault::ForeignBeforeCompare)
                site[1] ^= 0x80U;
        } else {
            ++writes[index];
            order.push_back(static_cast<unsigned>(index));
        }
        if (std::memcmp(site, patch->from, length) != 0) {
            error = Error::Failed;
            return;
        }
        if (restoring && index == restoreSite) {
            if (restoreFault == RestoreFault::Ignore) {
                error = Error::Failed;
                return;
            }
            if (restoreFault == RestoreFault::PrefixOnce && restores[index] == 1) {
                std::memcpy(site, patch->to, length / 2);
                error = Error::Failed;
                return;
            }
        }
        if (!restoring && index == faultSite && fault != Fault::None) {
            if (fault == Fault::Prefix || fault == Fault::PrefixSuccess)
                std::memcpy(site, patch->to, 1);
            if (fault == Fault::CompleteError || fault == Fault::Foreign)
                std::memcpy(site, patch->to, length);
            if (fault == Fault::Foreign)
                site[1] ^= 0x80U;
            error = fault == Fault::IgnoreSuccess || fault == Fault::PrefixSuccess ?
                Error::NoError : Error::Failed;
            return;
        }
        std::memcpy(site, patch->to, length);
        if (restoring && index == 0 && foreignAfterStartupRestore) {
            // Per-site success is insufficient if an earlier restored site
            // changes before the transaction's final aggregate readback.
            auto *media = base + Offsets[2];
            require(restores[2] == 1 && std::memcmp(media, Context, sizeof(Context)) == 0,
                    "late foreign write follows the successful media restore");
            media[1] ^= 0x80U;
        }
        if (!restoring && index == 2 && priorFault != PriorFault::None) {
            require(priorSite < 2, "late fault changes an earlier site only");
            auto *earlier = base + Offsets[priorSite];
            if (priorFault == PriorFault::Original) {
                const auto *before = priorSite == 0 ? Startup : Context;
                const auto count = priorSite == 0 ? sizeof(Startup) : sizeof(Context);
                std::memcpy(earlier, before, count);
            } else {
                earlier[1] ^= 0x80U;
            }
        }
    }
};

struct Outcome { bool ready, rollbackFailed; };

static Outcome install(KernelPatcher &patcher, size_t size,
                       bool mobilePrimaryVCS2 = true, bool urbReady = true) {
    const auto address = reinterpret_cast<uintptr_t>(patcher.base);
    void *currentGraphics = nullptr;
    auto &registry = *IORegistryEntry::getRegistryRoot();
    registry = {};
    PRODUCTION_INSTALL
    require(registry.publications == 1, "rollback status is published exactly once");
    return {videoRoutingReady, registry.rollbackFailed};
}

static std::vector<uint8_t> donor() {
    std::vector<uint8_t> image(0xBE8B0, 0xA5);
    std::memcpy(image.data() + Offsets[0], Startup, sizeof(Startup));
    std::memcpy(image.data() + Offsets[1], Context, sizeof(Context));
    std::memcpy(image.data() + Offsets[2], Context, sizeof(Context));
    return image;
}

static void setRouted(std::vector<uint8_t> &image, unsigned site) {
    const auto *bytes = site == 0 ? RoutedStartup : RoutedContext;
    const auto length = site == 0 ? sizeof(RoutedStartup) : sizeof(RoutedContext);
    std::memcpy(image.data() + Offsets[site], bytes, length);
}

int main() {
    const auto original = donor();
    {
        auto image = original, expected = original;
        KernelPatcher patcher {image.data()};
        patcher.error = KernelPatcher::Error::Failed;
        const auto result = install(patcher, image.size());
        for (unsigned site = 0; site < 3; ++site)
            setRouted(expected, site);
        require(result.ready && !result.rollbackFailed && image == expected,
                "successful installation selects the same real engine at all sites");
        require(patcher.order == std::vector<unsigned> {0, 1, 2},
                "successful installation preserves native write order");
        require(patcher.getError() == KernelPatcher::Error::NoError,
                "stale incoming patcher error does not reject successful writes");
    }
    for (unsigned gate = 0; gate < 3; ++gate) {
        auto image = original;
        KernelPatcher patcher {image.data()};
        const auto result = install(patcher, gate == 2 ? 0xBE8AC : image.size(),
                                    gate != 0, gate != 1);
        require(result.ready == (gate == 0) && !result.rollbackFailed &&
                image == original && patcher.order.empty(),
                "native routing, unavailable URB and short donor preserve admission");
    }
    for (unsigned site = 0; site < 3; ++site) {
        auto image = original;
        image[Offsets[site] + 1] ^= 0x80U;
        const auto before = image;
        KernelPatcher patcher {image.data()};
        const auto result = install(patcher, image.size());
        require(!result.ready && !result.rollbackFailed && image == before && patcher.order.empty(),
                "every donor signature is checked before the first write");
    }
    for (unsigned site = 0; site < 3; ++site) {
        for (const auto fault : {Fault::Ignore, Fault::IgnoreSuccess, Fault::Prefix,
                                 Fault::PrefixSuccess, Fault::CompleteError}) {
            auto image = original;
            KernelPatcher patcher {image.data()};
            patcher.fault = fault;
            patcher.faultSite = site;
            const auto result = install(patcher, image.size());
            require(!result.ready, "failed installation never admits the accelerator");
            require(image == original && !result.rollbackFailed,
                    "failed installation restores the complete donor");
            for (unsigned later = site + 1; later < 3; ++later)
                require(patcher.writes[later] == 0 && patcher.restores[later] == 0,
                        "no unattempted site is written during failure or restoration");
        }
    }
    {
        auto image = original;
        KernelPatcher patcher {image.data()};
        patcher.fault = Fault::CompleteError;
        patcher.faultSite = 2;
        const auto result = install(patcher, image.size());
        require(!result.ready && !result.rollbackFailed && image == original &&
                patcher.order == std::vector<unsigned> {0, 1, 2, 5, 4, 3},
                "rollback reverses all attempted writes including the failed one");
    }
    {
        auto image = original, expected = original;
        KernelPatcher patcher {image.data()};
        patcher.fault = Fault::CompleteError;
        patcher.faultSite = 2;
        patcher.foreignAfterStartupRestore = true;
        expected[Offsets[2] + 1] ^= 0x80U;
        const auto result = install(patcher, image.size());
        require(!result.ready, "a late foreign write never admits a failed installation");
        require(result.rollbackFailed,
                "final rollback readback publishes a late foreign write");
        require(image == expected && patcher.order == std::vector<unsigned> {0, 1, 2, 5, 4, 3},
                "late foreign bytes survive the completed reverse restoration");
    }
    for (unsigned site = 0; site < 3; ++site) {
        for (const auto restoreFault : {RestoreFault::Ignore, RestoreFault::PrefixOnce,
                                       RestoreFault::ForeignBeforeCompare}) {
            auto image = original;
            KernelPatcher patcher {image.data()};
            patcher.fault = Fault::CompleteError;
            patcher.faultSite = 2;
            patcher.restoreFault = restoreFault;
            patcher.restoreSite = site;
            const auto result = install(patcher, image.size());
            require(!result.ready, "restoration never promotes a failed installation");
            if (restoreFault == RestoreFault::PrefixOnce) {
                require(image == original && !result.rollbackFailed && patcher.restores[site] == 2,
                        "a partial rollback is retried and verified");
            } else {
                auto expected = original;
                setRouted(expected, site);
                if (restoreFault == RestoreFault::ForeignBeforeCompare)
                    expected[Offsets[site] + 1] ^= 0x80U;
                require(image == expected && result.rollbackFailed,
                        "failed rollback reports residual bytes and restores other owned sites");
                require(patcher.restores[site] == (restoreFault == RestoreFault::Ignore ? 2U : 1U),
                        "rollback is bounded and rejects a foreign snapshot");
            }
            require(patcher.order.size() <= 9, "all write attempts remain bounded");
        }
    }
    for (unsigned site = 0; site < 3; ++site) {
        auto image = original, expected = original;
        KernelPatcher patcher {image.data()};
        patcher.fault = Fault::Foreign;
        patcher.faultSite = site;
        setRouted(expected, site);
        expected[Offsets[site] + 1] ^= 0x80U;
        const auto result = install(patcher, image.size());
        require(!result.ready && result.rollbackFailed && image == expected &&
                patcher.restores[site] == 0,
                "foreign bytes are preserved while prior owned writes are restored");
    }
    for (unsigned earlier = 0; earlier < 2; ++earlier) {
        for (const auto fault : {PriorFault::Original, PriorFault::Foreign}) {
            auto image = original, expected = original;
            KernelPatcher patcher {image.data()};
            patcher.priorSite = earlier;
            patcher.priorFault = fault;
            const auto result = install(patcher, image.size());
            const bool foreign = fault == PriorFault::Foreign;
            if (foreign) {
                setRouted(expected, earlier);
                expected[Offsets[earlier] + 1] ^= 0x80U;
            }
            require(!result.ready && result.rollbackFailed == foreign && image == expected,
                    "final admission rechecks all three sites after the last write");
            require(patcher.order.size() <= 9, "late mutation recovery remains bounded");
        }
    }
    std::puts("PASS: production VCS2 installer rollback, registry publication, ownership and admission");
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default=None)
    parser.add_argument(
        "--sanitizers", choices=("address,undefined", "undefined"), default="address,undefined",
        help="CI requires the default; undefined alone is a supplemental host run",
    )
    args = parser.parse_args()
    compiler = checked_exec.find_compiler() if args.compiler is None else args.compiler
    source = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
    start = source.index("bool videoRoutingReady =")
    publication = ('IORegistryEntry::getRegistryRoot()->setProperty('
                   '"TGLVideoRoutingRollbackFailed",videoRoutingRollbackFailed);')
    end = source.index(publication, start) + len(publication)
    body = source[start:end]
    code = FIXTURE.replace("PRODUCTION_INSTALL", body)
    with tempfile.TemporaryDirectory(prefix="wex-video-route-install-") as directory:
        directory = Path(directory)
        path = directory / "fixture.cpp"
        path.write_text(code)
        for name, flags in (("debug", []), ("ndebug", ["-DNDEBUG"])):
            output = directory / name
            subprocess.run([
                compiler, "-std=c++17", "-O1", "-g",
                f"-fsanitize={args.sanitizers}", "-fno-sanitize-recover=all",
                "-fno-omit-frame-pointer", *flags, str(path), "-o", str(output),
            ], check=True)
            subprocess.run([str(output)], check=True)


if __name__ == "__main__":
    main()
