#!/usr/bin/env python3
"""Execute the production IOSurface policy installer against modeled writes.

The fixed donor instruction windows are independent fixture inputs. Ignored,
partial, reported and silent write failures must preserve native bytes or make
incomplete rollback explicit. The fixture also checks foreign-byte ownership,
joint readback and retry. No kernel writer, IOSurface allocator or GPU runs here.
The existing tgl_iosurface_compression native mode qualifies the donor bytes and
executes the policy writers; accelerator_resources protects admission separately.
"""

import argparse
from pathlib import Path
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", default="clang++")
parser.add_argument(
    "--sanitizer", default="address,undefined", choices=("address,undefined", "undefined")
)
args = parser.parse_args()

source = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
start = source.index("static const uint8_t iosCCSNative[]")
end_marker = (
    'IORegistryEntry::getRegistryRoot()->setProperty("TGLIOSurfaceCCSRollbackFailed",'
    "iosCCSRollbackFailed);"
)
end = source.index(end_marker, start) + len(end_marker)
installer = source[start:end]
mutations = {
    "omit_rollback": (
        "if (!iosCCSOK) {",
        "if (false) {",
        "failed installation retained modified bytes",
    ),
    "overwrite_foreign": (
        "if (observed[i]!=original[i] && observed[i]!=replacement[i]) return;",
        "if (replacement==nullptr) return;",
        "rollback overwrote foreign-owned instruction bytes",
    ),
    "omit_joint_readback": (
        "!memcmp(reinterpret_cast<void *>(address+0x246D9),&iosCCSInitial[0],sizeof(iosCCSInitial)) &&",
        "true &&",
        "stale first-site readback admitted policy",
    ),
}
cases = [("production", installer, None)]
for name, (before, after, expected) in mutations.items():
    if installer.count(before) != 1:
        raise SystemExit(f"{name}: mutation no longer identifies exactly one production expression")
    cases.append((name, installer.replace(before, after, 1), expected))

