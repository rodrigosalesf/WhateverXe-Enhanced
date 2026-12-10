#include "kern_display13_fb_memory.hpp"
#include "test_check.hpp"
#include <cstring>
#include <vector>

struct MetaClass {
    uint32_t bytes {};
    uint32_t getClassSize() const { return bytes; }
};
struct OSObject {
    // Model the qualified donor fields without a native vtable or kernel heap.
    alignas(uint64_t) uint8_t storage[0x4B90] {};
    MetaClass meta;
    const char *kind;
    explicit OSObject(const char *name, uint32_t size) : meta {size}, kind(name) {}
    const MetaClass *getMetaClass() const { return &meta; }
    bool metaCast(const char *name) const { return std::strcmp(kind, name) == 0; }
};
struct IOMemoryDescriptor : OSObject {
    uint64_t length {16384}, base {0x180000000ULL};
    unsigned physicalCalls {};
    uint32_t lastOptions {};
    IOMemoryDescriptor() : OSObject("IOMemoryDescriptor", 0x100) {}
    uint64_t getLength() const { return length; }
    uint64_t getPhysicalSegment(uint64_t off, uint64_t *span, uint32_t options) {
        TEST_REQUIRE(off < length);
        ++physicalCalls;
        lastOptions = options;
        *span = length - off;
        return base + off;
    }
};
#define OSDynamicCast(type, object) \
    ((object) && (object)->metaCast(#type) ? static_cast<type *>(object) : nullptr)
using IOByteCount = uint64_t;
struct IOMemoryMap {
    std::vector<uint64_t> words = std::vector<uint64_t>(0x1000000 / 8);
    unsigned addressReads {}, changeAt {};
    void (*change)(void *) {};
    void *context {};
    uintptr_t getVirtualAddress() {
        if (++addressReads == changeAt && change) change(context);
        return reinterpret_cast<uintptr_t>(words.data());
    }
};
static uint64_t lastReason;
static unsigned publications;
static void adlnPublishMemory(const char *, unsigned, void *data, unsigned bytes) {
    TEST_REQUIRE(bytes == 16 * sizeof(uint64_t));
    ++publications;
    lastReason = static_cast<uint64_t *>(data)[1];
}

// SURFACE_IO

template <class T> static void put(void *object, size_t offset, T value) {
    std::memcpy(static_cast<uint8_t *>(object) + offset, &value, sizeof(value));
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
        bar.context = this;
        bar.changeAt = 2;
        bar.change = [](void *context) { static_cast<Fixture *>(context)->mutate(); };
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

int main() {
    using Display13FBMemory::SurfaceStatus;
    {
        Fixture f;
        const auto result = f.inspect();
        TEST_REQUIRE(result.status == SurfaceStatus::Complete && result.verifiedPages == 4);
        TEST_REQUIRE(f.descriptor.physicalCalls == 1 && f.descriptor.lastOptions == 0x20);
        TEST_REQUIRE(!lastReason);
    }
    for (const auto change : {Change::Descriptor, Change::Options, Change::Manager,
             Change::Task, Change::Length, Change::Owner}) {
        Fixture f;
        f.change = change;
        const auto result = f.inspect();
        TEST_REQUIRE(result.status == SurfaceStatus::StateChanged && result.verifiedPages == 4);
        TEST_REQUIRE(lastReason != 0);
        // The in-progress proof keeps its original descriptor. A replacement
        // cannot supply any addresses used by this inspection.
        TEST_REQUIRE(f.descriptor.physicalCalls == 1 && !f.nextDescriptor.physicalCalls);
        if (change == Change::Descriptor || change == Change::Options ||
            change == Change::Manager || change == Change::Task) {
            f.change = Change::None;
            f.bar.changeAt = 0;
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
    std::puts("PASS native surface owner: stable backing, six mid-walk changes, fresh bindings and four entry refusals");
}
