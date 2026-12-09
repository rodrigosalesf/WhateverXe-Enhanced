#include "kern_display13_clock.hpp"
#include "kern_display13_dbuf.hpp"
#include "kern_display13_fb_memory.hpp"
#include "kern_display13_wm.hpp"
#include "test_check.hpp"
#include <initializer_list>

struct IORecursiveLock { bool held {}; };
struct IOLock { bool held {}; };
struct IOService {
    struct Meta { size_t getClassSize() const { return 0x4B90; } };
    const Meta *getMetaClass() const { static Meta meta; return &meta; }
    uint8_t storage[0x4B90] {};
};
using OSObject = IOService;
IOService oldFB, nextFB, peerFB, path, controller;
IORecursiveLock framebufferLock;
IOLock bridgeLock;
struct Pipe {
    IOService *memoryFramebuffer {};
    unsigned wmPending {};
    bool wmCommitting {};
    uint32_t wmSurface[2] {};
    uint64_t watermarkClockHz {};
    Display13WM::Latch wmLatch;
};
static struct {
    Pipe pipe[3];
    IOLock *lock = &bridgeLock;
    bool watermarkFaulted {}, memoryFaulted {}, clockFaulted {}, engineEnabled = true;
    struct { struct { bool faulted {}; } state; } bridge;
    Display13DBUF::State dbuf;
    Display13Transcoder::Bindings transcoders;
    void *map = this, *access = this, *controller = &::controller;
} display13FBPower;

enum class Transition { None, Withdraw, Replace, Move, Wake };
static Transition whileFramebufferWait, whileBridgeWait;
constexpr bool display13TraceEnabled = false;
static bool drain, expectOwner, expectFramebufferLock;
static unsigned nativeCalls, latchCalls, wellReads, cursorReads, ownerReceipts;
static uint32_t wells, primaryReadback;
static Display13WM::Latch modeledLatch;
constexpr unsigned pipeIndex = 1;
constexpr uint32_t cursorBase = 0x6080000, previousCursor = 0x60C0000;
constexpr uint32_t queuedCursor = 0x120000;
auto &pipe = display13FBPower.pipe[pipeIndex];
auto &peer = display13FBPower.pipe[2];

template<class T> void setField(IOService &object, size_t offset, T value) {
    memcpy(object.storage + offset, &value, sizeof(value));
}

void changeBinding(Transition &pending) {
    const auto action = pending;
    pending = Transition::None;
    if (action == Transition::Wake) {
        pipe.wmPending = 0;
        display13FBPower.engineEnabled = false;
    } else if (action != Transition::None) {
        auto *replacement = action == Transition::Replace ? &nextFB : nullptr;
        __atomic_store_n(&pipe.memoryFramebuffer, replacement, __ATOMIC_RELEASE);
        if (action == Transition::Move)
            __atomic_store_n(&display13FBPower.pipe[0].memoryFramebuffer, &oldFB, __ATOMIC_RELEASE);
    }
}

void IORecursiveLockLock(IORecursiveLock *lock) {
    TEST_REQUIRE(!bridgeLock.held && !lock->held);
    changeBinding(whileFramebufferWait);
    lock->held = true;
}
void IORecursiveLockUnlock(IORecursiveLock *lock) {
    TEST_REQUIRE(lock->held && !bridgeLock.held);
    lock->held = false;
}
void IOLockLock(IOLock *lock) {
    TEST_REQUIRE(framebufferLock.held && !lock->held);
    changeBinding(whileBridgeWait);
    lock->held = true;
}
void IOLockUnlock(IOLock *lock) {
    TEST_REQUIRE(lock->held);
    lock->held = false;
}
namespace TGLFBBinding { enum class Status { Complete, Unavailable }; }
auto adlnInspectPathBinding(IOService *fb, OSObject *active, int, int) {
    struct Binding { TGLFBBinding::Status status; unsigned pipe; };
    const bool bound = fb == &oldFB && active == &path;
    return Binding {bound ? TGLFBBinding::Status::Complete : TGLFBBinding::Status::Unavailable, pipeIndex};
}
bool display13FBAssociations(void *, size_t, IOService *, size_t, unsigned) { return true; }
unsigned display13FBExpectedOwner(void *) { return 0; }
bool adlnWriterMappingBound() { return true; }

