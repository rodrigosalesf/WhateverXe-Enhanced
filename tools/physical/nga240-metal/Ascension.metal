#include <metal_stdlib>
using namespace metal;

constant uint palette [[function_constant(0)]];

vertex float4 ascensionVertex(uint vertexIndex [[vertex_id]]) {
    constexpr float2 positions[] = {float2(-1, -1), float2(3, -1), float2(-1, 3)};
    return float4(positions[vertexIndex], 0.25, 1);
}

fragment float4 ascensionFragment(constant float4 &tint [[buffer(0)]]) {
    const float4 color = palette == 0 ? float4(1, 0, 0, 1) : float4(0, 1, 0, 1);
    return color * tint;
}

kernel void drawArguments(device uint *arguments [[buffer(0)]]) {
    arguments[0] = 3;
    arguments[1] = 1;
    arguments[2] = 0;
    arguments[3] = 0;
}

kernel void heapTransform(const device uint *input [[buffer(0)]], device uint *output [[buffer(1)]],
                          uint i [[thread_position_in_grid]]) {
    output[i] = input[i] * 9u + 17u;
}
