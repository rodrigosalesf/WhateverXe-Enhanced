#include <metal_stdlib>
using namespace metal;
// Same control workload for both offline compiler language modes.
// No Metal 3 exclusive feature or GPU execution is implied.
kernel void e7_resource(device uint *out [[buffer(0)]],
                        uint i [[thread_position_in_grid]]) {
    if (i < 16u) out[i] = i * 19u + 7u;
}