struct Display13FBDBUFIO {
    void *map;
    uint32_t read(uint32_t reg) {
        TEST_REQUIRE(map && framebufferLock.held && bridgeLock.held);
        switch (reg) {
            case 0x45404: ++wellReads; return wells;
            case 0x71084: ++cursorReads; return cursorBase;
            case 0x71080:
            case 0x71088:
            case 0x7117C:
            case 0x4438C: return 0;
            case 0x7127C: return primaryReadback;
            default:
                for (unsigned slice = 0; slice < 4; ++slice)
                    if (reg == Display13DBUF::regs[slice])
                        return slice >= 2 ? Display13DBUF::Request | Display13DBUF::On : 0;
                TEST_REQUIRE(false);
                return UINT32_MAX;
        }
    }
    void write(uint32_t, uint32_t) { TEST_REQUIRE(false); }
    void delayUs(unsigned) { TEST_REQUIRE(false); }
};
struct Display13FBClockIO {
    void *map;
    bool readable(uint32_t) { return map != nullptr; }
    uint32_t read(uint32_t reg) {
        TEST_REQUIRE(framebufferLock.held && bridgeLock.held);
        if (reg == Display13Clock::PLL) return 0xC000001A;
        if (reg == Display13Clock::Control) return 622;
        return 0;
    }
};
auto display13ClockVariant() { return Display13Clock::Variant::ADLP; }
void adlnPublishMemory(const char *, unsigned index, const void *, size_t) {
    TEST_REQUIRE(index == pipeIndex && framebufferLock.held && !bridgeLock.held);
    ++ownerReceipts;
}
void adlnFault(bool &fault, unsigned) { fault = true; }
void nativeArm(IOService *fb) {
    TEST_REQUIRE(fb == &oldFB && !bridgeLock.held);
    TEST_REQUIRE(framebufferLock.held == expectFramebufferLock && pipe.wmCommitting == expectOwner);
    if (drain) setField(path, 0x35F0, 0U);
    ++nativeCalls;
}
struct XE {
    int adlnPlatform {}, adlnOutputWiring {};
    bool dsiFirstWakeLatch {};
    decltype(&nativeArm) orgDisplay13WMArmUpdate = nativeArm;
    static void display13WMArmUpdate(IOService *);
    static Display13WM::Latch adlnVerifyWMLatch(IOService *fb, uint64_t current, uint64_t target) {
        TEST_REQUIRE(fb == &oldFB && framebufferLock.held && bridgeLock.held && pipe.wmCommitting);
        TEST_REQUIRE(current == 624000000 && target == current && nativeCalls == 1);
        TEST_REQUIRE(Display13FBMemory::field<uint32_t>(&path, 0x35F0) == 0);
        ++latchCalls;
        return modeledLatch;
    }
};
XE instance;
XE *callbackXE = &instance;
#define FunctionCast(wrapper, original) (original)
// PRODUCTION TRANSACTION

void setup() {
    display13FBPower = {};
    display13FBPower.lock = &bridgeLock;
    display13FBPower.map = display13FBPower.access = &display13FBPower;
    pipe.memoryFramebuffer = &oldFB;
    pipe.wmPending = 3;
    pipe.wmSurface[0] = 0x200000;
    pipe.wmSurface[1] = previousCursor;
    peer.memoryFramebuffer = &peerFB;
    peer.wmPending = 1;
    peer.wmCommitting = true;
    peer.wmSurface[1] = 0x130000;
    setField(oldFB, 0x4220, &framebufferLock);
    setField(oldFB, 0x4A00, 1U);
    setField(oldFB, 0x4A08, &path);
    setField(oldFB, 0x1F4, cursorBase);
    setField(oldFB, 0x1F8, previousCursor);
    setField(controller, 0xDC0, 0x6000000U);
    setField(path, 0x35F0, 1U);
    setField(path, 0x32F0, Display13WM::TriggerPacket {0x71084, queuedCursor, 1});
    wells = 0x1007;
    primaryReadback = 0x270000;
    modeledLatch = {Display13WM::Status::Complete, 10, 11};
    auto &dbuf = display13FBPower.dbuf;
    dbuf.begun = true;
    dbuf.selected = 2;
    dbuf.initialRequests = dbuf.requested = dbuf.powered = dbuf.consumers = 12;
    dbuf.pipe[1].consumers = 4;
    dbuf.pipe[2].consumers = 8;
    dbuf.pipe[1].primary = {2048, 2088};
    dbuf.pipe[1].heldPrimary = {2048, 2208};
    dbuf.pipe[1].unretired = dbuf.unretired = 4;
    dbuf.pipe[2].unretired = 8;
    dbuf.unretired |= 8;
    drain = expectOwner = expectFramebufferLock = true;
    nativeCalls = latchCalls = ownerReceipts = wellReads = cursorReads = 0;
}

void arm() {
    XE::display13WMArmUpdate(&oldFB);
    TEST_REQUIRE(nativeCalls == 1 && !framebufferLock.held && !bridgeLock.held);
    TEST_REQUIRE(!pipe.wmCommitting);
    TEST_REQUIRE(peer.memoryFramebuffer == &peerFB && peer.wmCommitting && peer.wmPending == 1);
    TEST_REQUIRE(peer.wmSurface[1] == 0x130000);
    TEST_REQUIRE(display13FBPower.dbuf.pipe[2].unretired == 8);
}

