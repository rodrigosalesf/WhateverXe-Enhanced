// Bound existing SQ/LOAD observation reads; no new MMIO or scheduler policy.
#ifndef KERN_TGL_LOAD_OBSERVATION_HPP
#define KERN_TGL_LOAD_OBSERVATION_HPP
#include <stdint.h>
namespace TGLLoadObservation {
constexpr bool validOffsets(uint64_t size, uint32_t sq, uint32_t load,
                            uint32_t pointer, uint32_t csb) {
    // Require the entire fixed master-mask read before any subtraction.
    return size >= 0x190094 && sq >= 0x510 &&
        ((sq | load | pointer | csb) & 3U) == 0 &&
        sq <= size - 64 && load <= size - 4 &&
        pointer <= size - 4 && csb <= size - 0x80;
}
}
#endif