harness = r"""
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using mach_vm_address_t = uintptr_t;

// Tahoe Graphics 0.4.6, accelerator SHA-256:
// 6c8ab6cce50b9529679ee4fdf5b1c37d091677d945076f41cb4b7f8196c51449.
// Seed expectations independently; do not derive them from installer arrays.
static constexpr uint8_t NativeInitial[] {
    0x45, 0x88, 0xbd, 0x74, 0x14, 0, 0, 0x45, 0x38, 0xbd, 0x8c, 0x12, 0, 0,
    0x75, 0x0e, 0x41, 0xf6, 0x06, 0x20, 0x74, 0x08, 0x41, 0xc6, 0x85, 0x74, 0x14, 0, 0, 1,
};
static constexpr uint8_t NativeSetter[] {0x41, 0x8a, 0x07, 0x41, 0x88, 0x86, 0x74, 0x14, 0, 0};
static constexpr uint8_t PatchedInitial[] {0x41, 0xc6, 0x85, 0x74, 0x14, 0, 0, 0};
static constexpr uint8_t PatchedSetter[] {0x31, 0xc0, 0x90, 0x41, 0x88, 0x86, 0x74, 0x14, 0, 0};
static constexpr size_t Offsets[] {0x246d9, 0x2b872};
static constexpr size_t Lengths[] {8, 10};
static unsigned scenarios;

static void require(bool condition, const char *message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL scenario %u: %s\n", scenarios, message);
        std::exit(1);
    }
}

static std::vector<uint8_t> image() {
    std::vector<uint8_t> bytes(0x96000, 0xa5);
    std::memcpy(bytes.data() + 0x246c3, NativeInitial, sizeof(NativeInitial));
    std::memcpy(bytes.data() + Offsets[1], NativeSetter, sizeof(NativeSetter));
    std::memcpy(bytes.data() + 0x959d1, "renderCompression", 18);
    return bytes;
}

struct KernelPatcher {
    struct KextInfo {};
    struct LookupPatch {
        KextInfo *info;
        const uint8_t *find, *replace;
        size_t size, count;
    };
    enum class Error {NoError, Failed};
    Error error = Error::NoError;
    std::vector<uint8_t> &bytes;
    unsigned writes = 0, failAt = 0, restoreFailures = 2;
    size_t failedPrefix = 0, restorePrefix = 0;
    bool reportError = true, badSymbol = false, triggered = false;
    int restoreFaultSite = -1, foreignSite = -1, foreignDuringLookupSite = -1;
    int changeInitialAfterSetter = 0;
    bool disturbRestoredSetter = false;
    unsigned restorationWrites[2] {};

    explicit KernelPatcher(std::vector<uint8_t> &buffer) : bytes(buffer) {}
    template<class T> T solveSymbol(size_t, const char *name, uintptr_t base, size_t) const {
        require(std::strcmp(name,
            "__ZN16IntelAccelerator20callPlatformFunctionEPK8OSSymbolbPvS3_S3_S3_") == 0,
            "unexpected symbol lookup");
        return badSymbol ? 0 : static_cast<T>(base + 0x2b4f2);
    }
    void clearError() { error = Error::NoError; }
    Error getError() const { return error; }
    void routeBlock(uintptr_t target, const uint8_t *data, size_t length) {
        const auto base = reinterpret_cast<uintptr_t>(bytes.data());
        const unsigned site = target == base + Offsets[0] ? 0 : 1;
        require(target == base + Offsets[site] && length == Lengths[site],
                "write escaped the two policy sites");
        auto destination = bytes.data() + Offsets[site];
        const auto replacement = site == 0 ? PatchedInitial : PatchedSetter;
        require(std::memcmp(data, replacement, length) == 0,
                "restoration must match observed bytes at the write boundary");
        ++writes;
        if (writes == failAt) {
            require(failedPrefix <= length, "invalid partial-write model");
            std::memcpy(destination, data, failedPrefix);
            if (reportError) error = Error::Failed;
            triggered = true;
            if (foreignSite >= 0) bytes[Offsets[static_cast<unsigned>(foreignSite)]] = 0xeb;
        } else {
            std::memcpy(destination, data, length);
            if (site == 1 && changeInitialAfterSetter != 0) {
                bytes[Offsets[0] + 7] = changeInitialAfterSetter == 1 ? 1 : 0xeb;
            }
        }
    }
    void applyLookupPatch(LookupPatch *patch, uint8_t *destination, size_t range) {
        const unsigned site = destination == bytes.data() + Offsets[0] ? 0 : 1;
        require(destination == bytes.data() + Offsets[site] && patch->size == Lengths[site] &&
                    range == patch->size + 1 && patch->count == 1 && patch->info != nullptr,
                "restoration escaped the owned instruction range");
        const auto original = site == 0 ? NativeInitial + 22 : NativeSetter;
        require(std::memcmp(patch->replace, original, patch->size) == 0,
                "restoration did not request the original bytes");
        ++writes;
        ++restorationWrites[site];
        require(triggered || changeInitialAfterSetter != 0,
                "unnecessary restoration on successful installation");
        if (foreignDuringLookupSite == static_cast<int>(site)) destination[0] = 0xeb;
        if (std::memcmp(destination, patch->find, patch->size) != 0) {
            error = Error::Failed;
            return;
        }
        if (restoreFaultSite == static_cast<int>(site) && restoreFailures != 0) {
            --restoreFailures;
            require(restorePrefix <= patch->size, "invalid restoration model");
            std::memcpy(destination, patch->replace, restorePrefix);
            error = Error::Failed;
        } else {
            std::memcpy(destination, patch->replace, patch->size);
        }
        if (site == 0 && disturbRestoredSetter) bytes[Offsets[1]] = 0xeb;
    }
};
static KernelPatcher::KextInfo graphics;
static auto *currentGraphics = &graphics;

struct IORegistryEntry {
    int policy = -1, rollback = -1;
    static IORegistryEntry *getRegistryRoot() {
        static IORegistryEntry root;
        return &root;
    }
    void setProperty(const char *name, bool value) {
        if (std::strcmp(name, "TGLIOSurfaceCCSPolicyReady") == 0) policy = value ? 1 : 0;
        if (std::strcmp(name, "TGLIOSurfaceCCSRollbackFailed") == 0) rollback = value ? 1 : 0;
    }
};

static bool install(KernelPatcher &patcher, size_t index, uintptr_t address, size_t size) {
INSTALLER
    return iosCCSOK;
}

static bool run(KernelPatcher &patcher, size_t size = 0x96000) {
    *IORegistryEntry::getRegistryRoot() = {};
    return install(patcher, 0, reinterpret_cast<uintptr_t>(patcher.bytes.data()), size);
}

static void published(bool ready, bool rollback) {
    const auto *root = IORegistryEntry::getRegistryRoot();
    require(root->policy == (ready ? 1 : 0), "incorrect policy publication");
    require(root->rollback == (rollback ? 1 : 0), "incorrect rollback publication");
}

static void valid(std::vector<uint8_t> &bytes) {
    auto wanted = image();
    std::memcpy(wanted.data() + Offsets[0], PatchedInitial, sizeof(PatchedInitial));
    std::memcpy(wanted.data() + Offsets[1], PatchedSetter, sizeof(PatchedSetter));
    KernelPatcher patcher(bytes);
    require(run(patcher), "valid installation or retry refused");
    published(true, false);
    require(patcher.writes == 2 && bytes == wanted, "successful installation changed other bytes");
}

int main() {
    ++scenarios;
    auto control = image();
    valid(control);

    // Preflight checks never gain ownership of mismatching instruction sites.
    for (unsigned kind = 0; kind < 7; ++kind) {
        ++scenarios;
        auto bytes = image();
        KernelPatcher patcher(bytes);
        if (kind == 0) patcher.badSymbol = true;
        if (kind == 1) bytes[0x959d1] = 0;
        if (kind == 2) bytes[0x246c3] = 0;
        if (kind == 3) bytes[Offsets[1]] = 0;
        if (kind == 4) std::memcpy(bytes.data() + Offsets[0], PatchedInitial, sizeof(PatchedInitial));
        if (kind == 5) std::memcpy(bytes.data() + Offsets[1], PatchedSetter, sizeof(PatchedSetter));
        const auto before = bytes;
        require(!run(patcher, kind == 6 ? 0x959e3 : bytes.size()), "invalid preflight admitted");
        published(false, false);
        require(patcher.writes == 0 && bytes == before, "preflight failure wrote bytes");
    }

    // Every possible prefix, with and without an explicit writer error.
    // Some copied prefixes already contain every byte that differs; readback
    // then correctly accepts a silent complete replacement.
    for (unsigned site = 0; site < 2; ++site) {
        for (size_t prefix = 0; prefix <= Lengths[site]; ++prefix) {
            for (unsigned reported = 0; reported < 2; ++reported) {
                ++scenarios;
                auto bytes = image();
                const auto before = bytes;
                KernelPatcher patcher(bytes);
                patcher.failAt = site + 1;
                patcher.failedPrefix = prefix;
                patcher.reportError = reported != 0;
                const bool complete = site == 0 ? prefix == 8 : prefix >= 3;
                const bool accepted = complete && reported == 0;
                require(run(patcher) == accepted, "partial write readiness differs from readback");
                published(accepted, false);
                if (!accepted) {
                    require(bytes == before, "failed installation retained modified bytes");
                    valid(bytes);
                }
            }
        }
    }

    // A full replacement accompanied by an error forces rollback of both
    // sites. Partial rollback must be judged by bytes, not its return status.
    for (unsigned site = 0; site < 2; ++site) {
        for (size_t prefix = 0; prefix <= Lengths[site]; ++prefix) {
            ++scenarios;
            auto bytes = image();
            const auto before = bytes;
            KernelPatcher patcher(bytes);
            patcher.failAt = 2;
            patcher.failedPrefix = 10;
            patcher.restoreFaultSite = static_cast<int>(site);
            patcher.restorePrefix = prefix;
            require(!run(patcher), "rollback failure admitted policy");
            const bool complete = site == 0 ? prefix == 8 : prefix >= 3;
            published(false, !complete);
            require((bytes == before) == complete, "restoration completeness was not observed");
            require(patcher.restorationWrites[site] == (complete ? 1U : 2U) &&
                        patcher.restorationWrites[1 - site] == 1,
                    "one failed restoration prevented the other restoration");
            if (complete) valid(bytes);
        }
    }

    // A transient prefix write is recoverable on the second bounded attempt.
    for (unsigned site = 0; site < 2; ++site) {
        ++scenarios;
        auto bytes = image();
        const auto before = bytes;
        KernelPatcher patcher(bytes);
        patcher.failAt = 2;
        patcher.failedPrefix = 10;
        patcher.restoreFaultSite = static_cast<int>(site);
        patcher.restorePrefix = 1;
        patcher.restoreFailures = 1;
        require(!run(patcher), "recovered rollback admitted the failed installation");
        published(false, false);
        require(bytes == before && patcher.restorationWrites[site] == 2,
                "bounded retry did not finish a recoverable rollback");
        valid(bytes);
    }

    for (unsigned site = 0; site < 2; ++site) {
        ++scenarios;
        auto bytes = image();
        auto wanted = bytes;
        KernelPatcher patcher(bytes);
        patcher.failAt = 2;
        patcher.failedPrefix = 10;
        patcher.foreignSite = static_cast<int>(site);
        std::memcpy(wanted.data() + Offsets[site], site == 0 ? PatchedInitial : PatchedSetter,
                    Lengths[site]);
        wanted[Offsets[site]] = 0xeb;
        require(!run(patcher), "foreign instruction bytes admitted");
        require(bytes == wanted && patcher.restorationWrites[site] == 0,
                "rollback overwrote foreign-owned instruction bytes");
        published(false, true);
    }

    // LookupPatch must re-match the sampled bytes when the writer runs.
    for (unsigned site = 0; site < 2; ++site) {
        ++scenarios;
        auto bytes = image();
        auto wanted = bytes;
        KernelPatcher patcher(bytes);
        patcher.failAt = 2;
        patcher.failedPrefix = 10;
        patcher.foreignDuringLookupSite = static_cast<int>(site);
        std::memcpy(wanted.data() + Offsets[site], site == 0 ? PatchedInitial : PatchedSetter,
                    Lengths[site]);
        wanted[Offsets[site]] = 0xeb;
        require(!run(patcher), "late foreign change admitted policy");
        published(false, true);
        require(bytes == wanted && patcher.restorationWrites[site] == 1,
                "rollback overwrote bytes changed after its snapshot");
    }

    // A site never attempted by this invocation is not ours to restore.
    ++scenarios;
    {
        auto bytes = image();
        auto wanted = bytes;
        wanted[Offsets[1]] = 0xeb;
        KernelPatcher patcher(bytes);
        patcher.failAt = 1;
        patcher.failedPrefix = 8;
        patcher.foreignSite = 1;
        require(!run(patcher), "first-site failure admitted");
        published(false, true);
        require(bytes == wanted && patcher.restorationWrites[1] == 0,
                "rollback claimed an unattempted site");
    }

    // The last write may invalidate an earlier readback. Inspect the complete
    // policy before declaring either installation or restoration complete.
    for (int change = 1; change <= 2; ++change) {
        ++scenarios;
        auto bytes = image();
        auto wanted = bytes;
        KernelPatcher patcher(bytes);
        patcher.changeInitialAfterSetter = change;
        if (change == 2) wanted[Offsets[0] + 7] = 0xeb;
        require(!run(patcher), "stale first-site readback admitted policy");
        published(false, change == 2);
        require(bytes == wanted, "joint installation readback lost rollback ownership");
    }
    ++scenarios;
    {
        auto bytes = image();
        auto wanted = bytes;
        wanted[Offsets[1]] = 0xeb;
        KernelPatcher patcher(bytes);
        patcher.failAt = 2;
        patcher.failedPrefix = 10;
        patcher.disturbRestoredSetter = true;
        require(!run(patcher), "late restoration disturbance admitted policy");
        published(false, true);
        require(bytes == wanted, "final rollback readback concealed a changed site");
    }
    std::printf("PASS IOSurface installer: %u ownership, failure, rollback and retry scenarios\n", scenarios);
}
"""

