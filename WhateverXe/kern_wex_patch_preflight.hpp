// Enhanced E5.1: read-only patch image admission. No allocation, writes or routing.
#ifndef KERN_WEX_PATCH_PREFLIGHT_HPP
#define KERN_WEX_PATCH_PREFLIGHT_HPP
#include <stdint.h>
#include <stddef.h>
namespace WEXPatchPreflight {
struct Image {
    uintptr_t base;
    size_t size;
    constexpr bool valid() const {
        return base != 0 && size != 0 && size <= UINTPTR_MAX - base;
    }
    constexpr bool contains(size_t offset, size_t length) const {
        return valid() && length != 0 && offset < size && length <= size - offset;
    }
    constexpr bool symbol(uintptr_t actual, size_t offset) const {
        return contains(offset, 1) && actual == base + offset;
    }
    // Lilu 1.7.2 scans strictly before end-size. Include a trailing byte
    // without allowing an overflow or reading past the admitted image.
    constexpr bool lookupWindow(size_t offset, size_t pattern) const {
        return pattern != 0 && pattern < SIZE_MAX && contains(offset, pattern + 1);
    }
};
}
#endif
