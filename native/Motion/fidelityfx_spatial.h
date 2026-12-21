// Metal adaptation of AMD FidelityFX FSR 1, v1.20210629, FP32 EASU and RCAS.
// https://github.com/GPUOpen-Effects/FidelityFX-FSR/blob/master/ffx-fsr/ffx_fsr1.h
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and / or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

inline float fsrLuma(float3 rgb) {
    return dot(rgb, float3(0.5f, 1.0f, 0.5f));
}

inline void easuGradient(thread float2 &direction, thread float &edge,
                         float weight, float top, float left, float center, float right, float bottom) {
    const float2 delta(right - left, bottom - top);
    const float2 span = max(abs(float2(right, bottom) - center), abs(center - float2(left, top)));
    const float2 strength = saturate(abs(delta) / max(span, float2(1e-6f)));
    direction += weight * delta;
    edge += weight * dot(strength, strength);
}

inline float4 easu(texture2d<float, access::read> image, int2 base, float2 p) {
    const int2 offsets[] = {
        {0, -1}, {1, -1}, {-1, 0}, {0, 0}, {1, 0}, {2, 0},
        {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {0, 2}, {1, 2},
    };
    float3 taps[12];
    float y[12];
    for (uint i = 0; i < 12; ++i) {
        taps[i] = pixel(image, base + offsets[i]).rgb;
        y[i] = fsrLuma(taps[i]);
    }
    float2 direction = 0.0f;
    float edge = 0.0f;
    easuGradient(direction, edge, (1.0f - p.x) * (1.0f - p.y), y[0], y[2], y[3], y[4], y[7]);
    easuGradient(direction, edge, p.x * (1.0f - p.y), y[1], y[3], y[4], y[5], y[8]);
    easuGradient(direction, edge, (1.0f - p.x) * p.y, y[3], y[6], y[7], y[8], y[10]);
    easuGradient(direction, edge, p.x * p.y, y[4], y[7], y[8], y[9], y[11]);
    const float norm = dot(direction, direction);
    direction = norm < 1.0f / 32768.0f ? float2(1.0f, 0.0f) : direction * rsqrt(norm);
    edge = 0.25f * edge * edge;
    const float stretch = 1.0f / max(abs(direction.x), abs(direction.y));
    const float2 elongation = mix(float2(1.0f), float2(stretch, 0.5f), edge);
    const float lobe = mix(0.5f, 0.21f, edge);
    const float clip = 1.0f / lobe;

    float3 color = 0.0f;
    float weight = 0.0f;
    for (uint i = 0; i < 12; ++i) {
        const float2 o = float2(offsets[i]) - p;
        const float2 v = float2(dot(o, direction), dot(o, float2(-direction.y, direction.x))) * elongation;
        const float d2 = min(dot(v, v), clip);
        const float window = lobe * d2 - 1.0f;
        const float numerator = 0.4f * d2 - 1.0f;
        const float tap = window * window * ((25.0f / 16.0f) * numerator * numerator - 9.0f / 16.0f);
        color += taps[i] * tap;
        weight += tap;
    }
    const float3 lo = min(min(taps[3], taps[4]), min(taps[7], taps[8]));
    const float3 hi = max(max(taps[3], taps[4]), max(taps[7], taps[8]));
    return float4(clamp(color / max(weight, 1e-6f), lo, hi), 1.0f);
}

inline float3 rcas(float3 n, float3 w, float3 c, float3 e, float3 s, float strength) {
    const float3 lo = min(min(n, w), min(e, s));
    const float3 hi = max(max(n, w), max(e, s));
    const float3 darkLimit = -min(lo, c) / max(4.0f * hi, float3(1e-6f));
    const float3 lightLimit = -(1.0f - max(hi, c)) / max(4.0f * (1.0f - lo), float3(1e-6f));
    const float3 limited = max(darkLimit, lightLimit);
    const float lobe = clamp(max(max(limited.x, limited.y), limited.z), -0.1875f, 0.0f) * strength;
    return saturate((lobe * (n + w + e + s) + c) / (1.0f + 4.0f * lobe));
}
