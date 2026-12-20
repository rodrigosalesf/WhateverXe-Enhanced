#!/usr/bin/env python3
"""Execute the production IOSurface policy installer against modeled writes.

The fixed donor instruction windows are independent fixture inputs. Ignored,
partial, reported and silent write failures must preserve native bytes or make
incomplete rollback explicit. The fixture also checks foreign-byte ownership,
joint readback and retry. Real installer outcomes also feed the production
admission aggregate and native probe/start wrappers. No kernel writer,
IOSurface allocator or GPU runs here.
The existing tgl_iosurface_compression native mode qualifies the donor bytes and
executes the policy writers; accelerator_resources covers physical resource admission.
"""

import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import checked_exec


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler")
parser.add_argument(
    "--sanitizer", default="address,undefined", choices=("address,undefined", "undefined")
)
args = parser.parse_args()
compiler = args.compiler or checked_exec.find_compiler()

source = (ROOT / "WhateverXe/kern_xe.cpp").read_text()
aggregate = re.search(r"bool candidateReady = resourcesReady &&[^;]+;", source)[0]
aggregate = aggregate.replace("installTGLBlitCopy(patcher,index,address,size)", "blitCopyReady")
aggregate = aggregate.replace(
    "installTGLHeapDepthResolve(patcher,currentGraphics,index,address,size,heapRollbackFailed)",
    "heapDepthReady",
)
transfer = re.search(r"tglAcceleratorReady = candidateReady;", source)[0]
probe = re.search(r"IOService \*XE::wrapTGLAcceleratorProbe\(.*?\n\}", source, re.S)[0]
start_wrapper = re.search(r"bool XE::wrapTGLAcceleratorStart\(.*?\n\}", source, re.S)[0]
# Explicit, unrelated installer/resource outcomes. New production requirements
# must fail compilation until their boundary contract is reviewed; do not infer
# passing prerequisites from the aggregate. iosCCSOK comes from the installer.
prerequisites = """resourcesReady surfaceABIReady adlnObserved skuReady urbReady
videoRoutingReady ccsReady hizReady ccsPSReady ggttOK observed ok gucOK dmaWriteOK
hostOK scratchOK blitInitOK tglMMIOUCReady copyOK auxAlignOK ffModeOK cpsOK flushOK
tlbPreparserOK semaphoreTLBOK hangOK recoveryOK completionCacheOK contextCacheOK
blitCopyReady heapDepthReady""".split()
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
cases = [("production", installer, aggregate, None)]
for name, (before, after, expected) in mutations.items():
    if installer.count(before) != 1:
        raise SystemExit(f"{name}: mutation no longer identifies exactly one production expression")
    cases.append((name, installer.replace(before, after, 1), aggregate, expected))
admission_gate = " && iosCCSOK &&"
if aggregate.count(admission_gate) != 1:
    raise SystemExit("admission mutation no longer identifies exactly one IOSurface prerequisite")
cases.append(
    (
        "omit_admission_gate",
        installer,
        aggregate.replace(admission_gate, " && true &&", 1),
        "failed IOSurface installation reached native lifecycle",
    )
)

