#include <metal_stdlib>
using namespace metal;

float4 pixel(texture2d<float, access::read> image, int2 position) {
    const int2 last = int2(image.get_width(), image.get_height()) - 1;
    return image.read(uint2(clamp(position, int2(0), last)));
}

#include "fidelityfx_spatial.h"

float cubic(float x) {
    x = abs(x);
    if (x < 1.0f) return ((1.5f * x - 2.5f) * x) * x + 1.0f;
    if (x < 2.0f) return ((-0.5f * x + 2.5f) * x - 4.0f) * x + 2.0f;
    return 0.0f;
}

float sinc(float x) {
    if (abs(x) < 0.0001f) return 1.0f;
    const float angle = M_PI_F * x;
    return sin(angle) / angle;
}

float lanczos(float x) {
    return abs(x) < 3.0f ? sinc(x) * sinc(x / 3.0f) : 0.0f;
}

template <bool useLanczos>
float4 reconstruct(texture2d<float, access::read> image, int2 base, float2 fraction) {
    constexpr int radius = useLanczos ? 3 : 2;
    float xWeights[2 * radius], yWeights[2 * radius];
    for (int i = 0; i < 2 * radius; ++i) {
        const float delta = float(i + 1 - radius);
        xWeights[i] = useLanczos ? lanczos(delta - fraction.x) : cubic(delta - fraction.x);
        yWeights[i] = useLanczos ? lanczos(delta - fraction.y) : cubic(delta - fraction.y);
    }
    float4 value = 0.0f;
    float weight = 0.0f;
    for (int y = 0; y < 2 * radius; ++y) {
        for (int x = 0; x < 2 * radius; ++x) {
            const float tap = xWeights[x] * yWeights[y];
            value += tap * pixel(image, base + int2(x, y) + 1 - radius);
            weight += tap;
        }
    }
    return value / weight;
}

float luminance(float4 value) {
    return dot(value.rgb, float3(0.2126f, 0.7152f, 0.0722f));
}

float4 interpolate(texture2d<float, access::read> image, int2 base, float2 f, bool edgeAware) {
    const float4 tl = pixel(image, base);
    const float4 tr = pixel(image, base + int2(1, 0));
    const float4 bl = pixel(image, base + int2(0, 1));
    const float4 br = pixel(image, base + 1);
    const float4 linear = mix(mix(tl, tr, f.x), mix(bl, br, f.x), f.y);
    if (!edgeAware) return linear;

    // Favor the diagonal with the smaller luma change. Fade to bilinear on ties
    // to avoid unstable orientation on low-contrast input.
    const float descending = abs(luminance(tl) - luminance(br));
    const float ascending = abs(luminance(tr) - luminance(bl));
    float4 diagonal;
    if (descending < ascending) {
        diagonal = tl + min(f.x, f.y) * (br - tl)
            + max(f.x - f.y, 0.0f) * (tr - tl) + max(f.y - f.x, 0.0f) * (bl - tl);
    } else if (f.x + f.y <= 1.0f) {
        diagonal = tl + f.x * (tr - tl) + f.y * (bl - tl);
    } else {
        diagonal = br + (1.0f - f.y) * (tr - br) + (1.0f - f.x) * (bl - br);
    }
    return mix(linear, diagonal, smoothstep(0.02f, 0.15f, abs(descending - ascending)));
}

template <uint mode>
void scale(texture2d<float, access::read> input, texture2d<float, access::write> output, uint2 gid) {
    const uint2 size(output.get_width(), output.get_height());
    if (any(gid >= size)) return;
    const float2 ratio = float2(input.get_width(), input.get_height()) / float2(size);
    const float2 source = (float2(gid) + 0.5f) * ratio - 0.5f;
    const int2 base = int2(floor(source));
    const float2 fraction = fract(source);
    float4 value;
    if (mode == 1) value = reconstruct<false>(input, base, fraction);
    else if (mode == 2) value = reconstruct<true>(input, base, fraction);
    else if (mode == 4) value = easu(input, base, fraction);
    else value = interpolate(input, base, fraction, mode == 3);
    output.write(clamp(value, 0.0f, 1.0f), gid);
}

#define SPATIAL_KERNEL(name, mode) \
kernel void name(texture2d<float, access::read> input [[texture(0)]], \
                 texture2d<float, access::write> output [[texture(1)]], \
                 uint2 gid [[thread_position_in_grid]]) { scale<mode>(input, output, gid); }

SPATIAL_KERNEL(wex_bilinear, 0)
SPATIAL_KERNEL(wex_bicubic, 1)
SPATIAL_KERNEL(wex_lanczos, 2)
SPATIAL_KERNEL(wex_edge, 3)
SPATIAL_KERNEL(wex_easu, 4)

kernel void wex_sharpen(texture2d<float, access::read> input [[texture(0)]],
                        texture2d<float, access::write> output [[texture(1)]],
                        constant float &strength [[buffer(0)]],
                        uint2 gid [[thread_position_in_grid]]) {
    if (gid.x >= output.get_width() || gid.y >= output.get_height()) return;
    const int2 p = int2(gid);
    const float4 center = pixel(input, p);
    const float3 n = pixel(input, p - int2(0, 1)).rgb;
    const float3 s = pixel(input, p + int2(0, 1)).rgb;
    const float3 e = pixel(input, p + int2(1, 0)).rgb;
    const float3 w = pixel(input, p - int2(1, 0)).rgb;
    const float3 low = min(center.rgb, min(min(n, s), min(e, w)));
    const float3 high = max(center.rgb, max(max(n, s), max(e, w)));
    const float3 detail = center.rgb - 0.25f * (n + s + e + w);
    output.write(float4(clamp(center.rgb + strength * detail, low, high), center.a), gid);
}

kernel void wex_rcas(texture2d<float, access::read> input [[texture(0)]],
                     texture2d<float, access::write> output [[texture(1)]],
                     constant float &strength [[buffer(0)]],
                     uint2 gid [[thread_position_in_grid]]) {
    if (gid.x >= output.get_width() || gid.y >= output.get_height()) return;
    const int2 p = int2(gid);
    const float4 center = pixel(input, p);
    const float3 color = rcas(pixel(input, p - int2(0, 1)).rgb,
                              pixel(input, p - int2(1, 0)).rgb, center.rgb,
                              pixel(input, p + int2(1, 0)).rgb,
                              pixel(input, p + int2(0, 1)).rgb, strength);
    output.write(float4(color, center.a), gid);
}
