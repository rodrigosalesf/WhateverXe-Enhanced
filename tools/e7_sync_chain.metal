// SPDX-License-Identifier: BSD-3-Clause
#include <metal_stdlib>
using namespace metal;

// One fixed 16-thread group. Only the first lane writes the indirect dispatch.
kernel void e7_sync_produce(device uint *data [[buffer(0)]],
                            device uint *args [[buffer(1)]],
                            uint id [[thread_position_in_grid]]) {
    if (id < 16u) {
        data[id] = id * 5u + 3u;
    }
    if (id == 0u) {
        args[0] = 1u;
        args[1] = 1u;
        args[2] = 1u;
    }
}

kernel void e7_sync_consume(const device uint *data [[buffer(0)]],
                            device uint *output [[buffer(1)]],
                            uint id [[thread_position_in_grid]]) {
    if (id < 16u) {
        output[id] = data[id] * 7u + 11u;
    }
}
