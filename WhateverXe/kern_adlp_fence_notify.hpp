// SPDX-License-Identifier: MIT
#ifndef KERN_ADLP_FENCE_NOTIFY_HPP
#define KERN_ADLP_FENCE_NOTIFY_HPP

#include <stdint.h>

namespace ADLPFenceNotify {

// The original call owns stamp accounting. Only a qualified hardware notify
// whose watched cache entries stayed unchanged requests an extra workloop event.
template <typename Read, typename Native, typename Kick>
void deliver(uint64_t mask, Read read, Native native, Kick kick) {
    uint32_t before[64];
    for (auto remaining = mask; remaining; remaining &= remaining - 1) {
        const unsigned i = __builtin_ctzll(remaining);
        before[i] = read(i);
    }
    native();
    for (auto remaining = mask; remaining; remaining &= remaining - 1) {
        const unsigned i = __builtin_ctzll(remaining);
        if (read(i) != before[i]) return;
    }
    if (mask) kick();
}
}

#endif
