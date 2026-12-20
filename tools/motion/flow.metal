#include <metal_stdlib>
using namespace metal;

enum : int {
    blockSize = 8,
    radius = 2,
    searchWidth = 2 * radius + 1,
    candidates = searchWidth * searchWidth,
    tileSize = blockSize + 2 * radius,
    groupThreads = 32,
};

float luma(texture2d<float, access::read> image, int2 p) {
    const int2 last = int2(image.get_width(), image.get_height()) - 1;
    return image.read(uint2(clamp(p, int2(0), last))).r;
}

kernel void wex_flow_half(texture2d<float, access::read> input [[texture(0)]],
                          texture2d<float, access::write> output [[texture(1)]],
                          uint2 gid [[thread_position_in_grid]]) {
    if (gid.x >= output.get_width() || gid.y >= output.get_height()) return;
    const int2 p = 2 * int2(gid);
    const float value = luma(input, p) + luma(input, p + int2(1, 0))
        + luma(input, p + int2(0, 1)) + luma(input, p + 1);
    output.write(float4(value * 0.25f), gid);
}

int2 delta(uint candidate) {
    return int2(candidate % searchWidth, candidate / searchWidth) - int(radius);
}

int magnitude(int2 d) { return abs(d.x) + abs(d.y); }

kernel void wex_flow_match(texture2d<float, access::read> source [[texture(0)]],
                           texture2d<float, access::read> target [[texture(1)]],
                           texture2d<float, access::read> parent [[texture(2)]],
                           texture2d<float, access::write> field [[texture(3)]],
                           constant uint &hasParent [[buffer(0)]],
                           uint2 group [[threadgroup_position_in_grid]],
                           uint lane [[thread_index_in_threadgroup]]) {
    threadgroup float costs[candidates];
    threadgroup float sourceTile[blockSize * blockSize];
    threadgroup float targetTile[tileSize * tileSize];
    const int2 origin = int2(group) * int(blockSize);
    const int2 extent = min(int2(int(blockSize)), int2(source.get_width(), source.get_height()) - origin);
    const int2 prior = hasParent ? 2 * int2(parent.read(group / 2).rg) : int2(0);

    for (uint i = lane; i < blockSize * blockSize; i += groupThreads) {
        sourceTile[i] = luma(source, origin + int2(i % blockSize, i / blockSize));
    }
    for (uint i = lane; i < tileSize * tileSize; i += groupThreads) {
        const int2 p = int2(i % tileSize, i / tileSize);
        targetTile[i] = luma(target, origin + prior + p - int(radius));
    }
    threadgroup_barrier(mem_flags::mem_threadgroup);

    if (lane < candidates) {
        const int rowOffset = int(lane / searchWidth);
        const int columnOffset = int(lane % searchWidth);
        float cost = 0;
        for (int y = 0; y < extent.y; ++y) {
            for (int x = 0; x < extent.x; ++x) {
                const float a = sourceTile[y * blockSize + x];
                const float b = targetTile[(y + rowOffset) * tileSize + x + columnOffset];
                cost += abs(a - b);
            }
        }
        costs[lane] = cost / float(extent.x * extent.y);
    }
    threadgroup_barrier(mem_flags::mem_threadgroup);

    if (lane != 0) return;
    uint best = 0;
    float second = INFINITY;
    for (uint i = 1; i < candidates; ++i) {
        if (costs[i] < costs[best]
            || (costs[i] == costs[best] && magnitude(delta(i)) < magnitude(delta(best)))) {
            second = costs[best];
            best = i;
        } else {
            second = min(second, costs[i]);
        }
    }
    const float confidence = (second - costs[best]) / max(1.0f / 255.0f, second);
    field.write(float4(float2(prior + delta(best)), costs[best], confidence), group);
}

float4 flowAt(texture2d<float, access::read> field, float2 p) {
    const int2 limit = int2(field.get_width(), field.get_height()) - 1;
    return field.read(uint2(clamp(int2(floor(p / float(blockSize))), int2(0), limit)));
}

bool inFrame(float2 p, texture2d<float, access::read> image) {
    return all(p >= 0.0f) && all(p <= float2(image.get_width(), image.get_height()) - 1.0f);
}

float warpedLuma(texture2d<float, access::read> image, float2 p) {
    const int2 base = int2(floor(p));
    const float2 f = fract(p);
    const float top = mix(luma(image, base), luma(image, base + int2(1, 0)), f.x);
    const float bottom = mix(luma(image, base + int2(0, 1)), luma(image, base + 1), f.x);
    return mix(top, bottom, f.y);
}

float2 acceptedWarp(texture2d<float, access::read> image,
                   texture2d<float, access::read> forward,
                   texture2d<float, access::read> reverse, float2 p, float time) {
    float2 sample = p;
    for (uint iteration = 0; iteration < 2; ++iteration) {
        sample = p - time * flowAt(forward, sample).rg;
    }
    const float4 flow = flowAt(forward, sample);
    const float2 match = sample + flow.rg;
    if (!inFrame(sample, image) || !inFrame(match, image) || flow.b > 32.0f / 255.0f) return float2(0.0f);
    const float4 opposite = flowAt(reverse, match);
    if (length(flow.rg + opposite.rg) > 1.5f) return float2(0.0f);
    const float trust = smoothstep(0.02f, 0.20f, min(flow.a, opposite.a));
    return float2(warpedLuma(image, sample), trust);
}

kernel void wex_flow_interpolate(texture2d<float, access::read> first [[texture(0)]],
                                 texture2d<float, access::read> second [[texture(1)]],
                                 texture2d<float, access::read> forward [[texture(2)]],
                                 texture2d<float, access::read> reverse [[texture(3)]],
                                 texture2d<float, access::write> output [[texture(4)]],
                                 constant float &time [[buffer(0)]],
                                 constant uint &cut [[buffer(1)]],
                                 constant uint &p010 [[buffer(2)]],
                                 uint2 gid [[thread_position_in_grid]]) {
    if (gid.x >= output.get_width() || gid.y >= output.get_height()) return;
    float value;
    if (cut || time == 0.0f || time == 1.0f) {
        value = time < 0.5f ? first.read(gid).r : second.read(gid).r;
    } else {
        const float2 a = acceptedWarp(first, forward, reverse, float2(gid), time);
        const float2 b = acceptedWarp(second, reverse, forward, float2(gid), 1.0f - time);
        const float fallback = mix(first.read(gid).r, second.read(gid).r, time);
        const float weightA = (1.0f - time) * a.y;
        const float weightB = time * b.y;
        const float trust = weightA + weightB;
        value = a.x * weightA + b.x * weightB + (1.0f - trust) * fallback;
    }
    if (p010) value = round(value * (65535.0f / 64.0f)) * (64.0f / 65535.0f);
    output.write(float4(value), gid);
}