with tempfile.TemporaryDirectory(prefix="tgl-iosurface-install-") as directory:
    directory = Path(directory)
    cpp = directory / "fixture.cpp"
    for name, implementation, expected in cases:
        cpp.write_text(harness.replace("INSTALLER", implementation))
        for mode in ("normal", "ndebug"):
            executable = directory / f"{name}-{mode}"
            command = [
                args.compiler,
                "-std=c++17",
                "-O1",
                "-g",
                "-Wall",
                "-Wextra",
                "-Werror",
                f"-fsanitize={args.sanitizer}",
                "-fno-sanitize-recover=all",
            ]
            if mode == "ndebug":
                command.append("-DNDEBUG")
            command.extend((str(cpp), "-o", str(executable)))
            subprocess.run(command, check=True)
            if expected is None:
                subprocess.run([str(executable)], check=True)
            else:
                result = subprocess.run(
                    [str(executable)], capture_output=True, text=True, check=False
                )
                diagnostic = rf"FAIL scenario \d+: {re.escape(expected)}\n"
                if (
                    result.returncode != 1
                    or result.stdout
                    or not re.fullmatch(diagnostic, result.stderr)
                ):
                    raise SystemExit(
                        f"{name}/{mode}: expected semantic rejection: {expected}\n"
                        f"returncode={result.returncode}\n{result.stdout}{result.stderr}"
                    )
            print(f"PASS {name}/{mode}: {args.compiler}, {args.sanitizer}", flush=True)
