#include <metal_stdlib>
using namespace metal;
extern uint e7_external(uint x);
kernel void e7_resource(device uint *out [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    if (i < 16u) out[i] = e7_external(i);
}
