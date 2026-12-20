#include <metal_stdlib>
using namespace metal;

constant uint factor [[function_constant(0)]];
constant uint salt [[function_constant(2)]];

kernel void cache_mix(device uint *output [[buffer(0)]], uint index [[thread_position_in_grid]]) {
    output[index] = (index * factor) ^ salt;
}
