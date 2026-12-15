#include "kern_display13_fb_memory.hpp"
#include "kern_display13_fb_sysmem.hpp"
#include "kern_display13_fb_irq.hpp"
#include "kern_display13_fb_topology.hpp"
#include "kern_tgl_fb_binding.hpp"
#include "test_check.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace IRQModel {
using namespace Display13FBIRQ;
// IRQ_MODEL
}

struct MetaClass {
    uint32_t bytes {};
    uint32_t getClassSize() const { return bytes; }
};
struct OSObject {
    // Model the qualified donor fields without a native vtable or kernel heap.
    alignas(uint64_t) uint8_t storage[0x4B90] {};
    MetaClass meta;
    const char *kind;
    OSObject *provider {};
    unsigned retains {};
    explicit OSObject(const char *name, uint32_t size) : meta {size}, kind(name) {}
    const MetaClass *getMetaClass() const { return &meta; }
    bool metaCast(const char *name) const { return std::strcmp(kind, name) == 0; }
    OSObject *getProvider() const { return provider; }
    template <class... T> void setProperty(T...) {}
    void retain() { ++retains; }
    void release() { TEST_REQUIRE(retains); --retains; }
};
using IOService = OSObject;
// SCANOUT_EXCHANGE
// Native setup is a modeled boundary here and never acquires an unpublished
// exchange. The compiled product scanout replay separately exercises cleanup.
static void adlnDiscardScanout(IOService *, const ScanoutExchange &) {
    TEST_REQUIRE(false && "unexpected acquired exchange in IRQ ownership fixture");
}
struct IOMemoryDescriptor : OSObject {
    uint64_t length {16384}, base {0x180000000ULL};
    unsigned physicalCalls {};
    uint32_t lastOptions {};
    void (*change)(void *) {};
    void *context {};
    IOMemoryDescriptor() : OSObject("IOMemoryDescriptor", 0x100) {}
    uint64_t getLength() const { return length; }
    uint64_t getPhysicalSegment(uint64_t off, uint64_t *span, uint32_t options) {
        TEST_REQUIRE(off < length);
        ++physicalCalls;
        lastOptions = options;
        *span = length - off;
        if (change) {
            if (off == 0) *span = 4096;
            if (off == 4096) change(context);
        }
        return base + off;
    }
};
#define OSDynamicCast(type, object) \
    ((object) && (object)->metaCast(#type) ? static_cast<type *>(object) : nullptr)
using IOByteCount = uint64_t;
struct IOMemoryMap {
    std::vector<uint64_t> words = std::vector<uint64_t>(0x1000000 / 8);
    uint64_t length {0x1000000};
    unsigned addressReads {};
    uint64_t getLength() const { return length; }
    uintptr_t getVirtualAddress() {
        ++addressReads;
        return reinterpret_cast<uintptr_t>(words.data());
    }
};
struct IOPCIDevice : OSObject {
    IOMemoryDescriptor *aperture {};
    uint16_t command {2};
    IOPCIDevice() : OSObject("IOPCIDevice", 0x100) {}
    uint16_t configRead16(unsigned reg) const {
        TEST_REQUIRE(reg == 4);
        return command;
    }
    IOMemoryDescriptor *getDeviceMemoryWithRegister(unsigned reg) const {
        TEST_REQUIRE(reg == 0x18);
        return aperture;
    }
};
static uint64_t lastReason;
static unsigned publications;
static uint64_t lastAllocationRecord[15];
static uint64_t lastSetupRecord[20];
static void adlnPublishMemory(const char *name, unsigned, void *data, unsigned bytes) {
    if (!std::strcmp(name, "N97FBScanoutAllocate")) {
        TEST_REQUIRE(bytes == 15 * sizeof(uint64_t));
        std::memcpy(lastAllocationRecord, data, bytes);
        return;
    }
    if (!std::strcmp(name, "N97FBScanoutSetup")) {
        TEST_REQUIRE(bytes == sizeof(lastSetupRecord));
        std::memcpy(lastSetupRecord, data, bytes);
        return;
    }
    if (!std::strcmp(name, "N97FBScanoutSwap")) {
        TEST_REQUIRE(bytes == 24 * sizeof(uint64_t));
        return;
    }
    if (!std::strcmp(name, "N97FBMemory") || !std::strcmp(name, "N97FBBacking")) {
        TEST_REQUIRE(bytes == sizeof(Display13FBMemory::Readout));
        return;
    }
    TEST_REQUIRE(bytes == 16 * sizeof(uint64_t));
    ++publications;
    lastReason = static_cast<uint64_t *>(data)[1];
}

// SURFACE_IO

struct IOLock { bool held {}; };
struct IORecursiveLock { unsigned depth {}; };
struct IOWorkLoop {};
static void IOLockLock(IOLock *lock) {
    TEST_REQUIRE(lock && !lock->held);
    lock->held = true;
}
static void IOLockUnlock(IOLock *lock) {
    TEST_REQUIRE(lock && lock->held);
    lock->held = false;
}
static void IORecursiveLockLock(IORecursiveLock *lock) {
    TEST_REQUIRE(lock);
    ++lock->depth;
}
static void IORecursiveLockUnlock(IORecursiveLock *lock) {
    TEST_REQUIRE(lock && lock->depth);
    --lock->depth;
}

static struct PowerContext {
    struct Pipe {
        IOService *memoryFramebuffer {};
        uintptr_t publishedScanout {};
        Display13FBMemory::Readout memory;
        Display13FBMemory::SurfaceReadout scanout;
        bool destroyingPath {};
        bool wmProgramming {}, wmCommitting {};
        uintptr_t setupThread {};
        uintptr_t scanoutIRQFramebuffer {}, scanoutIRQRecord {}, scanoutSetupOwner {}, scanoutSetupToken {};
        uint64_t scanoutIRQBase {};
        uint32_t scanoutIRQSlot {};
        bool scanoutIRQValid {};
        TGLFBBinding::PublishedPath powerPath;
    } pipe[3];
    uint32_t nativeScanoutBlocked {};
    struct {
        bool begun {true};
        struct { bool faulted {}; } state;
        unsigned bootPort {1};
        bool bootAdopted {true};
    } bridge;
    bool memoryFaulted {}, bootDP {}, bootAlt {}, bootPanel {}, clockFaulted {}, watermarkFaulted {};
    void *controller {};
    IOLock *lock {};
    IOWorkLoop *workLoop {};
    struct { unsigned updating {}; } dbuf;
    IOMemoryMap *map {};
    AlderLakeN::DisplayReadout displayScratch;
    Display13Transcoder::Bindings transcoders;
    XELP::DSI::Readout bootDSI;
    uint32_t clippedDSIBootSize {};
} display13FBPower;
static struct { uint32_t sharedPoolPrefix {}; } display13FBGTT;
static struct { struct { void *buffer {}; } slot[3]; } display13FBSysMem;
static auto xelpMemory = XELPMemory::decode(0x03C1, 0x7A800001, 0);
static bool deviceReady = true, layoutReady = true, sharedReady = true;
static uintptr_t dsiLogicalSurface(const void *) { return 0; }
static bool xelpDisplay13Device(const IOPCIDevice *) { return deviceReady; }
static bool xelpMemoryMatches(const IOPCIDevice *) { return layoutReady; }
static uintptr_t display13FBExpectedOwner(const void *controller) {
    return controller ? Display13FBMemory::field<uintptr_t>(controller, 0xC0) : 0;
}
static bool adlnSharedBinding(const void *, const void *) { return sharedReady; }
static bool adlnSysMemOwner(const void *, const Display13FBMemory::Pool &) { return true; }
static Display13FBSysMem::Result adlnInspectSysMem(
    const void *, const void *, unsigned, const Display13FBMemory::PoolLayout &) {
    return {};
}

// IRQ_CONSUMER

// SCANOUT_PROOF_ENUM

// Native OS dispatch, lock and MMIO storage are test boundaries. The complete
// production IRQ wrappers, cache, handler scopes and register helpers execute.
static thread_local bool irqLocked;
static std::mutex irqMutex;
static void (*irqLockAttempt)();
static unsigned lockAcquires, lockReleases;
static unsigned IOSimpleLockLockDisableInterrupt(void *) {
    if (irqLockAttempt) irqLockAttempt();
    irqMutex.lock();
    TEST_REQUIRE(!irqLocked);
    irqLocked = true;
    ++lockAcquires;
    return 0x1357;
}
static void IOSimpleLockUnlockEnableInterrupt(void *, unsigned saved) {
    TEST_REQUIRE(irqLocked && saved == 0x1357);
    irqLocked = false;
    ++lockReleases;
    irqMutex.unlock();
}
static void *current_thread() {
    static thread_local unsigned thread;
    return &thread;
}
static struct {
    IRQModel::IO *base {};
    void *lock {};
    IOService *controller {};
    Display13FBIRQ::State state;
    unsigned handlers {}, softwareHandlers {};
    bool quiescing {}, powerLost {}, rearmPending {};
    uint32_t blockedPipes {};
    uintptr_t softwareThread {};
    Display13FBIRQ::HandlerScopes scopes;
    uint32_t admittedPipes {};
    Display13FBIRQ::Status status {Display13FBIRQ::Status::Unavailable};
} display13FBIRQ;

// SCANOUT_PROOF_UPDATE

// INSPECT_MEMORY

static void adlnFault(bool &fault, unsigned, uint32_t) { fault = true; }
static Display13FBMemory::Readout setupFinalOutcome(
    IOService *fb, unsigned pipe, bool admitted, uint64_t (&record)[20]) {
    auto &c = display13FBPower;
    Display13FBMemory::Readout r;
    IOService *setupHold = nullptr;
    ScanoutExchange change {fb, static_cast<IOService *>(c.controller), pipe, display13FBExpectedOwner(c.controller)};
    // SETUP_FINAL_OUTCOME
    return r;
}

static IRQModel::IO *nativeRegisterIO;
static void (*irqReadHook)(uint32_t);
static void (*irqWriteHook)(uint32_t, uint32_t);
struct Display13FBIRQIO {
    IRQModel::IO *io;
    explicit Display13FBIRQIO(IRQModel::IO *value) : io(value) {}
    explicit Display13FBIRQIO(uintptr_t) : io(nativeRegisterIO) { TEST_REQUIRE(io); }
    bool readable(uint32_t reg) const { return io->readable(reg); }
    uint32_t read(uint32_t reg) const {
        TEST_REQUIRE(irqLocked || (display13FBPower.lock && display13FBPower.lock->held));
        if (irqReadHook) irqReadHook(reg);
        return io->read(reg);
    }
    void write(uint32_t reg, uint32_t value) {
        TEST_REQUIRE(irqLocked);
        if (irqWriteHook) irqWriteHook(reg, value);
        io->write(reg, value);
    }
};
using IOReturn = uint32_t;
constexpr IOReturn kIOReturnSuccess = 0, kIOReturnNotReady = 1;
struct IORegistryEntry : OSObject {
    IORegistryEntry() : OSObject("Registry", 0x100) {}
    static IORegistryEntry *getRegistryRoot() {
        static IORegistryEntry root;
        return &root;
    }
};
static uint32_t sharedGT;
static uint32_t adlnSharedGT(const void *) { return sharedGT; }
struct XE {
    using ScanoutExchange = ::ScanoutExchange;
    struct ScanoutResult { uint32_t status; IOService *controller; };
    static bool adlnAllocateScanout(IOService *, ScanoutExchange *);
    static void adlnDiscardScanout(IOService *fb, const ScanoutExchange &change) {
        ::adlnDiscardScanout(fb, change);
    }
    bool display13FBIRQReady {true};
    bool display13FBMemoryHooksReady {true};
    IOService *adlnTopologyController {};
    uint8_t adlnPlatform[0x1C0] {};
    Display13OutputWiring adlnOutputWiring;
    bool (*orgDisplay13FBIRQ[5])(IOService *) {};
    bool (*orgAlderLakeNScanoutAllocate)(IOService *) {};
    void (*orgAlderLakeNScanoutSetup)(IOService *, ScanoutExchange *) {};
    uintptr_t adlnWorkLoopInGate {}, adlnWorkLoopTryClose {}, adlnWorkLoopOpen {}, adlnScanoutDisableFB {};
    static IOReturn wrapDisplay13FBEnableIRQ(IOService *);
    static IOReturn wrapDisplay13FBDisableIRQ(IOService *);
    static void wrapDisplay13FBConfigureVBL(IOService *, IOService *, OSObject *, bool, bool);
    static bool wrapDisplay13FBProcessIRQ(IOService *);
    static void wrapDisplay13FBProcessDE(IOService *, uint32_t *, uint32_t *, uint32_t *);
    static bool wrapAlderLakeNScanoutAllocate(IOService *);
    static ScanoutResult wrapAlderLakeNScanoutSetup(IOService *);
};
static XE *callbackXE;
static bool dsiPendingTarget(IOService *) { return false; }
static bool dsiSharedWriterStopped(IOService *, unsigned) { return false; }
#define FunctionCast(wrapper, target) (target)
// IRQ_METHODS
#undef FunctionCast
static bool stopRetainedDSIIRQForTest(IOService *controller) {
    auto &irq = display13FBIRQ;
    auto saved = IOSimpleLockLockDisableInterrupt(irq.lock);
    Display13FBIRQIO irqIO {irq.base};
    uint64_t record[20] {};
    uint32_t master = 0;
    bool enabled = false, masked = false, maskOK = false, parked = false, restored = false;
    struct { bool complete() const { return true; } } dsiStop;
    // DSI_STOP_ADMISSION
    IOSimpleLockUnlockEnableInterrupt(irq.lock, saved);
    if (maskOK) {
        // Panel quiesce is a modeled leaf between the real IRQ mask and park.
        nativeRegisterIO->r[0x7B008] = 0;
        nativeRegisterIO->r[0x6B400] = 0;
    }
    if (masked) {
        saved = IOSimpleLockLockDisableInterrupt(irq.lock);
        // DSI_STOP_PARK
        IOSimpleLockUnlockEnableInterrupt(irq.lock, saved);
        // Retained panel/clock stop is modeled; restore the captured IRQ owner.
        saved = IOSimpleLockLockDisableInterrupt(irq.lock);
        // DSI_STOP_RESTORE
    }
    return parked && restored;
}
struct DSIResumeIRQResult {
    bool admitted {};
    Display13FBIRQ::Status status {Display13FBIRQ::Status::Unavailable};
};
static DSIResumeIRQResult resumeDSIIRQForTest(IOService *controller, unsigned coldStage) {
    auto &irq = display13FBIRQ;
    auto saved = IOSimpleLockLockDisableInterrupt(irq.lock);
    Display13FBIRQIO irqIO {irq.base};
    uint32_t master = 0;
    bool masked = false, restored = false;
    DSIResumeIRQResult result;
    // DSI_RESUME_ADMISSION
    IOSimpleLockUnlockEnableInterrupt(irq.lock, saved);
    result.admitted = canStart;
    if (!canStart) return result;
    // Panel/clock/cursor restoration is modeled only after real IRQ admission.
    nativeRegisterIO->r[0x6B400] = Display13FBIRQ::Enable;
    nativeRegisterIO->r[0x7B008] = 0xC0000000;
    saved = IOSimpleLockLockDisableInterrupt(irq.lock);
    // DSI_RESUME_RESTORE
    if (restored) {
        // DSI_RESUME_IRQ
        result.status = status;
    } else if (irq.state.faulted) result.status = Display13FBIRQ::Status::Faulted;
    // DSI_RESUME_CLEANUP
    return result;
}
static Display13FBIRQ::Events delivered;
static unsigned nativeIRQCalls;
static bool nativeProcessIRQ(IOService *controller) {
    TEST_REQUIRE(!irqLocked && display13FBIRQ.handlers == 1);
    ++nativeIRQCalls;
    const auto saved = IOSimpleLockLockDisableInterrupt(display13FBIRQ.lock);
    XE::wrapDisplay13FBProcessDE(controller, &delivered.pipe, &delivered.aux, &delivered.hotplug);
    IOSimpleLockUnlockEnableInterrupt(display13FBIRQ.lock, saved);
    return delivered.pipe || delivered.aux || delivered.hotplug;
}

template <class T> static void put(void *object, size_t offset, T value) {
    std::memcpy(static_cast<uint8_t *>(object) + offset, &value, sizeof(value));
}
static uintptr_t nativeAllocatedSurface;
static unsigned nativeAllocationCalls;
static void *nativeSetupContext;
static void (*nativeSetupAction)(void *);
static unsigned nativeSetupCalls;
static void nativeSetupScanout(IOService *fb, ScanoutExchange *change) {
    TEST_REQUIRE(change && change->fb == fb && change->complete && !change->surface && change->slot == 0xFF);
    const auto lock = Display13FBMemory::field<IORecursiveLock *>(fb, 0x4220);
    TEST_REQUIRE(lock && lock->depth && display13FBPower.lock && !display13FBPower.lock->held);
    TEST_REQUIRE(nativeSetupAction && nativeSetupContext);
    ++nativeSetupCalls;
    nativeSetupAction(nativeSetupContext);
}
static bool nativeAllocateScanout(IOService *fb) {
    const auto lock = Display13FBMemory::field<IORecursiveLock *>(fb, 0x4220);
    TEST_REQUIRE(lock && lock->depth && display13FBPower.lock && !display13FBPower.lock->held);
    TEST_REQUIRE(nativeAllocatedSurface && !Display13FBMemory::field<uintptr_t>(fb, 0x4348));
    ++nativeAllocationCalls;
    put(fb, 0x4348, nativeAllocatedSurface);
    return true;
}
enum class Change { None, Descriptor, Options, Manager, Task, Length, Owner };
struct Fixture {
    OSObject controller {"Controller", 0x1C20}, fb {"Framebuffer", 0x4B90};
    OSObject owner {"Accelerator", 0x1400}, mapping {"IGAccelMemoryMap", 0x128};
    OSObject memory {"IGAccelSysMemory", 0x198}, manager {"IGMemoryManager", 0x90};
    OSObject nextManager {"IGMemoryManager", 0x90};
    IOMemoryDescriptor descriptor, nextDescriptor;
    IOMemoryMap bar;
    uint8_t surface[64] {};
    Change change {Change::None};
    static constexpr uint64_t GPU = 0x6400000, Bytes = 16384, Reserve = 0x6192000;
    static constexpr uintptr_t Task = 0x432100;
    Fixture() {
        put(&controller, 0xC0, &owner);
        put(&controller, 0xD5C, uint32_t(1));
        put(&controller, 0xD60, &fb);
        put(&fb, 0x1D0, &controller);
        put(&fb, 0x4288, uint8_t(0xFF));
        put(&fb, 0x4348, surface);
        put(surface, 4, uint32_t(1));
        put(surface, 8, uint32_t(4));
        put(surface, 0x10, &mapping);
        put(surface, 0x18, &memory);
        put(surface, 0x20, GPU);
        put(surface, 0x28, uint32_t(Bytes));
        put(surface, 0x2C, uint32_t(128));
        put(surface, 0x38, uint32_t(1));
        put(surface, 0x3C, uint32_t(1));
        put(&mapping, 0x18, &memory);
        put(&mapping, 0x88, &owner);
        put(&mapping, 0x90, Task);
        put(&memory, 0x28, &owner);
        put(&memory, 0x40, Bytes);
        put(&memory, 0xD0, &descriptor);
        put(&owner, 0x150, Task);
        put(&owner, 0x1260, &manager);
        put(&manager, 0x88, uint32_t(0x20));
        put(&nextManager, 0x88, uint32_t(0x20));
        for (unsigned i = 0; i < Bytes / 4096; ++i)
            bar.words[(0x800000 + (GPU >> 9)) / 8 + i] = (descriptor.base + i * 4096) | 0x99;
    }
    void mutate() {
        switch (change) {
            case Change::None: break;
            case Change::Descriptor: put(&memory, 0xD0, &nextDescriptor); break;
            case Change::Options: put(&manager, 0x88, uint32_t(0x40)); break;
            case Change::Manager: put(&owner, 0x1260, &nextManager); break;
            case Change::Task:
                put(&owner, 0x150, Task + 8);
                put(&mapping, 0x90, Task + 8);
                break;
            case Change::Length: descriptor.length = 4096; break;
            case Change::Owner: put(&memory, 0x28, uintptr_t(0)); break;
        }
    }
    Display13FBMemory::SurfaceReadout inspect() {
        Display13SurfaceIO io {&bar, 0};
        const auto layout = XELPMemory::decode(0x03C1, 0x7A800001, 0);
        return Display13FBMemory::inspectSurface(io, &controller, controller.meta.bytes, &fb,
            fb.meta.bytes, reinterpret_cast<uintptr_t>(&owner), Reserve, 0x100000000ULL, layout);
    }
};

static void testPublication() {
    using Display13FBMemory::Status;
    for (unsigned failure = 0; failure < 13; ++failure) {
        Fixture f;
        IOPCIDevice pci;
        IOMemoryDescriptor aperture;
        aperture.length = 0x10000000;
        pci.aperture = &aperture;
        f.controller.provider = &pci;
        put(&f.controller, 0xC80, &aperture);
        put(&f.owner, 0x13C0, uint32_t(Fixture::Reserve));
        display13FBPower = {};
        display13FBPower.controller = &f.controller;
        display13FBPower.map = &f.bar;
        auto &selected = display13FBPower.pipe[0];
        selected.memoryFramebuffer = &f.fb;
        const auto record = reinterpret_cast<uintptr_t>(f.surface);
        deviceReady = layoutReady = sharedReady = true;
        display13FBGTT.sharedPoolPrefix = 0;
        auto &peer = display13FBPower.pipe[1];
        peer.memoryFramebuffer = &f.mapping;
        peer.publishedScanout = 0x123400;
        TEST_REQUIRE(display13FBInspectMemory(&f.fb, false).status == Status::Complete);
        TEST_REQUIRE(selected.publishedScanout == record && peer.publishedScanout == 0x123400);
        TEST_REQUIRE(display13FBAssociations(&f.controller, f.controller.meta.bytes, &f.fb,
            f.fb.meta.bytes, reinterpret_cast<uintptr_t>(&f.owner)));
        switch (failure) {
            case 0: f.bar.words[(0x800000 + (Fixture::GPU >> 9)) / 8] ^= 4096; break;
            case 1: f.descriptor.length = 4096; break;
            case 2: put(&f.mapping, 0x90, uintptr_t(0)); break;
            case 3: display13FBGTT.sharedPoolPrefix = 4096; break;
            case 4: sharedReady = false; break;
            case 5: put(&f.fb, 0x4288, uint8_t(0)); break;
            case 6: aperture.length = 4096; break;
            case 7: f.bar.length = 4096; break;
            case 8: display13FBPower.bridge.state.faulted = true; break;
            case 9: deviceReady = false; break;
            case 10: layoutReady = false; break;
            case 11: pci.command = 0; break;
            case 12: display13FBPower.memoryFaulted = true; break;
        }
        // Requalification must withdraw the old CPU authorization even when
        // the caller requested no new publication (as retirement does).
        const auto result = display13FBInspectMemory(&f.fb, false, 0, failure & 1U);
        TEST_REQUIRE(result.status != Status::Complete);
        TEST_REQUIRE(!selected.publishedScanout && peer.publishedScanout == 0x123400);
        TEST_REQUIRE(!display13FBAssociations(&f.controller, f.controller.meta.bytes, &f.fb,
            f.fb.meta.bytes, reinterpret_cast<uintptr_t>(&f.owner)));
    }
    // An invalid caller's selected pipe must never revoke a peer's proof.
    Fixture f;
    display13FBPower = {};
    display13FBPower.pipe[1].memoryFramebuffer = &f.fb;
    display13FBPower.pipe[1].publishedScanout = 0x567800;
    TEST_REQUIRE(display13FBInspectMemory(&f.fb, false, 0).status != Status::Complete);
    TEST_REQUIRE(display13FBPower.pipe[1].publishedScanout == 0x567800);
    TEST_REQUIRE(display13FBInspectMemory(&f.fb, false, 3).status != Status::Complete);
    TEST_REQUIRE(display13FBPower.pipe[1].publishedScanout == 0x567800);
    std::puts("PASS surface publication: 13 failed requalifications revoke stale IRQ authorization; peers retained");
}

static void testSetupOutcome() {
    using Display13FBMemory::Status;
    for (const bool matching : {false, true}) {
        Fixture f;
        IOPCIDevice pci;
        IOMemoryDescriptor aperture;
        aperture.length = 0x10000000;
        pci.aperture = &aperture;
        f.controller.provider = &pci;
        put(&f.controller, 0xC80, &aperture);
        put(&f.owner, 0x13C0, uint32_t(Fixture::Reserve));
        put(&f.fb, 0x4330, uint32_t(Fixture::GPU + (matching ? 0 : 4096)));
        display13FBPower = {};
        display13FBPower.controller = &f.controller;
        display13FBPower.map = &f.bar;
        auto &selected = display13FBPower.pipe[0];
        selected.memoryFramebuffer = &f.fb;
        auto &peer = display13FBPower.pipe[1];
        peer.memoryFramebuffer = &f.mapping;
        peer.publishedScanout = 0x123400;
        deviceReady = layoutReady = sharedReady = true;
        display13FBGTT.sharedPoolPrefix = 0;
        uint64_t record[20] {};
        // This executes the real setup's final backing inspection and its
        // independent native-base check. A complete PTE proof is insufficient
        // when setup then rejects that final address.
        const auto result = setupFinalOutcome(&f.fb, 0, true, record);
        TEST_REQUIRE(result.status == (matching ? Status::Complete : Status::ApertureRange));
        TEST_REQUIRE(selected.memory.status == result.status);
        TEST_REQUIRE(display13FBPower.memoryFaulted == !matching);
        TEST_REQUIRE(selected.publishedScanout ==
            (matching ? reinterpret_cast<uintptr_t>(f.surface) : uintptr_t(0)));
        TEST_REQUIRE(peer.publishedScanout == 0x123400);
        TEST_REQUIRE(display13FBAssociations(&f.controller, f.controller.meta.bytes, &f.fb,
            f.fb.meta.bytes, reinterpret_cast<uintptr_t>(&f.owner)) == matching);
        if (matching) {
            // A refused setup for another framebuffer cannot revoke its peer.
            TEST_REQUIRE(setupFinalOutcome(&f.fb, 1, false, record).status == Status::Unavailable);
            TEST_REQUIRE(peer.publishedScanout == 0x123400);
        }
    }
    std::puts("PASS final setup: matching base admitted; post-proof base mismatch withdraws IRQ authorization; peer retained");
}

struct VBLFixture : Fixture {
    IOPCIDevice pci;
    IOMemoryDescriptor aperture;
    OSObject peerFB {"Framebuffer", 0x4B90};
    OSObject path {"DisplayPath", 0x3730}, peerPath {"DisplayPath", 0x3730};
    uint8_t peerSurface[64] {};
    IRQModel::IO mmio;
    XE xe;
    unsigned pipe, peer;
    explicit VBLFixture(unsigned selected, bool shared, bool initiallyArmed = true, bool initiallyPowered = true,
        bool nativeBacking = true, bool dsiPeer = false)
        : pipe(selected), peer(dsiPeer ? 0 : (selected + 1) % 3) {
        using namespace Display13FBIRQ;
        TEST_REQUIRE(!dsiPeer || (selected > 0 && selected < 3));
        aperture.length = 0x10000000;
        pci.aperture = &aperture;
        controller.provider = &pci;
        put(&controller, 0xC80, &aperture);
        put(&owner, 0x13C0, uint32_t(Reserve));
        put(&controller, 0xD5C, uint32_t(2));
        put(&controller, 0xD68, &peerFB);
        put(&peerFB, 0x1D0, &controller);
        put(&peerFB, 0x1DC, uint32_t(1));
        put(&peerFB, 0x4288, uint8_t(0xFF));
        std::memcpy(peerSurface, surface, sizeof(surface));
        put(peerSurface, 0x20, GPU + Bytes);
        put(&peerFB, 0x4348, peerSurface);
        for (unsigned i = 0; i < Bytes / 4096; ++i)
            bar.words[(0x800000 + ((GPU + Bytes) >> 9)) / 8 + i] = (descriptor.base + i * 4096) | 0x99;
        put(&path, 0x32B0, &fb);
        put(&path, 0x3640, uint32_t(pipe));
        put(&peerPath, 0x32B0, &peerFB);
        put(&peerPath, 0x3640, uint32_t(peer));
        put(&fb, 0x4A00, uint32_t(1));
        put(&fb, 0x4A08, &path);
        put(&peerFB, 0x4A00, uint32_t(1));
        put(&peerFB, 0x4A08, &peerPath);
        put(&fb, 0x4330, uint32_t(GPU));
        put(&peerFB, 0x4330, uint32_t(GPU + Bytes));
        display13FBPower = {};
        display13FBPower.controller = &controller;
        display13FBPower.map = &bar;
        if (initiallyArmed && nativeBacking) display13FBPower.pipe[pipe].memoryFramebuffer = &fb;
        if (nativeBacking) display13FBPower.pipe[peer].memoryFramebuffer = &peerFB;
        deviceReady = layoutReady = sharedReady = true;
        display13FBGTT.sharedPoolPrefix = 0;
        if (initiallyArmed && nativeBacking)
            TEST_REQUIRE(display13FBInspectMemory(&fb, false, pipe).status == Display13FBMemory::Status::Complete);
        else put(&fb, 0x4348, uintptr_t(0));
        if (nativeBacking)
            TEST_REQUIRE(display13FBInspectMemory(&peerFB, false, peer).status == Display13FBMemory::Status::Complete);
        else put(&peerFB, 0x4348, uintptr_t(0));
        callbackXE = &xe;
        xe.adlnOutputWiring.valid = true;
        xe.adlnOutputWiring.dp = dsiPeer ? 2 : 3;
        xe.adlnOutputWiring.dsi = dsiPeer ? 1 : 0;
        xe.orgDisplay13FBIRQ[4] = nativeProcessIRQ;
        xe.orgAlderLakeNScanoutAllocate = nativeAllocateScanout;
        display13FBIRQ = {};
        display13FBIRQ.base = &mmio;
        display13FBIRQ.lock = &irqMutex;
        nativeRegisterIO = &mmio;
        display13FBIRQ.controller = &controller;
        if (dsiPeer) {
            display13FBIRQ.state.transcoders.dsi0Pipe = 0;
            display13FBPower.transcoders.dsi0Pipe = 0;
        }
        display13FBIRQ.admittedPipes = (initiallyArmed ? 1U << pipe : 0) | (1U << peer);
        sharedGT = shared ? NativeGT : 0;
        if (!initiallyPowered) mmio.wells &= ~(1U << (10 + 2 * pipe));
        for (unsigned p = 0; p < 3; ++p)
            mmio.r[0x70008 + 0x1000 * p] = ((p == pipe && initiallyArmed) || p == peer) ? 0xC0000000 : 0;
        if (dsiPeer) {
            mmio.r[0x70008] = 0;
            mmio.r[0x7B008] = 0xC0000000;
            mmio.r[0x6B400] = Enable; // DSI0 input selector for pipe A.
        }
        TEST_REQUIRE(XE::wrapDisplay13FBEnableIRQ(&controller) == kIOReturnSuccess);
        if (initiallyArmed) XE::wrapDisplay13FBConfigureVBL(&controller, &fb, &path, true, true);
        XE::wrapDisplay13FBConfigureVBL(&controller, &peerFB, &peerPath, true, true);
        TEST_REQUIRE(display13FBIRQ.state.enabled && !display13FBIRQ.state.faulted);
        TEST_REQUIRE(bool(mmio.r[PipeIIR(pipe) + 4] & 1) == initiallyArmed);
        TEST_REQUIRE(mmio.r[PipeIIR(peer) + 4] & 1);
        delivered = {};
        nativeIRQCalls = 0;
    }
    void revoke(bool finalBase) {
        if (finalBase) {
            put(&fb, 0x4330, uint32_t(GPU + 4096));
            uint64_t record[20] {};
            TEST_REQUIRE(setupFinalOutcome(&fb, pipe, true, record).status == Display13FBMemory::Status::ApertureRange);
        } else {
            bar.words[(0x800000 + (GPU >> 9)) / 8] ^= 4096;
            TEST_REQUIRE(display13FBInspectMemory(&fb, false, pipe).status != Display13FBMemory::Status::Complete);
        }
        TEST_REQUIRE(!display13FBPower.pipe[pipe].publishedScanout);
        TEST_REQUIRE(display13FBPower.nativeScanoutBlocked & (1U << pipe));
        TEST_REQUIRE(!(display13FBPower.nativeScanoutBlocked & (1U << peer)));
        TEST_REQUIRE(display13FBPower.pipe[peer].publishedScanout == reinterpret_cast<uintptr_t>(peerSurface));
        TEST_REQUIRE(!display13FBAssociations(&controller, controller.meta.bytes, &fb, fb.meta.bytes,
            reinterpret_cast<uintptr_t>(&owner)));
        TEST_REQUIRE(display13FBAssociations(&controller, controller.meta.bytes, &peerFB, peerFB.meta.bytes,
            reinterpret_cast<uintptr_t>(&owner)));
    }
    void vbl(bool enabled, bool getLock, OSObject *selectedPath = nullptr, IOService *selectedFB = nullptr) {
        const auto acquired = lockAcquires, released = lockReleases;
        if (!getLock) irqMutex.lock();
        irqLocked = !getLock; // Model the native transaction's already-held lock.
        XE::wrapDisplay13FBConfigureVBL(&controller, selectedFB ? selectedFB : &fb,
            selectedPath ? selectedPath : &path, enabled, getLock);
        TEST_REQUIRE(irqLocked == !getLock);
        TEST_REQUIRE(lockAcquires == acquired + unsigned(getLock) && lockReleases == released + unsigned(getLock));
        irqLocked = false;
        if (!getLock) irqMutex.unlock();
    }
};

struct InitialVBLFixture : VBLFixture {
    OSObject plane {"PrimaryPlane", 0x1C8}, port {"PhysicalPort", 0x580};
    OSObject access {"RegisterAccess", 0x68};
    IOLock ownerLock;
    IORecursiveLock nativeMutex;
    explicit InitialVBLFixture(unsigned selected, bool shared, bool initiallyPowered, bool dsiPeer = false)
        : VBLFixture(selected, shared, false, initiallyPowered, true, dsiPeer) {
        using namespace Display13FBIRQ;
        // Use the real native path binding: independent FB index, pipe and
        // physical port, native plane table, copied platform configuration.
        xe.adlnPlatform[0x12] = Display13FBTopology::Ports;
        for (unsigned ddi = 0; ddi < Display13FBTopology::Ports; ++ddi) {
            const uint32_t config[] {ddi, ddi < 3 ? ddi + 1 : ddi + 6,
                1, ddi < 3 ? 0U : 1U, 0x400, 0x201};
            std::memcpy(xe.adlnPlatform + 0x20 + 24 * ddi, config, sizeof(config));
        }
        if (dsiPeer) TEST_REQUIRE(xe.adlnOutputWiring.apply(xe.adlnPlatform, sizeof(xe.adlnPlatform)));
        put(&controller, 0xC40, &access);
        put(&fb, 0x4A40, &access);
        put(&path, 0x32C8, &plane);
        put(&path, 0x3648, &port);
        const unsigned physicalPort = dsiPeer ? 1 : 0;
        put(&port, 0x120, uint32_t(physicalPort));
        put(&port, 0x548, static_cast<void *>(xe.adlnPlatform + 0x20 + 24 * physicalPort));
        put(&controller, 0xF58 + 8 * 5 * pipe, &plane);
        put(&plane, 0x68, &fb);
        put(&plane, 0x70, &path);
        put(&plane, 0x90, &access);
        put(&plane, 0x78, uint32_t(pipe));
        put(&plane, 0x7C, uint32_t(5 * pipe));
        put(&plane, 0x98, uint32_t(0x70180 + 0x1000 * pipe));
        put(&plane, 0xA0, uint32_t(0x7027C + 0x1000 * pipe));
        put(&plane, 0xA4, uint32_t(0x7017C + 0x1000 * pipe));
        put(&fb, 0x4220, &nativeMutex);
        display13FBPower.lock = &ownerLock;
        put(&controller, 0x1A10, uint32_t(1));
        put(&controller, 0x1A10 + 0x20, uint32_t(8192));
        put(&controller, 0x1A10 + 0x24, uint32_t(2));
        display13FBGTT.sharedPoolPrefix = Reserve;
        TEST_REQUIRE(display13FBInspectMemory(&peerFB, false, peer).status == Display13FBMemory::Status::Complete);
        TEST_REQUIRE(adlnInspectPathBinding(&fb, &path, xe.adlnPlatform, xe.adlnOutputWiring).status == TGLFBBinding::Status::Complete);
        auto &irq = display13FBIRQ;
        const auto active = irq.state.active, configured = irq.state.configured;
        TEST_REQUIRE(!(active & (1U << pipe)) && bool(configured & (1U << pipe)) == initiallyPowered);
        TEST_REQUIRE(!(irq.admittedPipes & (1U << pipe)) && !display13FBPower.pipe[pipe].memoryFramebuffer);
        nativeAllocatedSurface = reinterpret_cast<uintptr_t>(surface);
        nativeAllocationCalls = 0;
        // Execute the complete producer. Its native allocation boundary sets
        // the surface; real path/backing proofs then retain and admit the FB.
        const auto allocated = XE::wrapAlderLakeNScanoutAllocate(&fb);
        if (!allocated) {
            std::fprintf(stderr, "Allocation producer refused: admitted=%llu native=%llu result=%llu status=%llu pipe=%llu binding=%llu surfaceStatus=%u physical=%u\n",
                static_cast<unsigned long long>(lastAllocationRecord[2]), static_cast<unsigned long long>(lastAllocationRecord[6]),
                static_cast<unsigned long long>(lastAllocationRecord[10]), static_cast<unsigned long long>(lastAllocationRecord[9]),
                static_cast<unsigned long long>(lastAllocationRecord[12]), static_cast<unsigned long long>(lastAllocationRecord[13]),
                unsigned(display13FBPower.pipe[pipe].scanout.status), descriptor.physicalCalls);
        }
        TEST_REQUIRE(allocated);
        TEST_REQUIRE(nativeAllocationCalls == 1 && fb.retains == 1);
        TEST_REQUIRE(!ownerLock.held && !nativeMutex.depth);
        TEST_REQUIRE(display13FBPower.pipe[pipe].memoryFramebuffer == &fb);
        TEST_REQUIRE(display13FBPower.pipe[pipe].publishedScanout == reinterpret_cast<uintptr_t>(surface));
        TEST_REQUIRE(display13FBPower.pipe[pipe].powerPath.path == reinterpret_cast<uintptr_t>(&path));
        TEST_REQUIRE(irq.admittedPipes & (1U << pipe));
        TEST_REQUIRE(irq.state.active == active && irq.state.configured == configured);
    }
    void activateWithProof(bool getLock) {
        using namespace Display13FBIRQ;
        mmio.wells |= 1U << (10 + 2 * pipe);
        mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
        uint64_t record[20] {};
        TEST_REQUIRE(setupFinalOutcome(&fb, pipe, true, record).status == Display13FBMemory::Status::Complete);
        vbl(true, getLock);
        TEST_REQUIRE(display13FBIRQ.status == Status::Complete && !display13FBIRQ.state.faulted);
        TEST_REQUIRE((display13FBIRQ.state.active & display13FBIRQ.state.configured & (1U << pipe)) != 0);
    }
    void park() {
        using namespace Display13FBIRQ;
        auto &irq = display13FBIRQ;
        mmio.r[0x70008 + 0x1000 * pipe] = 0;
        const auto saved = IOSimpleLockLockDisableInterrupt(irq.lock);
        Display13FBIRQIO io {irq.base};
        const auto master = io.read(Master);
        const auto wasEnabled = irq.state.enabled;
        // Model the caller's masked/drained scope, then let the production
        // park operation prove stopped consumers and change active itself.
        io.write(Master, 0);
        irq.state.enabled = false;
        TEST_REQUIRE(parkStoppedPipe(io, irq.state, pipe, irq.handlers, irq.softwareHandlers,
            Display13FBMemory::field<uint32_t>(&controller, 0xE08)) == Status::Complete);
        irq.state.enabled = wasEnabled;
        io.write(Master, master & Enable);
        adlnIRQCache(&controller, io);
        IOSimpleLockUnlockEnableInterrupt(irq.lock, saved);
        TEST_REQUIRE(!(irq.state.active & (1U << pipe)) && (irq.state.configured & (1U << pipe)));
        TEST_REQUIRE(irq.state.active & (1U << peer));
    }
};

static bool nativeInGate(const IOWorkLoop *) { return true; }
static bool nativeTryGate(IOWorkLoop *) { return true; }
static void nativeOpenGate(IOWorkLoop *) {}

static void installPool(InitialVBLFixture &f) {
    put(&f.fb, 0x4348, uintptr_t(0));
    put(&f.fb, 0x4288, uint8_t(0));
    put(&f.controller, 0xDF5, uint8_t(3));
    put(&f.controller, 0xDF4, uint8_t(1));
    put(&f.controller, 0xDF0, uint32_t(1));
    put(&f.controller, 0x1A28, xelpMemory.base);
    put(f.bar.words.data(), 0x45404, uint32_t(0xFC0F));
    f.bar.words[0x800000 / 8] = xelpMemory.base | 1;
    f.bar.words[0x800000 / 8 + 1] = (xelpMemory.base + 4096) | 1;
}

static void prepareSetup(InitialVBLFixture &f, IOWorkLoop &gate, bool pool) {
    display13FBPower.workLoop = &gate;
    put(&f.controller, 0xE00, &gate);
    f.xe.adlnWorkLoopInGate = reinterpret_cast<uintptr_t>(nativeInGate);
    f.xe.adlnWorkLoopTryClose = reinterpret_cast<uintptr_t>(nativeTryGate);
    f.xe.adlnWorkLoopOpen = reinterpret_cast<uintptr_t>(nativeOpenGate);
    f.xe.orgAlderLakeNScanoutSetup = nativeSetupScanout;
    nativeSetupCalls = 0;
    put(&f.fb, 0x420C, uint32_t(pool ? 0 : 1));
    if (pool) installPool(f);
    put(&f.fb, 0x4330, uint32_t(pool ? 0 : Fixture::GPU));
    f.mmio.r[0x70008 + 0x1000 * f.pipe] = 0xC0000000;
}

struct PipeIRQObservation {
    unsigned pipe;
    uint32_t imr, ier, pending, dsb[3];
    PipeIRQObservation(InitialVBLFixture &f, unsigned selected)
        : pipe(selected), imr(f.mmio.r[Display13FBIRQ::PipeIIR(pipe) - 4]),
          ier(f.mmio.r[Display13FBIRQ::PipeIIR(pipe) + 4]), pending(f.mmio.r[Display13FBIRQ::PipeIIR(pipe)]) {
        for (unsigned d = 0; d < 3; ++d) dsb[d] = f.mmio.r[Display13FBIRQ::DSBInterrupt(pipe, d)];
    }
    void unchanged(InitialVBLFixture &f) const {
        TEST_REQUIRE(f.mmio.r[Display13FBIRQ::PipeIIR(pipe) - 4] == imr);
        TEST_REQUIRE(f.mmio.r[Display13FBIRQ::PipeIIR(pipe) + 4] == ier);
        TEST_REQUIRE(f.mmio.r[Display13FBIRQ::PipeIIR(pipe)] == pending);
        for (unsigned d = 0; d < 3; ++d) TEST_REQUIRE(f.mmio.r[Display13FBIRQ::DSBInterrupt(pipe, d)] == dsb[d]);
    }
};

static void testSynchronousSetup() {
    using namespace Display13FBIRQ;
    unsigned cases = 0;
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (const bool getLock : {false, true})
            for (unsigned mode = 0; mode < 6; ++mode) {
                InitialVBLFixture f(pipe, true, true);
                IOWorkLoop gate;
                // Mode 2 starts in a proved stolen slot, then uses the real
                // routed allocator to publish a different native record/base.
                prepareSetup(f, gate, mode == 1 || mode == 2 || mode == 5);
                struct Callback {
                    InitialVBLFixture *fixture;
                    bool getLock;
                    unsigned mode;
                    uint8_t replacement[64] {};
                    bool enabledBeforeReturn {}, disabledBeforeReturn {};
                } callback {&f, getLock, mode};
                std::memcpy(callback.replacement, f.surface, sizeof(callback.replacement));
                constexpr uint64_t replacementGPU = Fixture::GPU + 2 * Fixture::Bytes;
                put(callback.replacement, 0x20, replacementGPU);
                for (unsigned i = 0; i < Fixture::Bytes / 4096; ++i)
                    f.bar.words[(0x800000 + (replacementGPU >> 9)) / 8 + i] = (f.descriptor.base + i * 4096) | 0x99;
                nativeSetupContext = &callback;
                nativeSetupAction = [](void *opaque) {
                    auto &cb = *static_cast<Callback *>(opaque);
                    auto &model = *cb.fixture;
                    auto &p = display13FBPower.pipe[model.pipe];
                    const auto bit = 1U << model.pipe, peerBit = 1U << model.peer;
                    const auto framebuffer = reinterpret_cast<uintptr_t>(&model.fb);
                    TEST_REQUIRE(p.scanoutSetupOwner == framebuffer && p.scanoutSetupToken);
                    TEST_REQUIRE(p.setupThread == reinterpret_cast<uintptr_t>(current_thread()));
                    TEST_REQUIRE(p.scanoutIRQValid && p.scanoutIRQFramebuffer == framebuffer);
                    TEST_REQUIRE(model.nativeMutex.depth == 1 && !model.ownerLock.held);
                    const auto master = model.mmio.r[Master];
                    model.mmio.r[PipeIIR(model.peer)] = 8U | (1U << 13);
                    model.mmio.r[DSBInterrupt(model.peer, 0)] |= 1;
                    const PipeIRQObservation peer(model, model.peer), target(model, model.pipe);
                    model.vbl(false, cb.getLock, &model.peerPath, &model.peerFB);
                    model.vbl(true, cb.getLock, &model.peerPath, &model.peerFB);
                    TEST_REQUIRE(XE::wrapDisplay13FBEnableIRQ(&model.controller) == kIOReturnSuccess);
                    peer.unchanged(model);
                    target.unchanged(model);
                    TEST_REQUIRE(!(display13FBIRQ.state.active & bit));
                    if (cb.mode == 2) {
                        put(&model.fb, 0x4288, uint8_t(0xFF));
                        put(&model.controller, 0xDF0, uint32_t(0));
                        put(&model.controller, 0xDF4, uint8_t(0));
                        nativeAllocatedSurface = reinterpret_cast<uintptr_t>(cb.replacement);
                        TEST_REQUIRE(XE::wrapAlderLakeNScanoutAllocate(&model.fb));
                        TEST_REQUIRE(p.scanoutIRQValid && p.scanoutIRQRecord == nativeAllocatedSurface);
                        TEST_REQUIRE(p.scanoutIRQBase == replacementGPU && p.scanoutIRQSlot == 0xFF);
                        TEST_REQUIRE(display13FBUnprovenNativePipes(&model.controller, 7) & bit);
                        // The new allocation alone cannot authorize the old
                        // base still installed in the target framebuffer.
                        model.vbl(true, cb.getLock);
                        TEST_REQUIRE(display13FBIRQ.status == Status::Unavailable && !display13FBIRQ.state.faulted);
                        TEST_REQUIRE(!(display13FBIRQ.state.active & bit));
                        target.unchanged(model);
                        put(&model.fb, 0x4330, uint32_t(replacementGPU));
                    }
                    uintptr_t peerToken = 0;
                    IOService *peerHold = nullptr;
                    if (cb.mode == 3) {
                        IOLockLock(&model.ownerLock);
                        peerHold = display13FBUpdateScanoutProof(model.peer, reinterpret_cast<uintptr_t>(&model.peerFB),
                            Display13FBScanoutProof::BeginSetup, nullptr, reinterpret_cast<uintptr_t>(&peerToken));
                        IOLockUnlock(&model.ownerLock);
                        TEST_REQUIRE(peerHold == &model.peerFB);
                    }
                    const auto held = display13FBUnprovenNativePipes(&model.controller, 7);
                    TEST_REQUIRE(held == (bit | (cb.mode == 3 ? peerBit : 0)));
                    model.mmio.writes.clear();
                    model.vbl(true, cb.getLock);
                    TEST_REQUIRE(display13FBIRQ.status == Status::Complete && !display13FBIRQ.state.faulted);
                    TEST_REQUIRE((display13FBIRQ.state.active & bit) && (model.mmio.r[PipeIIR(model.pipe) + 4] & 1));
                    TEST_REQUIRE(!(model.mmio.r[PipeIIR(model.pipe) - 4] & 1));
                    cb.enabledBeforeReturn = true;
                    TEST_REQUIRE(display13FBUnprovenNativePipes(&model.controller, 7) == held);
                    constexpr uint32_t targetPending = 1U | 8U | (1U << 13);
                    model.mmio.r[PipeIIR(model.pipe)] = targetPending;
                    model.mmio.r[DSBInterrupt(model.pipe, 0)] |= 1;
                    const auto targetDSB = model.mmio.r[DSBInterrupt(model.pipe, 0)];
                    model.vbl(false, cb.getLock);
                    TEST_REQUIRE(display13FBIRQ.status == Status::Complete);
                    TEST_REQUIRE(!(model.mmio.r[PipeIIR(model.pipe) + 4] & 1) && (model.mmio.r[PipeIIR(model.pipe) - 4] & 1));
                    TEST_REQUIRE(model.mmio.r[PipeIIR(model.pipe)] == (targetPending & ~1U));
                    TEST_REQUIRE(model.mmio.r[DSBInterrupt(model.pipe, 0)] == targetDSB);
                    cb.disabledBeforeReturn = true;
                    peer.unchanged(model);
                    model.vbl(true, cb.getLock);
                    TEST_REQUIRE(display13FBIRQ.status == Status::Complete && (model.mmio.r[PipeIIR(model.pipe) + 4] & 1));
                    TEST_REQUIRE(model.mmio.r[Master] == master);
                    for (const auto reg : model.mmio.writes)
                        TEST_REQUIRE(reg != Master && reg != GfxMaster && reg != PipeIIR(model.peer) &&
                            reg != PipeIIR(model.peer) - 4 && reg != PipeIIR(model.peer) + 4);
                    peer.unchanged(model);
                    if (peerHold) {
                        TEST_REQUIRE(display13FBUnprovenNativePipes(&model.controller, 7) & peerBit);
                        IOLockLock(&model.ownerLock);
                        display13FBUpdateScanoutProof(model.peer, reinterpret_cast<uintptr_t>(peerHold),
                            Display13FBScanoutProof::EndSetup, nullptr, reinterpret_cast<uintptr_t>(&peerToken));
                        IOLockUnlock(&model.ownerLock);
                    }
                    if (cb.mode >= 4) {
                        // The sole synchronous request was accepted earlier.
                        // A later final-base rejection still must withdraw its
                        // authorization without losing the active peer.
                        const auto base = Display13FBMemory::field<uint32_t>(&model.fb, 0x4330);
                        put(&model.fb, 0x4330, base + 4096);
                    }
                };
                XE::wrapAlderLakeNScanoutSetup(&f.fb);
                const auto &p = display13FBPower.pipe[pipe];
                TEST_REQUIRE(nativeSetupCalls == 1 && callback.enabledBeforeReturn && callback.disabledBeforeReturn);
                TEST_REQUIRE(!p.setupThread && !p.scanoutSetupOwner && !p.scanoutSetupToken);
                const bool accepted = mode < 4;
                TEST_REQUIRE(p.scanoutIRQValid == accepted && display13FBPower.memoryFaulted == !accepted);
                TEST_REQUIRE(display13FBPower.nativeScanoutBlocked == (accepted ? 0U : 1U << pipe));
                TEST_REQUIRE(lastSetupRecord[17] == uint64_t(accepted ? Display13FBMemory::Status::Complete : Display13FBMemory::Status::ApertureRange));
                TEST_REQUIRE(!f.nativeMutex.depth && !f.ownerLock.held);
                if (!accepted) {
                    TEST_REQUIRE(!p.publishedScanout);
                    f.vbl(true, getLock);
                    TEST_REQUIRE(display13FBIRQ.status == Status::Unavailable && !display13FBIRQ.state.faulted);
                    TEST_REQUIRE(!(f.mmio.r[PipeIIR(pipe) + 4] & 1));
                }
                f.vbl(false, getLock);
                TEST_REQUIRE(display13FBIRQ.status == Status::Complete && !(f.mmio.r[PipeIIR(pipe) + 4] & 1));
                f.mmio.r[Master] = Enable | (1U << (16 + f.peer));
                TEST_REQUIRE(XE::wrapDisplay13FBProcessIRQ(&f.controller));
                TEST_REQUIRE(nativeIRQCalls == 1 && delivered.pipe == nativePipe(8U | (1U << 13), f.peer));
                ++cases;
            }
    TEST_REQUIRE(cases == 36);
    std::puts("PASS synchronous Setup: 24 native/pool/replacement/two-hold positives and 12 late native/pool rejections honor enable/disable before native return and preserve peers afterwards");
}

static void testSetupProofBoundaries() {
    using namespace Display13FBIRQ;
    unsigned cases = 0;
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (const bool getLock : {false, true})
            for (unsigned failure = 0; failure < 10; ++failure) {
                InitialVBLFixture f(pipe, true, true);
                IOWorkLoop gate;
                prepareSetup(f, gate, failure >= 8);
                struct Callback { InitialVBLFixture *fixture; bool getLock; unsigned failure; bool observed {}; } callback {&f, getLock, failure};
                nativeSetupContext = &callback;
                nativeSetupAction = [](void *opaque) {
                    auto &cb = *static_cast<Callback *>(opaque);
                    auto &model = *cb.fixture;
                    auto &p = display13FBPower.pipe[model.pipe];
                    const auto before = p;
                    TEST_REQUIRE(before.scanoutIRQValid && before.scanoutSetupOwner == reinterpret_cast<uintptr_t>(&model.fb));
                    const auto publication = p.publishedScanout;
                    const auto base = Display13FBMemory::field<uint32_t>(&model.fb, 0x4330);
                    switch (cb.failure) {
                        case 0: case 8: p.scanoutIRQValid = false; break; // No fresh validity, even with old publication or zero pool tuple.
                        case 1: p.scanoutIRQFramebuffer = reinterpret_cast<uintptr_t>(&model.peerFB); break;
                        case 2: p.scanoutIRQRecord = reinterpret_cast<uintptr_t>(model.peerSurface); break;
                        case 3: put(&model.fb, 0x4330, base + 4096); break;
                        case 4: case 9: p.scanoutIRQSlot ^= 1; break;
                        case 5: break; // The request runs on a genuinely different host thread below.
                        case 6: p.setupThread = 0; break;
                        case 7:
                            model.bar.words[(0x800000 + (Fixture::GPU >> 9)) / 8] ^= 4096;
                            IOLockLock(&model.ownerLock);
                            TEST_REQUIRE(display13FBInspectMemory(&model.fb, false, model.pipe).status != Display13FBMemory::Status::Complete);
                            IOLockUnlock(&model.ownerLock);
                            TEST_REQUIRE(!p.scanoutIRQValid && !p.publishedScanout && (display13FBPower.nativeScanoutBlocked & (1U << model.pipe)));
                            break;
                    }
                    if (cb.failure == 0) TEST_REQUIRE(publication && p.publishedScanout == publication);
                    if (cb.failure >= 8) TEST_REQUIRE(!publication && !base && !p.scanoutIRQRecord);
                    const auto registers = model.mmio.r;
                    const auto active = display13FBIRQ.state.active;
                    model.mmio.writes.clear();
                    if (cb.failure == 5) {
                        const auto caller = reinterpret_cast<uintptr_t>(current_thread());
                        std::thread other([&] {
                            TEST_REQUIRE(reinterpret_cast<uintptr_t>(current_thread()) != caller);
                            model.vbl(true, cb.getLock);
                        });
                        other.join();
                    } else model.vbl(true, cb.getLock);
                    TEST_REQUIRE(display13FBIRQ.status == Status::Unavailable && !display13FBIRQ.state.faulted);
                    TEST_REQUIRE(display13FBIRQ.state.active == active && model.mmio.writes.empty() && model.mmio.r == registers);
                    TEST_REQUIRE(p.scanoutSetupOwner == before.scanoutSetupOwner && p.scanoutSetupToken == before.scanoutSetupToken);
                    cb.observed = true;
                    if (cb.failure == 7) {
                        model.bar.words[(0x800000 + (Fixture::GPU >> 9)) / 8] ^= 4096;
                        IOLockLock(&model.ownerLock);
                        TEST_REQUIRE(display13FBInspectMemory(&model.fb, false, model.pipe).status == Display13FBMemory::Status::Complete);
                        IOLockUnlock(&model.ownerLock);
                        TEST_REQUIRE(p.scanoutIRQValid && !display13FBPower.nativeScanoutBlocked);
                    } else {
                        p.scanoutIRQValid = before.scanoutIRQValid;
                        p.scanoutIRQFramebuffer = before.scanoutIRQFramebuffer;
                        p.scanoutIRQRecord = before.scanoutIRQRecord;
                        p.scanoutIRQSlot = before.scanoutIRQSlot;
                        p.setupThread = before.setupThread;
                        put(&model.fb, 0x4330, base);
                    }
                };
                XE::wrapAlderLakeNScanoutSetup(&f.fb);
                TEST_REQUIRE(nativeSetupCalls == 1 && callback.observed);
                TEST_REQUIRE(!f.nativeMutex.depth && !f.ownerLock.held && !display13FBPower.memoryFaulted);
                TEST_REQUIRE(!display13FBPower.pipe[pipe].scanoutSetupOwner && !display13FBPower.pipe[pipe].scanoutSetupToken);
                TEST_REQUIRE(display13FBPower.pipe[pipe].scanoutIRQValid);
                f.vbl(true, getLock);
                TEST_REQUIRE(display13FBIRQ.status == Status::Complete && !display13FBIRQ.state.faulted);
                ++cases;
            }
    TEST_REQUIRE(cases == 60);
    std::puts("PASS Setup proof boundaries: 60 stale/invalid tuple, old publication, zero-pool, wrong-thread and real failed-inspection cases refuse activation without changing peer banks");
}

static void testNestedSetup() {
    using namespace Display13FBIRQ;
    unsigned cases = 0;
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (const bool getLock : {false, true})
            for (const bool pool : {false, true}) {
                InitialVBLFixture f(pipe, true, true);
                IOWorkLoop gate;
                prepareSetup(f, gate, pool);
                struct Callback { InitialVBLFixture *fixture; bool getLock; unsigned depth {}, observed {}; } callback {&f, getLock};
                nativeSetupContext = &callback;
                nativeSetupAction = [](void *opaque) {
                    auto &cb = *static_cast<Callback *>(opaque);
                    auto &model = *cb.fixture;
                    auto &p = display13FBPower.pipe[model.pipe];
                    const auto thread = reinterpret_cast<uintptr_t>(current_thread()), token = p.scanoutSetupToken;
                    ++cb.depth;
                    TEST_REQUIRE(model.nativeMutex.depth == cb.depth && !model.ownerLock.held);
                    TEST_REQUIRE(p.scanoutSetupOwner == reinterpret_cast<uintptr_t>(&model.fb) && token && p.setupThread == thread);
                    if (cb.depth == 1) {
                        model.vbl(true, cb.getLock, &model.peerPath, &model.peerFB);
                        TEST_REQUIRE(!(display13FBIRQ.state.active & (1U << model.pipe)));
                        XE::wrapAlderLakeNScanoutSetup(&model.fb);
                        TEST_REQUIRE(p.setupThread == thread && p.scanoutSetupToken == token);
                        TEST_REQUIRE(p.scanoutSetupOwner == reinterpret_cast<uintptr_t>(&model.fb));
                    } else TEST_REQUIRE(cb.depth == 2);
                    model.vbl(true, cb.getLock);
                    TEST_REQUIRE(display13FBIRQ.status == Status::Complete && (model.mmio.r[PipeIIR(model.pipe) + 4] & 1));
                    TEST_REQUIRE(display13FBUnprovenNativePipes(&model.controller, 7) & (1U << model.pipe));
                    model.vbl(false, cb.getLock);
                    TEST_REQUIRE(display13FBIRQ.status == Status::Complete && !(model.mmio.r[PipeIIR(model.pipe) + 4] & 1));
                    ++cb.observed;
                    --cb.depth;
                };
                XE::wrapAlderLakeNScanoutSetup(&f.fb);
                const auto &p = display13FBPower.pipe[pipe];
                TEST_REQUIRE(nativeSetupCalls == 2 && callback.observed == 2 && !callback.depth);
                TEST_REQUIRE(!p.setupThread && !p.scanoutSetupOwner && !p.scanoutSetupToken && p.scanoutIRQValid);
                TEST_REQUIRE(!f.nativeMutex.depth && !f.ownerLock.held && !display13FBPower.memoryFaulted);
                ++cases;
            }
    TEST_REQUIRE(cases == 12);
    std::puts("PASS nested Setup: 12 native/pool cases preserve outer transaction/token/thread and honor inner and outer synchronous VBL requests");
}

// The native setup body is the sole modeled call boundary here. The complete
// wrapper performs its own preflight, dropped-owner callback, nested allocate,
// final binding/base proof and publication. A peer IRQ can run in that window.
static bool testCompleteSetupPublication() {
    using namespace Display13FBIRQ;
    unsigned failures = 0, cases = 0;
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (const bool wasBlocked : {false, true})
            for (unsigned mode = 0; mode < 5; ++mode) {
                InitialVBLFixture f(pipe, true, true);
                auto &irq = display13FBIRQ;
                const auto bit = 1U << pipe;
                if (wasBlocked) {
                    f.revoke(false);
                    // Repair the data for the next complete proof; do not
                    // silently publish a fresh authorization outside Setup.
                    f.bar.words[(0x800000 + (Fixture::GPU >> 9)) / 8] ^= 4096;
                }
                const bool poolFailure = mode == 2, nested = mode >= 3;
                const bool valid = mode == 0 || mode == 3;
                put(&f.fb, 0x420C, uint32_t(poolFailure ? 0 : 1));
                if (poolFailure) {
                    if (!wasBlocked) {
                        f.revoke(false);
                        f.bar.words[(0x800000 + (Fixture::GPU >> 9)) / 8] ^= 4096;
                    }
                    installPool(f);
                    TEST_REQUIRE(display13FBInspectMemory(&f.fb, false, pipe, !wasBlocked).status == Display13FBMemory::Status::Complete);
                    TEST_REQUIRE(!display13FBPower.pipe[pipe].publishedScanout);
                } else if (nested) installPool(f);
                IOWorkLoop gate;
                display13FBPower.workLoop = &gate;
                put(&f.controller, 0xE00, &gate);
                f.xe.adlnWorkLoopInGate = reinterpret_cast<uintptr_t>(nativeInGate);
                f.xe.adlnWorkLoopTryClose = reinterpret_cast<uintptr_t>(nativeTryGate);
                f.xe.adlnWorkLoopOpen = reinterpret_cast<uintptr_t>(nativeOpenGate);
                f.mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
                struct Callback {
                    InitialVBLFixture *fixture;
                    unsigned mode;
                    bool heldAtEntry {}, heldAfterAllocate {}, armedDuringCallback {};
                } callback {&f, mode};
                nativeSetupContext = &callback;
                nativeSetupCalls = 0;
                nativeSetupAction = [](void *opaque) {
                    auto &cb = *static_cast<Callback *>(opaque);
                    auto &model = *cb.fixture;
                    const auto selected = 1U << model.pipe;
                    TEST_REQUIRE(display13FBPower.pipe[model.pipe].setupThread == reinterpret_cast<uintptr_t>(current_thread()));
                    cb.heldAtEntry = display13FBUnprovenNativePipes(&model.controller, 7) & selected;
                    if (cb.mode >= 3) {
                        // Model the donor's stolen-slot return boundary, then
                        // execute the complete routed allocation producer.
                        put(&model.fb, 0x4288, uint8_t(0xFF));
                        put(&model.controller, 0xDF0, uint32_t(0));
                        put(&model.controller, 0xDF4, uint8_t(0));
                        nativeAllocatedSurface = reinterpret_cast<uintptr_t>(model.surface);
                        TEST_REQUIRE(XE::wrapAlderLakeNScanoutAllocate(&model.fb));
                    } else if (cb.mode == 2) installPool(model);
                    cb.heldAfterAllocate = display13FBUnprovenNativePipes(&model.controller, 7) & selected;
                    put(&model.fb, 0x4330, uint32_t(cb.mode == 2 ? 4096 : Fixture::GPU +
                        ((cb.mode == 1 || cb.mode == 4) ? 4096 : 0)));
                    model.vbl(true, true, &model.peerPath, &model.peerFB);
                    cb.armedDuringCallback = display13FBIRQ.state.active & selected;
                };
                f.xe.orgAlderLakeNScanoutSetup = nativeSetupScanout;
                XE::wrapAlderLakeNScanoutSetup(&f.fb);
                TEST_REQUIRE(nativeSetupCalls == 1 && !f.nativeMutex.depth && !f.ownerLock.held);
                TEST_REQUIRE(!display13FBPower.pipe[pipe].setupThread && !display13FBPower.pipe[pipe].scanoutSetupOwner);
                TEST_REQUIRE(lastSetupRecord[17] == uint64_t(valid ? Display13FBMemory::Status::Complete : Display13FBMemory::Status::ApertureRange));
                const bool retained = valid ? !display13FBPower.nativeScanoutBlocked :
                    bool(display13FBPower.nativeScanoutBlocked & bit);
                if (!callback.heldAtEntry || !callback.heldAfterAllocate || callback.armedDuringCallback || !retained) {
                    ++failures;
                    std::fprintf(stderr, "Full Setup interval: pipe=%u priorBlocked=%u mode=%u entryHeld=%u nestedHeld=%u armedInside=%u finalBlocked=0x%x finalStatus=%llu\n",
                        pipe, unsigned(wasBlocked), mode, unsigned(callback.heldAtEntry), unsigned(callback.heldAfterAllocate),
                        unsigned(callback.armedDuringCallback), display13FBPower.nativeScanoutBlocked,
                        static_cast<unsigned long long>(lastSetupRecord[17]));
                }
                if (valid) {
                    f.vbl(true, true);
                    TEST_REQUIRE(irq.status == Status::Complete && (irq.state.active & bit) && !irq.state.faulted);
                } else {
                    TEST_REQUIRE(display13FBPower.memoryFaulted);
                    if (poolFailure) {
                        // Later native activation cannot let a peer grant the
                        // rejected pool merely because surface/pub are zero.
                        f.mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
                        f.vbl(true, true, &f.peerPath, &f.peerFB);
                        if (irq.state.active & bit) {
                            ++failures;
                            std::fprintf(stderr, "Failed pool setup rearmed: pipe=%u priorBlocked=%u block=0x%x\n",
                                pipe, unsigned(wasBlocked), display13FBPower.nativeScanoutBlocked);
                        }
                    }
                }
                ++cases;
            }
    TEST_REQUIRE(cases == 30);
    if (!failures) std::puts("PASS complete Setup: 30 initial/retry native, pool-failure and nested allocation intervals stay withheld until final base proof");
    return failures == 0;
}

struct PublicationRace {
    InitialVBLFixture *fixture;
    std::mutex mutex;
    std::condition_variable changed;
    bool reachedArm {}, producerWaiting {}, producerDone {};
    std::atomic<bool> armedAfterWithdrawal {false};
    Display13FBMemory::Status proofStatus {Display13FBMemory::Status::Complete};
    explicit PublicationRace(InitialVBLFixture *value) : fixture(value) {}
};
static PublicationRace *publicationRace;
static thread_local bool publicationProducer;

static bool testPublicationExclusion() {
    using namespace Display13FBIRQ;
    unsigned failures = 0;
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (const bool getLock : {false, true}) {
            InitialVBLFixture f(pipe, true, true);
            f.mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
            f.bar.words[(0x800000 + (Fixture::GPU >> 9)) / 8] ^= 4096;
            PublicationRace race {&f};
            publicationRace = &race;
            irqLockAttempt = [] {
                if (!publicationProducer) return;
                auto &r = *publicationRace;
                std::lock_guard<std::mutex> lock(r.mutex);
                r.producerWaiting = true;
                r.changed.notify_all();
            };
            irqReadHook = [](uint32_t reg) {
                auto &r = *publicationRace;
                if (reg != PipeIIR(r.fixture->pipe) + 4) return;
                std::unique_lock<std::mutex> lock(r.mutex);
                if (r.reachedArm) return;
                // The real extension already captured its proof mask and
                // holds IRQ here, immediately before preparing the arm writes.
                r.reachedArm = true;
                r.changed.notify_all();
                TEST_REQUIRE(r.changed.wait_for(lock, std::chrono::seconds(10), [&] {
                    return r.producerWaiting || r.producerDone;
                }));
            };
            irqWriteHook = [](uint32_t reg, uint32_t value) {
                auto &r = *publicationRace;
                if (reg == PipeIIR(r.fixture->pipe) + 4 && (value & 1)) {
                    const auto bit = 1U << r.fixture->pipe;
                    const auto blocked = __atomic_load_n(&display13FBPower.nativeScanoutBlocked, __ATOMIC_ACQUIRE);
                    if ((blocked & bit) ||
                        !__atomic_load_n(&display13FBPower.pipe[r.fixture->pipe].publishedScanout, __ATOMIC_ACQUIRE))
                        r.armedAfterWithdrawal = true;
                }
            };
            std::thread producer([&] {
                publicationProducer = true;
                {
                    std::unique_lock<std::mutex> lock(race.mutex);
                    TEST_REQUIRE(race.changed.wait_for(lock, std::chrono::seconds(10), [&] { return race.reachedArm; }));
                }
                IOLockLock(&f.ownerLock);
                race.proofStatus = display13FBInspectMemory(&f.fb, false, pipe).status;
                IOLockUnlock(&f.ownerLock);
                {
                    std::lock_guard<std::mutex> lock(race.mutex);
                    race.producerDone = true;
                    race.changed.notify_all();
                }
                publicationProducer = false;
            });
            std::thread consumer([&] {
                const auto saved = getLock ? 0 : IOSimpleLockLockDisableInterrupt(display13FBIRQ.lock);
                XE::wrapDisplay13FBConfigureVBL(&f.controller, &f.peerFB, &f.peerPath, true, getLock);
                if (!getLock) IOSimpleLockUnlockEnableInterrupt(display13FBIRQ.lock, saved);
            });
            producer.join();
            consumer.join();
            irqReadHook = nullptr;
            irqWriteHook = nullptr;
            irqLockAttempt = nullptr;
            publicationRace = nullptr;
            TEST_REQUIRE(race.proofStatus != Display13FBMemory::Status::Complete && race.producerDone);
            TEST_REQUIRE(!display13FBPower.pipe[pipe].publishedScanout && (display13FBPower.nativeScanoutBlocked & (1U << pipe)));
            if (race.armedAfterWithdrawal) {
                ++failures;
                std::fprintf(stderr, "Publication race: pipe=%u getLock=%u withdrew while peer IRQ held lock; later arm write used the earlier mask\n",
                    pipe, unsigned(getLock));
            }
            TEST_REQUIRE(!race.armedAfterWithdrawal);
            // If IRQ won the lock, its arm happened before withdrawal. The
            // next real target request must still retire only its VBL safely.
            f.vbl(true, true);
            TEST_REQUIRE(display13FBIRQ.status == Status::Unavailable && !display13FBIRQ.state.faulted);
            TEST_REQUIRE(!(f.mmio.r[PipeIIR(pipe) + 4] & 1) && (f.mmio.r[PipeIIR(f.peer) + 4] & 1));
        }
    if (!failures) std::puts("PASS publication exclusion: 6 real inspector/peer-arm interleavings serialize withdrawal with IRQ writes in both native lock modes");
    return failures == 0;
}

static void testInitialVBLRevocation() {
    using namespace Display13FBIRQ;
    for (const bool initiallyPowered : {false, true})
        for (unsigned pipe = 0; pipe < 3; ++pipe)
            for (const bool enabled : {false, true})
                for (const bool getLock : {false, true})
                    for (const bool shared : {false, true}) {
                        InitialVBLFixture f(pipe, shared, initiallyPowered);
                        auto &irq = display13FBIRQ;
                        // Native activation supplies power/PIPECONF before its
                        // VBL request. Neither operation arms an IRQ bank.
                        f.mmio.wells |= 1U << (10 + 2 * pipe);
                        f.mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
                        f.revoke(true);
                        const auto active = irq.state.active, configured = irq.state.configured;
                        const auto selectedIIR = PipeIIR(pipe), peerIIR = PipeIIR(f.peer);
                        constexpr uint32_t pending = 1U | 8U | (1U << 13);
                        f.mmio.r[selectedIIR] = f.mmio.r[peerIIR] = pending;
                        f.mmio.r[DSBInterrupt(pipe, 0)] = f.mmio.r[DSBInterrupt(f.peer, 0)] = 1;
                        f.mmio.r[Master] = Enable | (1U << (16 + f.peer));
                        const auto registers = f.mmio.r;
                        f.mmio.writes.clear();
                        f.vbl(enabled, getLock);
                        if (irq.state.faulted || !irq.state.enabled)
                            std::fprintf(stderr, "Initial VBL: pipe=%u poweredInitially=%u enable=%u active=0x%x configured=0x%x admitted=0x%x faulted=%u master=0x%08x\n",
                                pipe, unsigned(initiallyPowered), unsigned(enabled), active, configured, irq.admittedPipes,
                                unsigned(irq.state.faulted), f.mmio.r[Master]);
                        TEST_REQUIRE(!irq.state.faulted && irq.state.enabled && irq.status == Status::Unavailable);
                        TEST_REQUIRE(irq.state.active == active && irq.state.configured == configured);
                        TEST_REQUIRE(f.mmio.writes.empty() && f.mmio.r == registers);
                        TEST_REQUIRE(!irq.blockedPipes && !irq.rearmPending && !irq.powerLost);
                        // A valid peer callback must still change its own VBL
                        // mask. Its global extension must leave the rejected
                        // candidate unarmed, including repeated EnableIRQ.
                        f.vbl(false, getLock, &f.peerPath, &f.peerFB);
                        TEST_REQUIRE(irq.status == Status::Complete && !(f.mmio.r[peerIIR + 4] & 1));
                        f.vbl(true, getLock, &f.peerPath, &f.peerFB);
                        TEST_REQUIRE(irq.status == Status::Complete && (f.mmio.r[peerIIR + 4] & 1));
                        if (irq.state.active & (1U << pipe))
                            std::fprintf(stderr, "Peer VBL armed rejected target: target=%u active=0x%x pub=%llu IER=0x%x\n",
                                pipe, irq.state.active, static_cast<unsigned long long>(display13FBPower.pipe[pipe].publishedScanout), f.mmio.r[selectedIIR + 4]);
                        TEST_REQUIRE(!(irq.state.active & (1U << pipe)) && !(f.mmio.r[selectedIIR + 4] & 1));
                        TEST_REQUIRE(irq.state.active == active && irq.state.configured == configured);
                        TEST_REQUIRE(f.mmio.r[peerIIR] == (pending & ~1U) && f.mmio.r[DSBInterrupt(f.peer, 0)] == 1);
                        f.mmio.writes.clear();
                        TEST_REQUIRE(XE::wrapDisplay13FBEnableIRQ(&f.controller) == kIOReturnSuccess);
                        TEST_REQUIRE(irq.state.active == active && irq.state.configured == configured && f.mmio.writes.empty());
                        // vblank() legitimately ACKed the peer's old VBL. A
                        // subsequent real edge, plus its retained flip/DSB,
                        // must reach the production native dispatch consumer.
                        f.mmio.r[peerIIR] |= 1;
                        TEST_REQUIRE(XE::wrapDisplay13FBProcessIRQ(&f.controller));
                        TEST_REQUIRE(nativeIRQCalls == 1 && delivered.pipe == nativePipe(pending, f.peer));
                        TEST_REQUIRE(f.mmio.r[selectedIIR] == pending && f.mmio.r[DSBInterrupt(pipe, 0)] == 1);
                        TEST_REQUIRE(!irq.handlers && !irq.scopes.total && !irqLocked);
                    }
    std::puts("PASS initial VBL: 48 real allocation/path/backing admissions -> setup rejection -> local refusal -> peer disable/enable and repeated EnableIRQ without target rearm -> peer delivery");
}

static void testParkedVBLRevocation() {
    using namespace Display13FBIRQ;
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (const bool enabled : {false, true})
            for (const bool getLock : {false, true})
                for (const bool shared : {false, true}) {
                    InitialVBLFixture f(pipe, shared, true);
                    f.activateWithProof(getLock);
                    f.park();
                    f.mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
                    f.revoke(true);
                    auto &irq = display13FBIRQ;
                    const auto active = irq.state.active, configured = irq.state.configured;
                    constexpr uint32_t pending = 1U | 8U | (1U << 13);
                    f.mmio.r[PipeIIR(pipe)] = f.mmio.r[PipeIIR(f.peer)] = pending;
                    f.mmio.r[DSBInterrupt(pipe, 0)] = f.mmio.r[DSBInterrupt(f.peer, 0)] = 1;
                    f.mmio.r[Master] = Enable | (1U << (16 + f.peer));
                    const auto registers = f.mmio.r;
                    f.mmio.writes.clear();
                    f.vbl(enabled, getLock);
                    TEST_REQUIRE(!irq.state.faulted && irq.state.enabled && irq.status == Status::Unavailable);
                    TEST_REQUIRE(irq.state.active == active && irq.state.configured == configured);
                    TEST_REQUIRE(f.mmio.writes.empty() && f.mmio.r == registers);
                    TEST_REQUIRE(XE::wrapDisplay13FBProcessIRQ(&f.controller));
                    TEST_REQUIRE(nativeIRQCalls == 1 && delivered.pipe == nativePipe(pending, f.peer));
                    TEST_REQUIRE(f.mmio.r[PipeIIR(pipe)] == pending && f.mmio.r[DSBInterrupt(pipe, 0)] == 1);
                    TEST_REQUIRE(!irq.handlers && !irq.scopes.total && !irqLocked);
                }
    std::puts("PASS parked VBL: 24 real allocation/activation -> parkStoppedPipe -> setup rejection -> peer deliveries without rearming");
}

static void testInitialVBLAdmission() {
    using namespace Display13FBIRQ;
    for (const bool initiallyPowered : {false, true})
        for (unsigned pipe = 0; pipe < 3; ++pipe)
            for (const bool getLock : {false, true})
                for (const bool shared : {false, true}) {
                    InitialVBLFixture f(pipe, shared, initiallyPowered);
                    const auto peerIIR = PipeIIR(f.peer);
                    const auto peerIER = f.mmio.r[peerIIR + 4], peerIMR = f.mmio.r[peerIIR - 4];
                    constexpr uint32_t pending = 1U | 8U | (1U << 13);
                    f.mmio.r[peerIIR] = pending;
                    f.mmio.r[DSBInterrupt(f.peer, 0)] = 1;
                    f.mmio.writes.clear();
                    f.activateWithProof(getLock);
                    TEST_REQUIRE(f.mmio.r[peerIIR + 4] == peerIER && f.mmio.r[peerIIR - 4] == peerIMR);
                    TEST_REQUIRE(f.mmio.r[peerIIR] == pending && f.mmio.r[DSBInterrupt(f.peer, 0)] == 1);
                    for (const auto reg : f.mmio.writes)
                        TEST_REQUIRE(reg != Master && reg != GfxMaster && reg != peerIIR && reg != peerIIR + 4 && reg != peerIIR - 4);
                    f.mmio.r[Master] = Enable | (1U << (16 + f.peer));
                    TEST_REQUIRE(XE::wrapDisplay13FBProcessIRQ(&f.controller));
                    TEST_REQUIRE(nativeIRQCalls == 1 && delivered.pipe == nativePipe(pending, f.peer));
                }
    std::puts("PASS initial admission: 24 real allocation and matching final proofs reach extendActivePipes/VBL with peer preservation");
}

static void testUnarmedVBLBoundaries() {
    using namespace Display13FBIRQ;
    for (const bool initiallyPowered : {false, true})
        for (unsigned failure = 0; failure < 9; ++failure)
            for (const bool enabled : {false, true})
                for (const bool getLock : {false, true}) {
                    InitialVBLFixture f(0, true, initiallyPowered);
                    auto &irq = display13FBIRQ;
                    f.revoke(true);
                    f.mmio.wells |= 1U << 10;
                    const auto iir = PipeIIR(0);
                    Status expected = Status::Unavailable;
                    switch (failure) {
                        case 0: f.mmio.wells &= ~(1U << 10); break;
                        case 1: f.mmio.r[iir + 4] = 2; break; // Foreign source stays fully masked.
                        case 2: f.mmio.r[iir + 4] = 1; f.mmio.r[iir - 4] &= ~1U; expected = Status::Topology; break;
                        case 3: f.mmio.r[iir + 4] = 2; f.mmio.r[iir - 4] &= ~2U; expected = Status::ForeignIRQ; break;
                        case 4: f.mmio.r[iir + 4] = UINT32_MAX; expected = Status::Readback; break;
                        case 5: f.mmio.wells = UINT32_MAX; expected = Status::Readback; break;
                        case 6: {
                            const auto saved = IOSimpleLockLockDisableInterrupt(irq.lock);
                            Display13FBIRQIO io {irq.base};
                            TEST_REQUIRE(fail(io, irq.state, Status::ForeignIRQ, iir, 2) == Status::ForeignIRQ);
                            IOSimpleLockUnlockEnableInterrupt(irq.lock, saved);
                            expected = Status::Faulted;
                            break;
                        }
                        case 7: irq.quiescing = true; expected = Status::Power; break;
                        case 8: irq.blockedPipes = 1; expected = Status::Power; break;
                    }
                    const auto registers = f.mmio.r;
                    f.mmio.reads.clear();
                    f.mmio.writes.clear();
                    f.vbl(enabled, getLock);
                    TEST_REQUIRE(irq.status == expected);
                    if (failure >= 2 && failure <= 5) {
                        TEST_REQUIRE(irq.state.faulted && irq.state.firstFailure == expected && !irq.state.enabled);
                        TEST_REQUIRE(f.mmio.writes == std::vector<uint32_t> {Master});
                    } else {
                        TEST_REQUIRE(f.mmio.writes.empty() && f.mmio.r == registers);
                        if (failure == 6)
                            TEST_REQUIRE(irq.state.faulted && irq.state.firstFailure == Status::ForeignIRQ && irq.state.failureRegister == iir);
                        else TEST_REQUIRE(!irq.state.faulted && irq.state.enabled);
                    }
                    if (failure == 0 || failure == 5)
                        for (const auto reg : f.mmio.reads)
                            TEST_REQUIRE(reg != iir - 4 && reg != iir + 4 && reg != iir && reg != DSBInterrupt(0, 0));
                    TEST_REQUIRE(!irq.state.vblanks[0] && !irq.state.flips[0]);
                    TEST_REQUIRE(!irqLocked);
                }
    std::puts("PASS unarmed VBL boundaries: 72 power-off, masked/active/foreign source, readback, sticky fault, quiesce and blocked-pipe cases");
}

static void testGlobalRearmRecovery() {
    using namespace Display13FBIRQ;
    unsigned cases = 0;
    for (const bool initiallyPowered : {false, true})
        for (const bool shared : {false, true})
            for (unsigned mode = 0; mode < 4; ++mode)
                for (unsigned lockCase = 0; lockCase < (mode >= 2 ? 2U : 1U); ++lockCase) {
                    InitialVBLFixture f(0, shared, initiallyPowered);
                    auto &irq = display13FBIRQ;
                    f.mmio.wells |= 1U << 10;
                    f.mmio.r[0x70008] = 0xC0000000;
                    f.revoke(true);
                    TEST_REQUIRE(XE::wrapDisplay13FBDisableIRQ(&f.controller) == kIOReturnSuccess);
                    // The target was admitted but never armed. Its physically
                    // masked bank does not prevent recovery of the running
                    // peer. Existing active-bank refusal remains tested by
                    // the direct IRQ fixture and the target VBL negatives.
                    irq.powerLost = mode == 1 || mode == 2;
                    irq.rearmPending = mode != 0;
                    constexpr uint32_t pending = 1U | 8U | (1U << 13);
                    f.mmio.r[PipeIIR(f.peer)] = pending;
                    // Raise pending status without erasing the existing DSB
                    // enable bits: ordinary rearm must retain that live bank.
                    f.mmio.r[DSBInterrupt(f.peer, 0)] |= 1;
                    const auto peerDSB = f.mmio.r[DSBInterrupt(f.peer, 0)];
                    const auto peerBit = 1U << f.peer;
                    const auto targetMask = f.mmio.r[PipeIIR(f.pipe) - 4];
                    const auto targetEnable = f.mmio.r[PipeIIR(f.pipe) + 4];
                    const auto peerMask = f.mmio.r[PipeIIR(f.peer) - 4];
                    const auto peerEnable = f.mmio.r[PipeIIR(f.peer) + 4];
                    if (irq.powerLost) {
                        // Model lost owned IRQ enables, preserving cached armed
                        // ownership and pending IIR/DSB status. Ordinary rearm
                        // keeps the original programmed bank as its control.
                        f.mmio.r[PipeIIR(f.peer) + 4] &= ~PipeOwned;
                        f.mmio.r[PipeIIR(f.peer) - 4] |= PipeOwned;
                        for (unsigned d = 0; d < 3; ++d)
                            f.mmio.r[DSBInterrupt(f.peer, d)] &= ~0xF0000U;
                        TEST_REQUIRE((irq.state.active & peerBit) &&
                            !(f.mmio.r[PipeIIR(f.peer) + 4] & ~f.mmio.r[PipeIIR(f.peer) - 4] & PipeOwned));
                    }
                    const auto registers = f.mmio.r;
                    f.mmio.writes.clear();
                    if (mode < 2) {
                        const auto result = XE::wrapDisplay13FBEnableIRQ(&f.controller);
                        if (result != kIOReturnSuccess)
                            std::fprintf(stderr, "Global rearm recovery: mode=%u initiallyPowered=%u shared=%u status=%u active=%x configured=%x\n",
                                mode, unsigned(initiallyPowered), unsigned(shared), unsigned(irq.status), irq.state.active, irq.state.configured);
                        TEST_REQUIRE(result == kIOReturnSuccess);
                    } else f.vbl(true, lockCase, &f.peerPath, &f.peerFB);
                    TEST_REQUIRE(irq.status == Status::Complete && !irq.state.faulted && irq.state.enabled);
                    TEST_REQUIRE(irq.state.active == peerBit && (irq.state.configured & peerBit));
                    TEST_REQUIRE(!irq.powerLost && !irq.rearmPending);
                    TEST_REQUIRE(f.mmio.r[PipeIIR(f.pipe) - 4] == targetMask && f.mmio.r[PipeIIR(f.pipe) + 4] == targetEnable);
                    TEST_REQUIRE(f.mmio.r[PipeIIR(f.peer) - 4] == peerMask && f.mmio.r[PipeIIR(f.peer) + 4] == peerEnable);
                    for (unsigned d = 0; d < 3; ++d)
                        TEST_REQUIRE((f.mmio.r[DSBInterrupt(f.peer, d)] & 0xF0000U) == 0xF0000U);
                    const auto remainingPending = mode < 2 ? pending : pending & ~1U;
                    TEST_REQUIRE(f.mmio.r[PipeIIR(f.peer)] == remainingPending && f.mmio.r[DSBInterrupt(f.peer, 0)] == peerDSB);
                    for (const auto reg : f.mmio.writes) {
                        TEST_REQUIRE(reg != PipeIIR(f.pipe) - 4 && reg != PipeIIR(f.pipe) + 4 && reg != PipeIIR(f.pipe));
                        TEST_REQUIRE((mode >= 2 || reg != PipeIIR(f.peer)) && reg != 0xC4008 && reg != HPDBank);
                    }
                    for (unsigned d = 0; d < 3; ++d)
                        TEST_REQUIRE(f.mmio.r[DSBInterrupt(f.pipe, d)] == registers.at(DSBInterrupt(f.pipe, d)));
                    f.mmio.r[Master] = Enable | (1U << (16 + f.peer));
                    TEST_REQUIRE(XE::wrapDisplay13FBProcessIRQ(&f.controller));
                    TEST_REQUIRE(nativeIRQCalls == 1 && delivered.pipe == nativePipe(remainingPending, f.peer));
                    TEST_REQUIRE(!irq.blockedPipes && !irq.handlers && !irq.scopes.total && !irqLocked);
                    ++cases;
                }
    TEST_REQUIRE(cases == 24);
    std::puts("PASS global rearm recovery: 24 fresh/power-loss EnableIRQ and peer power-loss/pending VBL cases retain the masked target and deliver peer events");
}

struct RetainedThirdPipe {
    OSObject fb {"Framebuffer", 0x4B90}, path {"DisplayPath", 0x3730};
    OSObject plane {"PrimaryPlane", 0x1C8}, port {"PhysicalPort", 0x580};
    IORecursiveLock nativeMutex;
    uint8_t surface[64] {};
    unsigned pipe;
    explicit RetainedThirdPipe(InitialVBLFixture &f) : pipe((f.pipe + 2) % 3) {
        using namespace Display13FBIRQ;
        constexpr uint64_t gpu = Fixture::GPU + 3 * Fixture::Bytes;
        std::memcpy(surface, f.surface, sizeof(surface));
        put(surface, 0x20, gpu);
        for (unsigned i = 0; i < Fixture::Bytes / 4096; ++i)
            f.bar.words[(0x800000 + (gpu >> 9)) / 8 + i] = (f.descriptor.base + i * 4096) | 0x99;
        put(&f.controller, 0xD5C, uint32_t(3));
        put(&f.controller, 0xD70, &fb);
        put(&fb, 0x1D0, &f.controller);
        put(&fb, 0x1DC, uint32_t(2));
        put(&fb, 0x4288, uint8_t(0xFF));
        put(&fb, 0x4330, uint32_t(gpu));
        put(&fb, 0x4220, &nativeMutex);
        put(&fb, 0x4A40, &f.access);
        put(&fb, 0x4A00, uint32_t(1));
        put(&fb, 0x4A08, &path);
        put(&path, 0x32B0, &fb);
        put(&path, 0x3640, uint32_t(pipe));
        put(&path, 0x32C8, &plane);
        put(&path, 0x3648, &port);
        put(&port, 0x120, uint32_t(1));
        put(&port, 0x548, static_cast<void *>(f.xe.adlnPlatform + 0x20 + 24));
        put(&f.controller, 0xF58 + 8 * 5 * pipe, &plane);
        put(&plane, 0x68, &fb);
        put(&plane, 0x70, &path);
        put(&plane, 0x90, &f.access);
        put(&plane, 0x78, uint32_t(pipe));
        put(&plane, 0x7C, uint32_t(5 * pipe));
        put(&plane, 0x98, uint32_t(0x70180 + 0x1000 * pipe));
        put(&plane, 0xA0, uint32_t(0x7027C + 0x1000 * pipe));
        put(&plane, 0xA4, uint32_t(0x7017C + 0x1000 * pipe));
        TEST_REQUIRE(adlnInspectPathBinding(&fb, &path, f.xe.adlnPlatform, f.xe.adlnOutputWiring).status == TGLFBBinding::Status::Complete);
        const auto active = display13FBIRQ.state.active;
        nativeAllocatedSurface = reinterpret_cast<uintptr_t>(surface);
        TEST_REQUIRE(XE::wrapAlderLakeNScanoutAllocate(&fb));
        const auto &p = display13FBPower.pipe[pipe];
        TEST_REQUIRE(p.memoryFramebuffer == &fb && p.publishedScanout == reinterpret_cast<uintptr_t>(surface));
        TEST_REQUIRE(p.scanoutIRQValid && p.scanoutIRQFramebuffer == reinterpret_cast<uintptr_t>(&fb));
        TEST_REQUIRE(p.scanoutIRQRecord == reinterpret_cast<uintptr_t>(surface) && p.scanoutIRQBase == gpu && p.scanoutIRQSlot == 0xFF);
        TEST_REQUIRE(display13FBIRQ.admittedPipes == 7 && display13FBIRQ.state.active == active);
        f.mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
        f.vbl(true, true, &path, &fb);
        TEST_REQUIRE(display13FBIRQ.status == Status::Complete && (display13FBIRQ.state.active & (1U << pipe)));
        TEST_REQUIRE(!nativeMutex.depth && !f.ownerLock.held && fb.retains == 1);
    }
};

static bool testDeferredPeerRetention() {
    using namespace Display13FBIRQ;
    unsigned cases = 0, failures = 0;
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (const bool getLock : {false, true})
            for (const bool shared : {false, true})
                for (const bool thirdVBL : {false, true})
                    for (const bool withheld : {false, true}) {
                        InitialVBLFixture f(pipe, shared, true);
                        RetainedThirdPipe third(f);
                        if (!thirdVBL) f.vbl(false, getLock, &third.path, &third.fb);
                        if (withheld) f.revoke(false);
                        auto &irq = display13FBIRQ;
                        const auto armed = (1U << f.peer) | (1U << third.pipe);
                        TEST_REQUIRE(irq.state.active == armed && !irq.powerLost && !irq.rearmPending);
                        TEST_REQUIRE(XE::wrapDisplay13FBDisableIRQ(&f.controller) == kIOReturnSuccess);
                        for (unsigned p = 0; p < 3; ++p) f.mmio.r[0x70008 + 0x1000 * p] = 0;
                        // The complete EnableIRQ path publishes rearmPending
                        // when no transcoder is running. No power-loss flag or
                        // armed bookkeeping is assigned by this fixture.
                        TEST_REQUIRE(XE::wrapDisplay13FBEnableIRQ(&f.controller) == kIOReturnNotReady);
                        TEST_REQUIRE(irq.rearmPending && !irq.powerLost && !irq.state.enabled && !irq.state.faulted);
                        TEST_REQUIRE(irq.state.active == armed);
                        f.mmio.r[0x70008 + 0x1000 * f.peer] = 0xC0000000;
                        constexpr uint32_t peerPending = 1U | 8U | (1U << 13), thirdPending = 8U | (1U << 13);
                        f.mmio.r[PipeIIR(f.peer)] = peerPending;
                        f.mmio.r[PipeIIR(third.pipe)] = thirdPending;
                        f.mmio.r[PipeIIR(f.pipe)] = 8;
                        f.mmio.r[DSBInterrupt(f.peer, 0)] |= 1;
                        f.mmio.r[DSBInterrupt(third.pipe, 0)] |= 1;
                        const PipeIRQObservation stopped(f, third.pipe), target(f, f.pipe);
                        const auto peerIER = f.mmio.r[PipeIIR(f.peer) + 4], peerIMR = f.mmio.r[PipeIIR(f.peer) - 4];
                        const auto peerDSB = f.mmio.r[DSBInterrupt(f.peer, 0)];
                        const auto configured = irq.state.configured;
                        f.mmio.writes.clear();
                        f.vbl(true, getLock, &f.peerPath, &f.peerFB);
                        ++cases;
                        if (irq.status != Status::Complete || !irq.state.enabled || irq.state.faulted || irq.state.active != armed || irq.rearmPending) {
                            ++failures;
                            std::fprintf(stderr, "Deferred peer retention: target=%u getLock=%u shared=%u thirdVBL=%u withheld=%u status=%u activeBefore=%x activeAfter=%x enabled=%u pending=%u powerLost=%u master=%08x\n",
                                pipe, unsigned(getLock), unsigned(shared), unsigned(thirdVBL), unsigned(withheld), unsigned(irq.status), armed,
                                irq.state.active, unsigned(irq.state.enabled), unsigned(irq.rearmPending), unsigned(irq.powerLost), f.mmio.r[Master]);
                            continue;
                        }
                        TEST_REQUIRE(!irq.powerLost && irq.state.configured == configured);
                        TEST_REQUIRE(f.mmio.r[0x70008 + 0x1000 * third.pipe] == 0);
                        stopped.unchanged(f);
                        target.unchanged(f);
                        TEST_REQUIRE(f.mmio.r[PipeIIR(f.peer) + 4] == peerIER && f.mmio.r[PipeIIR(f.peer) - 4] == peerIMR);
                        TEST_REQUIRE(f.mmio.r[PipeIIR(f.peer)] == (peerPending & ~1U) && f.mmio.r[DSBInterrupt(f.peer, 0)] == peerDSB);
                        for (const auto reg : f.mmio.writes) {
                            TEST_REQUIRE(reg != PipeIIR(third.pipe) && reg != PipeIIR(third.pipe) + 4 && reg != PipeIIR(third.pipe) - 4);
                            TEST_REQUIRE(reg != PipeIIR(f.pipe) && reg != PipeIIR(f.pipe) + 4 && reg != PipeIIR(f.pipe) - 4);
                            TEST_REQUIRE(reg != 0xC4008 && reg != HPDBank);
                            for (unsigned d = 0; d < 3; ++d) TEST_REQUIRE(reg != DSBInterrupt(third.pipe, d));
                        }
                        f.mmio.r[Master] = Enable | (1U << (16 + f.peer)) | (1U << (16 + third.pipe));
                        TEST_REQUIRE(XE::wrapDisplay13FBProcessIRQ(&f.controller));
                        TEST_REQUIRE(nativeIRQCalls == 1 && delivered.pipe ==
                            (nativePipe(peerPending & ~1U, f.peer) | nativePipe(thirdPending, third.pipe)));
                        TEST_REQUIRE(f.mmio.r[PipeIIR(f.pipe)] == 8 && !(f.mmio.r[PipeIIR(f.pipe) + 4] & 1));
                        TEST_REQUIRE(!irq.blockedPipes && !irq.handlers && !irq.scopes.total && !irqLocked);
                    }
    TEST_REQUIRE(cases == 48);
    if (!failures) std::puts("PASS deferred peer retention: 48 real three-framebuffer admissions and pending rearms, with/without withheld backing, preserve the stopped armed bank and native completion delivery");
    return failures == 0;
}

static void testDSIFirstResume() {
    using namespace Display13FBIRQ;
    unsigned cases = 0;
    for (unsigned pipe : {1U, 2U})
        for (const bool getLock : {false, true})
            for (const bool shared : {false, true})
                for (const bool cold : {true, false})
                    for (const bool pendingRetry : {false, true}) {
                        InitialVBLFixture f(pipe, shared, true, true);
                        auto &irq = display13FBIRQ;
                        TEST_REQUIRE(f.peer == 0 && irq.state.transcoders.dsi0Pipe == 0);
                        TEST_REQUIRE(irq.state.active == 1 && !f.mmio.r[0x70008]);
                        // The real stop IRQ path captures and restores the
                        // enabled owner while parking A. Warm resume retains it.
                        TEST_REQUIRE(stopRetainedDSIIRQForTest(&f.controller));
                        TEST_REQUIRE(!(irq.state.active & 1) && irq.state.enabled && (f.mmio.r[Master] & Enable));
                        if (cold) {
                            TEST_REQUIRE(XE::wrapDisplay13FBDisableIRQ(&f.controller) == kIOReturnSuccess);
                            TEST_REQUIRE(XE::wrapDisplay13FBEnableIRQ(&f.controller) == kIOReturnNotReady);
                            TEST_REQUIRE(irq.rearmPending && !irq.state.enabled && !irq.state.faulted);
                            irq.powerLost = true; // Modeled physical power-restore boundary.
                            f.mmio.r[GfxMaster] &= ~Enable;
                            for (unsigned p = 0; p < 3; ++p) {
                                f.mmio.r[PipeIIR(p) + 4] &= ~PipeOwned;
                                f.mmio.r[PipeIIR(p) - 4] |= PipeOwned;
                                for (unsigned d = 0; d < 3; ++d)
                                    f.mmio.r[DSBInterrupt(p, d)] &= ~0xF0000U;
                            }
                        }
                        const auto resumed = resumeDSIIRQForTest(&f.controller, cold ? 5 : 0);
                        TEST_REQUIRE(resumed.admitted && resumed.status == Status::Complete);
                        TEST_REQUIRE(irq.state.active == 1 && irq.state.enabled && !irq.state.faulted);
                        const bool flagsCleared = !irq.powerLost && !irq.rearmPending;
                        if (pendingRetry) {
                            const auto retryLock = IOSimpleLockLockDisableInterrupt(irq.lock);
                            irq.rearmPending = true; // Exercise the live-owner retry boundary too.
                            IOSimpleLockUnlockEnableInterrupt(irq.lock, retryLock);
                        }
                        constexpr uint32_t pending = 1U | 8U | (1U << 13);
                        f.mmio.r[PipeIIR(0)] = pending;
                        f.mmio.r[DSBInterrupt(0, 0)] |= 1;
                        const PipeIRQObservation first(f, 0);
                        f.mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
                        uint64_t record[20] {};
                        TEST_REQUIRE(setupFinalOutcome(&f.fb, pipe, true, record).status == Display13FBMemory::Status::Complete);
                        f.mmio.writes.clear();
                        f.vbl(true, getLock);
                        if (!(irq.state.enabled && !irq.state.faulted && (f.mmio.r[Master] & Enable)))
                            std::fprintf(stderr, "DSI VBL ownership: cold=%u pendingRetry=%u pipe=%u getLock=%u shared=%u\n",
                                unsigned(cold), unsigned(pendingRetry), pipe, unsigned(getLock), unsigned(shared));
                        TEST_REQUIRE(irq.state.enabled && !irq.state.faulted && (f.mmio.r[Master] & Enable));
                        TEST_REQUIRE(irq.status == Status::Complete && irq.state.active == (1U | (1U << pipe)));
                        TEST_REQUIRE(!irq.powerLost && !irq.rearmPending && flagsCleared);
                        first.unchanged(f);
                        for (const auto reg : f.mmio.writes) {
                            TEST_REQUIRE(reg != Master && reg != GfxMaster && reg != 0xC4008 && reg != HPDBank);
                            TEST_REQUIRE(reg != PipeIIR(0) && reg != PipeIIR(0) - 4 && reg != PipeIIR(0) + 4);
                            for (unsigned d = 0; d < 3; ++d) TEST_REQUIRE(reg != DSBInterrupt(0, d));
                        }
                        f.mmio.r[Master] = Enable | (1U << 16);
                        TEST_REQUIRE(XE::wrapDisplay13FBProcessIRQ(&f.controller));
                        TEST_REQUIRE(nativeIRQCalls == 1 && delivered.pipe == nativePipe(pending, 0));
                        TEST_REQUIRE(f.mmio.r[DSBInterrupt(0, 0)] & 1); // Native completion owns this acknowledgement.
                        TEST_REQUIRE(!irq.handlers && !irq.scopes.total && !irqLocked);
                        ++cases;
                    }
    TEST_REQUIRE(cases == 32);
    std::puts("PASS DSI-first resume: 32 B/C activations after production stop/admission/restore IRQ blocks preserve the live A owner and pending completion; panel/clock leaves modeled");
}

static void testDSIWarmDisabledRefusal() {
    using namespace Display13FBIRQ;
    unsigned cases = 0;
    for (unsigned pipe : {1U, 2U})
        for (const bool shared : {false, true}) {
            InitialVBLFixture f(pipe, shared, true, true);
            auto &irq = display13FBIRQ;
            TEST_REQUIRE(stopRetainedDSIIRQForTest(&f.controller));
            TEST_REQUIRE(irq.state.enabled && !(irq.state.active & 1));
            TEST_REQUIRE(XE::wrapDisplay13FBDisableIRQ(&f.controller) == kIOReturnSuccess);
            TEST_REQUIRE(!irq.state.enabled && !(f.mmio.r[Master] & Enable));
            constexpr uint32_t pending = 1U | 8U | (1U << 13);
            f.mmio.r[PipeIIR(0)] = pending;
            f.mmio.r[DSBInterrupt(0, 0)] |= 1;
            const auto registers = f.mmio.r;
            f.mmio.writes.clear();
            const auto result = resumeDSIIRQForTest(&f.controller, 0);
            TEST_REQUIRE(!result.admitted);
            TEST_REQUIRE(result.status == Status::Unavailable && !irq.state.enabled && !irq.state.faulted);
            TEST_REQUIRE(f.mmio.writes.empty() && f.mmio.r == registers);
            TEST_REQUIRE(!irq.state.active && !irq.quiescing && !irq.blockedPipes && !nativeIRQCalls);
            ++cases;
        }
    TEST_REQUIRE(cases == 4);
    std::puts("PASS DSI warm admission: 4 disabled-owner refusals preserve pending IRQ/DSB and perform no restore writes or acknowledgement");
}

static void testProofRecoveryAndGOP() {
    using namespace Display13FBIRQ;
    for (const bool initiallyPowered : {false, true})
        for (unsigned pipe = 0; pipe < 3; ++pipe)
            for (const bool getLock : {false, true}) {
                InitialVBLFixture f(pipe, true, initiallyPowered);
                f.mmio.wells |= 1U << (10 + 2 * pipe);
                f.mmio.r[0x70008 + 0x1000 * pipe] = 0xC0000000;
                // Use a retryable failed inspection, not the separately
                // sticky final-setup failure, to model backing replacement.
                f.revoke(false);
                const auto bit = 1U << pipe;
                put(&f.fb, 0x4348, uintptr_t(0));
                TEST_REQUIRE(display13FBUnprovenNativePipes(&f.controller, 7) == bit);
                put(&f.fb, 0x4288, uint8_t(0));
                put(&f.controller, 0xDF5, uint8_t(3));
                put(&f.controller, 0xDF4, uint8_t(1));
                put(&f.controller, 0xDF0, uint32_t(1));
                put(&f.controller, 0x1A28, xelpMemory.base);
                put(f.bar.words.data(), 0x45404, uint32_t(0xFC0F));
                // The replacement uses the real stolen-pool proof, including
                // its bitmap, PCI layout, PTEs and final consistency checks.
                f.bar.words[0x800000 / 8] = xelpMemory.base | 1;
                f.bar.words[0x800000 / 8 + 1] = (xelpMemory.base + 4096) | 1;
                f.bar.words[0x800000 / 8 + 1] ^= 4096;
                TEST_REQUIRE(display13FBInspectMemory(&f.fb, false, pipe).status == Display13FBMemory::Status::PTE);
                TEST_REQUIRE(display13FBUnprovenNativePipes(&f.controller, 7) == bit);
                f.bar.words[0x800000 / 8 + 1] ^= 4096;
                TEST_REQUIRE(display13FBInspectMemory(&f.fb, false, pipe).status == Display13FBMemory::Status::Complete);
                TEST_REQUIRE(!display13FBPower.pipe[pipe].publishedScanout && !display13FBPower.nativeScanoutBlocked);
                TEST_REQUIRE(display13FBPower.pipe[pipe].memoryFramebuffer == &f.fb);
                f.vbl(true, getLock);
                TEST_REQUIRE(display13FBIRQ.status == Status::Complete && !display13FBIRQ.state.faulted);
                TEST_REQUIRE(display13FBIRQ.state.active & bit);
            }
    for (const bool shared : {false, true}) {
        // Pipe A GOP admission has no retained native surface to dereference.
        // The existing structural/IRQ contract stays sufficient in this mode.
        VBLFixture f(2, shared, false, true, false);
        TEST_REQUIRE(f.peer == 0 && !display13FBPower.nativeScanoutBlocked);
        TEST_REQUIRE(!display13FBPower.pipe[0].memoryFramebuffer && !display13FBPower.pipe[0].publishedScanout);
        TEST_REQUIRE(display13FBIRQ.state.active == 1 && display13FBIRQ.state.enabled);
        TEST_REQUIRE(XE::wrapDisplay13FBDisableIRQ(&f.controller) == kIOReturnSuccess);
        TEST_REQUIRE(XE::wrapDisplay13FBEnableIRQ(&f.controller) == kIOReturnSuccess);
        TEST_REQUIRE(display13FBIRQ.state.active == 1 && display13FBIRQ.state.enabled && !display13FBIRQ.state.faulted);
    }
    std::puts("PASS proof recovery: 12 retained-framebuffer native refusal -> failed pool proof -> valid pool proof -> VBL; 2 GOP no-native fresh rearm controls");
}

static void testVBLRevocation() {
    using namespace Display13FBIRQ;
    unsigned cases = 0;
    for (unsigned pipe = 0; pipe < 3; ++pipe)
        for (const bool enabled : {false, true})
            for (const bool getLock : {false, true})
                for (const bool shared : {false, true})
                    for (const bool finalBase : {true, false}) {
                        VBLFixture f(pipe, shared);
                        auto &irq = display13FBIRQ;
                        f.revoke(finalBase);
                        const auto selectedIIR = PipeIIR(pipe), peerIIR = PipeIIR(f.peer);
                        const auto selectedIER = f.mmio.r[selectedIIR + 4], selectedIMR = f.mmio.r[selectedIIR - 4];
                        const auto peerIER = f.mmio.r[peerIIR + 4], peerIMR = f.mmio.r[peerIIR - 4];
                        constexpr uint32_t pending = 1U | 8U | (1U << 13);
                        f.mmio.r[selectedIIR] = f.mmio.r[peerIIR] = pending;
                        f.mmio.r[DSBInterrupt(pipe, 0)] = f.mmio.r[DSBInterrupt(f.peer, 0)] = 1;
                        f.mmio.r[Master] = Enable | (1U << (16 + f.peer));
                        const auto master = f.mmio.r[Master], gfx = f.mmio.r[GfxMaster];
                        f.mmio.writes.clear();
                        f.vbl(enabled, getLock);
                        if (irq.state.faulted || !irq.state.enabled)
                            std::fprintf(stderr, "VBL refused surface: pipe=%u enable=%u getLock=%u finalBase=%u faulted=%u irqEnabled=%u master=0x%08x\n",
                                pipe, unsigned(enabled), unsigned(getLock), unsigned(finalBase), unsigned(irq.state.faulted), unsigned(irq.state.enabled), f.mmio.r[Master]);
                        TEST_REQUIRE(!irq.state.faulted && irq.state.enabled);
                        TEST_REQUIRE(irq.status == (enabled ? Status::Unavailable : Status::Complete));
                        TEST_REQUIRE(!irq.blockedPipes && !irq.rearmPending && !irq.powerLost);
                        TEST_REQUIRE(f.mmio.r[Master] == master && f.mmio.r[GfxMaster] == gfx);
                        TEST_REQUIRE(f.mmio.r[selectedIIR + 4] == (selectedIER & ~1U));
                        TEST_REQUIRE(f.mmio.r[selectedIIR - 4] == (selectedIMR | 1U));
                        TEST_REQUIRE(f.mmio.r[selectedIIR] == (pending & ~1U));
                        TEST_REQUIRE(f.mmio.r[DSBInterrupt(pipe, 0)] == 1);
                        TEST_REQUIRE(f.mmio.r[peerIIR + 4] == peerIER && f.mmio.r[peerIIR - 4] == peerIMR);
                        TEST_REQUIRE(f.mmio.r[peerIIR] == pending && f.mmio.r[DSBInterrupt(f.peer, 0)] == 1);
                        TEST_REQUIRE((f.mmio.writes == std::vector<uint32_t> {selectedIIR - 4, selectedIIR + 4, selectedIIR}));
                        TEST_REQUIRE(Display13FBMemory::field<uint32_t>(&f.controller, 0xD84) == Enable);
                        TEST_REQUIRE(Display13FBMemory::field<uint8_t>(&f.controller, 0xFD4) == 2);
                        // Real handler scope -> native dispatch boundary -> real DE
                        // consumer: the peer's actual pending event still reaches it.
                        TEST_REQUIRE(XE::wrapDisplay13FBProcessIRQ(&f.controller));
                        TEST_REQUIRE(nativeIRQCalls == 1 && delivered.pipe == nativePipe(pending, f.peer));
                        TEST_REQUIRE(irq.state.vblanks[f.peer] == 1 && irq.state.flips[f.peer] == 1);
                        TEST_REQUIRE(!irq.handlers && !irq.scopes.total && !irq.scopes.display && !irqLocked);
                        TEST_REQUIRE(!f.mmio.r[peerIIR] && f.mmio.r[DSBInterrupt(f.peer, 0)] == 1);
                        TEST_REQUIRE(f.mmio.r[selectedIIR] == (pending & ~1U));
                        TEST_REQUIRE(f.mmio.r[Master] & Enable);
                        if (!finalBase) {
                            f.bar.words[(0x800000 + (Fixture::GPU >> 9)) / 8] ^= 4096;
                            TEST_REQUIRE(display13FBInspectMemory(&f.fb, false, pipe).status == Display13FBMemory::Status::Complete);
                            f.vbl(true, getLock);
                            TEST_REQUIRE(!irq.state.faulted && irq.status == Status::Complete);
                            TEST_REQUIRE((f.mmio.r[selectedIIR + 4] & 1) && !(f.mmio.r[selectedIIR - 4] & 1));
                            TEST_REQUIRE(f.mmio.r[selectedIIR] == (pending & ~1U));
                        }
                        TEST_REQUIRE(XE::wrapDisplay13FBDisableIRQ(&f.controller) == kIOReturnSuccess);
                        TEST_REQUIRE(!irq.state.faulted && !irq.state.enabled);
                        ++cases;
                    }
    TEST_REQUIRE(cases == 48);
    std::puts("PASS VBL revocation: 48 full setup/inspect -> VBL enable/disable -> native IRQ -> DE peer deliveries; exact local writes");
}

static void testVBLRefusals() {
    using namespace Display13FBIRQ;
    for (unsigned bad = 0; bad < 15; ++bad)
        for (const bool enabled : {false, true})
            for (const bool getLock : {false, true}) {
                VBLFixture f(0, true);
                f.revoke(true);
                auto &irq = display13FBIRQ;
                OSObject *path = &f.path;
                switch (bad) {
                    case 0: display13FBPower.pipe[0].publishedScanout = reinterpret_cast<uintptr_t>(f.peerSurface); break;
                    case 1: path = &f.peerPath; break;
                    case 2: put(&f.path, 0x32B0, &f.peerFB); break;
                    case 3: irq.admittedPipes &= ~1U; break;
                    case 4: put(&f.controller, 0xC0, uintptr_t(0)); break;
                    case 5: display13FBPower.pipe[0].memoryFramebuffer = nullptr; break;
                    case 6: display13FBPower.pipe[2].memoryFramebuffer = &f.fb; break;
                    case 7: f.path.meta.bytes = 0x3640; break;
                    case 8: f.fb.meta.bytes = 0x4348; break;
                    case 9: put(&f.controller, 0xD60, &f.peerFB); break;
                    case 10: irq.state.active &= ~1U; break;
                    case 11: irq.state.configured &= ~1U; break;
                    case 12: put(&f.fb, 0x4A00, uint32_t(0)); break;
                    case 13: put(&f.fb, 0x1D0, &f.peerFB); break;
                    case 14: put(&f.path, 0x3640, uint32_t(3)); break;
                }
                const auto selectedIER = f.mmio.r[PipeIIR(0) + 4], peerIER = f.mmio.r[PipeIIR(1) + 4];
                f.mmio.writes.clear();
                f.vbl(enabled, getLock, path);
                TEST_REQUIRE(irq.state.faulted && !irq.state.enabled && irq.state.firstFailure == Status::Topology);
                TEST_REQUIRE(!(f.mmio.r[Master] & Enable));
                TEST_REQUIRE(f.mmio.writes == std::vector<uint32_t> {Master});
                TEST_REQUIRE(f.mmio.r[PipeIIR(0) + 4] == selectedIER && f.mmio.r[PipeIIR(1) + 4] == peerIER);
            }
    for (const bool powerFailure : {false, true})
        for (const bool enabled : {false, true})
            for (const bool getLock : {false, true}) {
                VBLFixture f(0, true);
                f.revoke(true);
                if (powerFailure) f.mmio.wells = 0;
                else f.mmio.rejectRegister = PipeIIR(0) + 4;
                f.vbl(enabled, getLock);
                TEST_REQUIRE(display13FBIRQ.state.faulted && !display13FBIRQ.state.enabled);
                TEST_REQUIRE(display13FBIRQ.state.firstFailure == (powerFailure ? Status::Power : Status::Readback));
                TEST_REQUIRE(!(f.mmio.r[Master] & Enable));
            }
    std::puts("PASS VBL refusal: 60 topology/ownership/proof negatives and eight real power/readback failures keep fault semantics");
}

int main() {
    using Display13FBMemory::SurfaceStatus;
    {
        Fixture f;
        const auto result = f.inspect();
        TEST_REQUIRE(result.status == SurfaceStatus::Complete && result.verifiedPages == 4);
        TEST_REQUIRE(f.descriptor.physicalCalls == 1 && f.descriptor.lastOptions == 0x20);
        TEST_REQUIRE(!lastReason);
    }
    // 3840x2160 BGRA uses 120 columns and 68 rows of native Y tiles.
    // The last page still has to be checked when the BAR address is reused.
    for (const bool corruptLastPage : {false, true}) {
        Fixture f;
        constexpr unsigned pages = 8160;
        constexpr uint32_t bytes = pages * 4096;
        f.descriptor.length = bytes;
        put(f.surface, 4, uint32_t(120));
        put(f.surface, 8, uint32_t(68));
        put(f.surface, 0x28, bytes);
        put(f.surface, 0x2C, uint32_t(15360));
        put(&f.memory, 0x40, uint64_t(bytes));
        const auto first = (0x800000 + (Fixture::GPU >> 9)) / 8;
        for (unsigned i = 0; i < pages; ++i)
            f.bar.words[first + i] = (f.descriptor.base + i * 4096ULL) | 0x99;
        if (corruptLastPage) f.bar.words[first + pages - 1] = 0;
        const auto result = f.inspect();
        TEST_REQUIRE(result.status == (corruptLastPage ? SurfaceStatus::PTE : SurfaceStatus::Complete));
        TEST_REQUIRE(result.verifiedPages == pages - unsigned(corruptLastPage));
        if (corruptLastPage) TEST_REQUIRE(result.firstBadGPU == Fixture::GPU + bytes - 4096);
        TEST_REQUIRE(f.bar.addressReads == 1 && f.descriptor.physicalCalls == 1);
    }
    for (const auto change : {Change::Descriptor, Change::Options, Change::Manager,
             Change::Task, Change::Length, Change::Owner}) {
        Fixture f;
        f.change = change;
        f.descriptor.context = &f;
        f.descriptor.change = [](void *context) { static_cast<Fixture *>(context)->mutate(); };
        const auto result = f.inspect();
        TEST_REQUIRE(result.status == SurfaceStatus::StateChanged && result.verifiedPages == 4);
        TEST_REQUIRE(lastReason != 0);
        // The in-progress proof keeps its original descriptor. A replacement
        // cannot supply any addresses used by this inspection.
        TEST_REQUIRE(f.descriptor.physicalCalls == 2 && !f.nextDescriptor.physicalCalls);
        if (change == Change::Descriptor || change == Change::Options ||
            change == Change::Manager || change == Change::Task) {
            f.change = Change::None;
            f.descriptor.change = nullptr;
            // A fresh inspection may qualify the current valid binding; this
            // is not a persistent cross-call descriptor cache.
            TEST_REQUIRE(f.inspect().status == SurfaceStatus::Complete);
        }
    }
    for (unsigned field = 0; field < 4; ++field) {
        Fixture f;
        if (field == 0) f.mapping.kind = "ForeignMap";
        if (field == 1) f.memory.kind = "ForeignMemory";
        if (field == 2) f.manager.meta.bytes = 0x88;
        if (field == 3) f.descriptor.length = 4096;
        TEST_REQUIRE(f.inspect().status == SurfaceStatus::Shape);
        TEST_REQUIRE(!f.bar.addressReads && !f.descriptor.physicalCalls);
    }
    TEST_REQUIRE(publications > 0);
    testPublication();
    testSetupOutcome();
    testInitialVBLRevocation();
    testParkedVBLRevocation();
    testInitialVBLAdmission();
    testUnarmedVBLBoundaries();
    testGlobalRearmRecovery();
    testProofRecoveryAndGOP();
    testVBLRevocation();
    testVBLRefusals();
    testSynchronousSetup();
    testSetupProofBoundaries();
    testNestedSetup();
    const bool setupPublication = testCompleteSetupPublication();
    const bool publicationExclusion = testPublicationExclusion();
    const bool deferredPeerRetention = testDeferredPeerRetention();
    TEST_REQUIRE(setupPublication && publicationExclusion && deferredPeerRetention);
    testDSIFirstResume();
    testDSIWarmDisabledRefusal();
    std::puts("PASS native surface owner: stable backing, six mid-walk changes, fresh bindings and four entry refusals");
}
