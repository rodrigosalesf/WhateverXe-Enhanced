#include <metal_stdlib>
using namespace metal;

kernel void archive_fill(device uint *output [[buffer(0)]],
                         uint index [[thread_position_in_grid]]) {
    output[index] = index * 37u + 19u;
}

kernel void archive_uncached(device uint *output [[buffer(0)]],
                             uint index [[thread_position_in_grid]]) {
    output[index] = index * 37u + 91u;
}