int main() {
    for (auto action : {Transition::Withdraw, Transition::Replace, Transition::Move}) {
        for (auto *waiting : {&whileFramebufferWait, &whileBridgeWait}) {
            setup();
            *waiting = action;
            expectOwner = false;
            arm();
            TEST_REQUIRE(latchCalls == 0 && ownerReceipts == 0 && wellReads == 0 && cursorReads == 0);
            TEST_REQUIRE(pipe.wmPending == 3 && pipe.wmSurface[1] == previousCursor);
            TEST_REQUIRE(pipe.memoryFramebuffer == (action == Transition::Replace ? &nextFB : nullptr));
            TEST_REQUIRE(display13FBPower.pipe[0].memoryFramebuffer ==
                         (action == Transition::Move ? &oldFB : nullptr));
        }
    }

    setup();
    pipe.memoryFramebuffer = nullptr;
    expectFramebufferLock = expectOwner = false;
    arm();
    TEST_REQUIRE(latchCalls == 0 && ownerReceipts == 0);

    setup();
    display13FBPower.lock = nullptr;
    expectOwner = false;
    arm();
    TEST_REQUIRE(pipe.wmPending == 3 && latchCalls == 0 && ownerReceipts == 0 && wellReads == 0);

    setup();
    whileBridgeWait = Transition::Wake;
    expectOwner = false;
    arm();
    TEST_REQUIRE(latchCalls == 0 && pipe.wmPending == 0 && pipe.wmSurface[1] == previousCursor);
    TEST_REQUIRE(wellReads == 0 && ownerReceipts == 0);

    setup();
    arm();
    TEST_REQUIRE(latchCalls == 1 && ownerReceipts == 1 && cursorReads == 1);
    TEST_REQUIRE(pipe.wmLatch.status == Display13WM::Status::Complete && pipe.wmPending == 0);
    TEST_REQUIRE(pipe.wmSurface[1] == queuedCursor && pipe.watermarkClockHz == 624000000);
    TEST_REQUIRE(display13FBPower.dbuf.unretired == 8 && !display13FBPower.dbuf.pipe[1].heldPrimary.end);

    setup();
    drain = false;
    arm();
    TEST_REQUIRE(latchCalls == 0 && pipe.wmLatch.status == Display13WM::Status::Conflict);
    TEST_REQUIRE(pipe.wmPending == 3 && display13FBPower.dbuf.unretired == 12);
    TEST_REQUIRE(display13FBPower.watermarkFaulted);

    setup();
    modeledLatch.status = Display13WM::Status::Unavailable;
    arm();
    TEST_REQUIRE(latchCalls == 1 && pipe.wmLatch.status == Display13WM::Status::Unavailable);
    TEST_REQUIRE(pipe.wmPending == 3 && display13FBPower.dbuf.unretired == 12);
    TEST_REQUIRE(!display13FBPower.watermarkFaulted);

    setup();
    primaryReadback = UINT32_MAX;
    arm();
    TEST_REQUIRE(latchCalls == 1 && pipe.wmLatch.status == Display13WM::Status::Conflict);
    TEST_REQUIRE(pipe.wmPending == 3 && display13FBPower.dbuf.unretired == 12);
    TEST_REQUIRE(display13FBPower.watermarkFaulted && display13FBPower.dbuf.faulted);

    setup();
    pipe.wmPending = 0;
    expectOwner = false;
    arm();
    TEST_REQUIRE(pipe.wmSurface[1] == queuedCursor && wellReads == 0 && cursorReads == 0 && ownerReceipts == 0);

    // The subsequent ordinary update inherits the last accepted trigger.
    nativeCalls = 0;
    wells = UINT32_MAX;
    arm();
    TEST_REQUIRE(pipe.wmSurface[1] == queuedCursor && cursorReads == 0 && latchCalls == 0);
    TEST_REQUIRE(wellReads == 1);

    setup();
    pipe.wmPending = 0;
    expectOwner = false;
    setField(path, 0x35F0, 2U);
    setField(path, 0x32F0, Display13WM::TriggerPacket {0x7119C, 0x300000, 1});
    setField(path, 0x32FC, Display13WM::TriggerPacket {0x71084, 0x120001, 1});
    arm();
    TEST_REQUIRE(pipe.wmSurface[0] == 0x200000 && pipe.wmSurface[1] == previousCursor);
    TEST_REQUIRE(wellReads == 0 && cursorReads == 0 && ownerReceipts == 0 && latchCalls == 0);
}
