#include <metal_stdlib>
using namespace metal;

struct Rectangle {
    float4 bounds;
    float4 color;
};

struct Vertex {
    float4 position [[position]];
    float4 color [[flat]];
};

vertex Vertex wexICBVertex(uint vertexID [[vertex_id]], constant Rectangle &rect [[buffer(0)]]) {
    constexpr float2 corners[] = {
        float2(0, 0), float2(1, 0), float2(0, 1),
        float2(0, 1), float2(1, 0), float2(1, 1)
    };
    const float2 position = mix(rect.bounds.xy, rect.bounds.zw, corners[vertexID]);
    return {float4(position, 0.5, 1), rect.color};
}

fragment float4 wexICBFragment(Vertex input [[stage_in]]) {
    return input.color;
}
