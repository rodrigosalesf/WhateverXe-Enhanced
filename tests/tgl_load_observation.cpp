#include "kern_tgl_load_observation.hpp"
#include <cassert>
#include <cstdio>
int main() {
    using TGLLoadObservation::validOffsets;
    constexpr uint32_t size = 0x190094;
    static_assert(validOffsets(size, 0x510, 0x100, 0x200, 0x300), "valid");
    static_assert(!validOffsets(0, 0x510, 0x100, 0x200, 0x300), "no unsigned wrap");
    static_assert(!validOffsets(size-1, 0x510, 0x100, 0x200, 0x300), "fixed word range");
    assert(validOffsets(size, size-64, size-4, size-4, size-0x80));
    assert(!validOffsets(size, size-60, 0, 0, 0));
    assert(!validOffsets(size, 0x510, size, 0, 0));
    assert(!validOffsets(size, 0x510, 0, size, 0));
    assert(!validOffsets(size, 0x510, 0, 0, size-0x7c));
    assert(!validOffsets(size, 0x50c, 0, 0, 0));
    for (unsigned i=1; i<4; ++i) {
        assert(!validOffsets(size, 0x510+i, 0, 0, 0));
        assert(!validOffsets(size, 0x510, i, 0, 0));
        assert(!validOffsets(size, 0x510, 0, i, 0));
        assert(!validOffsets(size, 0x510, 0, 0, i));
    }
    assert(!validOffsets(size, UINT32_MAX-3, 0, 0, 0));
    std::puts("PASS read-only LOAD observation bounds");
}
