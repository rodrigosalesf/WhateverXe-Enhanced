#include <metal_stdlib>
using namespace metal;

kernel void prepare(device uint *args [[buffer(0)]], constant uint &phase [[buffer(1)]]) {
    // Two 12-byte dispatch records followed by two 16-byte draw records.
    args[0] = 1 + (phase & 1); args[1] = 1; args[2] = 1;
    args[3] = 2 - (phase & 1); args[4] = 1; args[5] = 1;
    args[6] = 3; args[7] = 1; args[8] = 3 * (phase & 1); args[9] = 0;
    args[10] = 3; args[11] = 1; args[12] = 3 * (1 - (phase & 1)); args[13] = 0;
}

kernel void fillBatch(device uint *output [[buffer(0)]], constant uint &seed [[buffer(1)]],
                      uint i [[thread_position_in_grid]]) {
    output[i] = (i * 17u) ^ (seed * 73u) ^ 0x9123u;
}

vertex float4 batchVertex(uint id [[vertex_id]]) {
    uint i = id % 3;
    return float4(i == 1 ? 3.f : -1.f, i == 2 ? 3.f : -1.f,
                  id < 3 ? 0.25f : 0.75f, 1.f);
}

fragment float4 batchColor(constant uint &lane [[buffer(0)]]) {
    return lane == 0 ? float4(1.f, 0.f, 0.f, 1.f) : float4(0.f, 1.f, 0.f, 1.f);
}
