#include "kern_wex_patch_preflight.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using WEXPatchPreflight::Image;
int main() {
    constexpr Image good{0x1000, 0x40000};
    static_assert(good.valid(), "valid donor");
    static_assert(good.symbol(0x1000 + 0x39A78, 0x39A78), "exact address");
    static_assert(!good.symbol(0x1000 + 0x39A79, 0x39A78), "wrong symbol");
    static_assert(good.lookupWindow(0x28E45, 7), "mode operand");
    static_assert(good.lookupWindow(0x3A3A4, 11), "reset operand");
    assert(good.contains(good.size - 1, 1));
    assert(!good.contains(good.size, 1));
    assert(!good.contains(0, 0));
    assert(!good.contains(SIZE_MAX, 1));
    assert(!good.contains(1, SIZE_MAX));
    assert(!good.lookupWindow(good.size - 7, 7));
    assert(good.lookupWindow(good.size - 8, 7));
    assert(!good.lookupWindow(0, SIZE_MAX));
    assert(!good.lookupWindow(0, 0));
    const Image nullImage{0, 10}, empty{1, 0}, overflow{UINTPTR_MAX - 1, 2};
    for (const auto image : {nullImage, empty, overflow}) {
        assert(!image.valid() && !image.contains(0, 1));
        assert(!image.symbol(image.base, 0));
    }
    puts("PASS image bounds, exact symbol admission, and Lilu lookup window");
}
