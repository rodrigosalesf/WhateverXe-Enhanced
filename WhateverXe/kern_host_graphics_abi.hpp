#pragma once

#include <stddef.h>
#include <stdint.h>

// A capability is resolved for one loaded image. Its symbols are never
// retained independently of the host callback/consumer that owns them.
namespace HostGraphicsABI {
using Copy = uint64_t (*)(uint64_t, uint64_t, uint64_t);

enum class Status : uint32_t {
    MissingSymbol = 1,
    OutsideImage,
    Unreadable,
    Captured,
    Resolved
};

struct Symbol {
    uintptr_t address {};
    size_t available {};
    Status status {Status::MissingSymbol};
};

class Image {
    const uintptr_t base;
    const size_t size;
    const Copy copy;

public:
    Image(uintptr_t base, size_t size, Copy copy) : base(base), size(size), copy(copy) {}

    template <typename Lookup>
    Symbol resolve(Lookup lookup, const char *name) const {
        if (!base || !size || size > UINTPTR_MAX - base)
            return {0, 0, Status::OutsideImage};
        const auto address = lookup(name);
        if (!address)
            return {};
        if (address < base || address - base >= size)
            return {0, 0, Status::OutsideImage};
        return {address, size - (address - base), Status::Resolved};
    }

    template <size_t N>
    size_t snapshot(Symbol &symbol, uint8_t (&buffer)[N]) const {
        if (!symbol.address)
            return 0;
        const auto count = symbol.available < N ? symbol.available : N;
        if (!copy || copy(symbol.address, reinterpret_cast<uintptr_t>(buffer), count) != count) {
            symbol.status = Status::Unreadable;
            return 0;
        }
        symbol.status = Status::Captured;
        return count;
    }
};
}
