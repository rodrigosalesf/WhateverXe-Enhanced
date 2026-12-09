#include <metal_stdlib>
using namespace metal;
kernel void add_one(device uint *data [[buffer(0)]], uint i [[thread_position_in_grid]]) { data[i] += 1; }
