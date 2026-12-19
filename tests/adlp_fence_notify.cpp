#include "kern_adlp_fence_notify.hpp"

#include <cassert>

int main() {
    uint32_t cache[64] {};
    unsigned nativeCalls = 0;
    unsigned kicks = 0;
    auto read = [&](unsigned index) { return cache[index]; };
    auto native = [&] { ++nativeCalls; };
    auto kick = [&] { ++kicks; };
    ADLPFenceNotify::deliver(0, read, native, kick);
    assert(nativeCalls == 1 && kicks == 0);

    const uint64_t mask = (1ULL << 63) | (1ULL << 3);
    ADLPFenceNotify::deliver(mask, read, native, kick);
    assert(nativeCalls == 2 && kicks == 1);
    ADLPFenceNotify::deliver(mask, read, [&] { native(); ++cache[63]; }, kick);
    assert(nativeCalls == 3 && kicks == 1);
    ADLPFenceNotify::deliver(mask, read, [&] { native(); ++cache[62]; }, kick);
    assert(nativeCalls == 4 && kicks == 2);
}