harness = r"""
#include <cstdlib>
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
    template<class... T> void setProperty(const char *, T...) {}
};

// The native lifecycle bodies below are extracted intact. Inert framework
// boundaries keep unrelated opt-in branches compilable; this consumer test
// selects the default path with independently passing external prerequisites.
using SInt32 = int;
struct OSObject { virtual ~OSObject() = default; void release() {} };
struct OSNumber : OSObject {
    static OSNumber *withNumber(unsigned long long, unsigned) { return nullptr; }
    uint64_t unsigned64BitValue() { return 0; }
    uint32_t unsigned32BitValue() { return 0; }
};
struct OSDictionary : OSObject {
    static OSDictionary *withDictionary(OSDictionary *) { return nullptr; }
    OSObject *getObject(const char *) { return nullptr; }
    bool setObject(const char *, OSObject *) { return false; }
};
struct OSSerializer : OSObject {
    template<class T> static OSSerializer *forTarget(void *, T) { return nullptr; }
};
struct IOService : OSObject {
    // A successful native start reads the donor's CCS byte at offset 0x1474.
    uint8_t storage[0x1500] {};
    OSObject *getProperty(const char *) { return nullptr; }
    void removeProperty(const char *) {}
    template<class... T> bool setProperty(T...) { return true; }
};
struct IOPCIDevice : IOService {
    uint32_t configRead32(unsigned) { return 0x46a38086; }
    struct Memory { size_t getLength() { return 0; } };
    Memory *getDeviceMemoryWithRegister(unsigned) { return nullptr; }
};
#define OSDynamicCast(T, p) dynamic_cast<T *>(p)
#define FunctionCast(fn, p) reinterpret_cast<decltype(&fn)>(p)
#define SYSLOG(...) ((void)0)
enum class KernelVersion { Tahoe };
KernelVersion getKernelVersion() { return KernelVersion::Tahoe; }
bool checkKernelArgument(const char *) { return false; }
bool xelpSelectedDevice(IOPCIDevice *pci) { return pci && pci->configRead32(0) == 0x46a38086; }
bool xelpDisplay13RenderDevice(IOPCIDevice *pci) { return xelpSelectedDevice(pci); }
template<class... T> void tglObserveAccelerator(T...) {}
template<class... T> void tglRecordStartOrder(T...) {}
bool adlnNativeRCSProfileRequested = false, adlnNativeRCSProfileReady = false;
bool tglAlderLakeNContextPublishEnabled = false, adlnQueueTraceEnabled = false;
int tglIRQLiveSerialize, tglSubmitCaptureSerialize, tglAlderLakeNContextPublishSerialize;
int tglFaultSerialize, adlnQueueTraceSerialize, adlnQueueMemorySerialize, tglExecutionSerialize;
uint64_t scratchSize = 0xd240;
uint64_t *tglBlitScratchSize = &scratchSize;
struct {
    IOService *startingOwner = nullptr, *owner = nullptr;
    bool captureStarted = false, startupDone = false;
    size_t barSize = 0;
    uintptr_t startThread = 0;
} tglHost;
void *current_thread() { return nullptr; }
void tglHostPublish() {}
void tglHostClock(uint64_t *end) { *end = 0; }
void adlnRunKernelContextTrial(IOService *) {}
bool startAlderLakeNParentBoundary(IOService *, IOService *) { return false; }

unsigned nativeProbeCalls = 0, nativeStartCalls = 0;
IOService *nativeProbeThat = nullptr, *nativeProbeProvider = nullptr;
IOService *nativeStartThat = nullptr, *nativeStartProvider = nullptr;
SInt32 *nativeProbeScore = nullptr;
bool nativeStartResult = true;
IOService *nativeProbe(IOService *that, IOService *provider, SInt32 *score) {
    ++nativeProbeCalls;
    nativeProbeThat = that; nativeProbeProvider = provider; nativeProbeScore = score;
    return that;
}
bool nativeStart(IOService *that, IOService *provider) {
    ++nativeStartCalls;
    nativeStartThat = that; nativeStartProvider = provider;
    return nativeStartResult;
}
// These admission cases run without the optional startup capture. Any call
// into the ADL-P trials shows that admission crossed that boundary.
void tglBindADLPGTTrial(IOService *, IOPCIDevice *, bool) { std::abort(); }
void tglBindADLPFenceNotify(IOService *, IOPCIDevice *, bool) { std::abort(); }
void tglRetireADLPGTTrial(IOService *, bool) { std::abort(); }
struct XE {
    static XE *callbackXE;
    bool tglGT2Detected = false, tglGT2Ready = false;
    bool display12SmallGTDetected = false, display12SmallGTReady = false;
    bool adlsDisplaySelected = false, adlsDisplayHooksReady = true, adlsBootConsumersFailed = false;
    bool adlnDetected = false, adlnParentBoundaryReady = false, adlnNativeReady = false;
    bool tglAcceleratorRequested = true, tglAcceleratorReady = false, iosCCSOK = false;
    struct { uint32_t identity = 0x46a38086; } xeProfile;
    IOService *tglAcceleratorOwner = nullptr;
    size_t tglAcceleratorBARSize = 0;
    uintptr_t orgTGLAcceleratorProbe = reinterpret_cast<uintptr_t>(&nativeProbe);
    uintptr_t orgTGLAcceleratorStop = 0;
    uintptr_t orgTGLAcceleratorStart = reinterpret_cast<uintptr_t>(&nativeStart);
    PREREQUISITES
    void report() { AGGREGATE TRANSFER }
    static IOService *wrapTGLAcceleratorProbe(IOService *, IOService *, SInt32 *);
    static bool wrapTGLAcceleratorStart(IOService *, IOService *);
};
XE *XE::callbackXE;
PROBE_WRAPPER
START_WRAPPER

static void admission(bool installed) {
    XE xe;
    XE::callbackXE = &xe;
    xe.iosCCSOK = installed;
    xe.report();
    IOService accelerator;
    IOPCIDevice pci;
    SInt32 score = 0;
    nativeProbeCalls = nativeStartCalls = 0;
    nativeProbeThat = nativeProbeProvider = nativeStartThat = nativeStartProvider = nullptr;
    nativeProbeScore = nullptr;
    nativeStartResult = true;
    scratchSize = 0xd240;
    tglHost = {};
    const auto probed = XE::wrapTGLAcceleratorProbe(&accelerator, &pci, &score);
    const bool started = XE::wrapTGLAcceleratorStart(&accelerator, &pci);
    if (!installed) {
        require(nativeProbeCalls == 0 && nativeStartCalls == 0,
                "failed IOSurface installation reached native lifecycle");
        require(!xe.tglAcceleratorReady && probed == nullptr && !started,
                "failed IOSurface installation advertised admission");
        require(xe.tglAcceleratorOwner == nullptr && scratchSize == 0xd240,
                "failed admission reached native preparation");
    } else {
        require(xe.tglAcceleratorReady && probed == &accelerator && started &&
                    nativeProbeCalls == 1 && nativeStartCalls == 1,
                "successful IOSurface installation did not reach native lifecycle");
        require(nativeProbeThat == &accelerator && nativeStartThat == &accelerator &&
                    nativeProbeProvider == &pci && nativeStartProvider == &pci &&
                    nativeProbeScore == &score,
                "admitted lifecycle changed native arguments");
        nativeStartResult = false;
        nativeStartCalls = 0;
        require(!XE::wrapTGLAcceleratorStart(&accelerator, &pci) && nativeStartCalls == 1,
                "admitted lifecycle fabricated native start success");
    }
    XE::callbackXE = nullptr;
}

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
    // Pass actual installer results to the production admission aggregate and
    // both native consumers. Keep successful entry and retry as positive cases.
    for (unsigned kind = 0; kind < 3; ++kind) {
        ++scenarios;
        auto bytes = image();
        auto wanted = bytes;
        KernelPatcher patcher(bytes);
        if (kind != 0) {
            patcher.failAt = 2;
            patcher.failedPrefix = 10;
        }
        if (kind == 1) patcher.restoreFaultSite = 1;
        if (kind == 0)
            std::memcpy(wanted.data() + Offsets[0], PatchedInitial, sizeof(PatchedInitial));
        if (kind != 2)
            std::memcpy(wanted.data() + Offsets[1], PatchedSetter, sizeof(PatchedSetter));
        const bool installed = run(patcher);
        require(installed == (kind == 0) && bytes == wanted,
                "lifecycle case did not produce its expected installation outcome");
        published(kind == 0, kind == 1);
        admission(installed);
        if (kind == 2) {
            ++scenarios;
            KernelPatcher retry(bytes);
            const bool retried = run(retry);
            require(retried, "restored installer did not admit a valid retry");
            published(true, false);
            admission(retried);
        }
    }
    std::printf("PASS IOSurface installer: %u ownership, failure, rollback, retry and admission scenarios\n", scenarios);
}
"""

with tempfile.TemporaryDirectory(prefix="tgl-iosurface-install-") as directory:
    directory = Path(directory)
    cpp = directory / "fixture.cpp"
    for name, implementation, candidate, expected in cases:
        code = harness.replace("INSTALLER", implementation).replace("AGGREGATE", candidate)
        for marker, body in (
            ("PREREQUISITES", "\n".join(f"bool {name} = true;" for name in prerequisites)),
            ("TRANSFER", transfer),
            ("PROBE_WRAPPER", probe),
            ("START_WRAPPER", start_wrapper),
        ):
            code = code.replace(marker, body)
        cpp.write_text(code)
        for mode in ("normal", "ndebug"):
            executable = directory / f"{name}-{mode}"
            command = [
                compiler,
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
            print(f"PASS {name}/{mode}: {compiler}, {args.sanitizer}", flush=True)
