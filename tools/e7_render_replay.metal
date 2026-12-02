// SPDX-License-Identifier: BSD-3-Clause
// Project-authored, no external shader inputs. Full target coverage, with
// CPU-recorded scissor rectangles selecting the pixels of each draw.
#include <metal_stdlib>
using namespace metal;

vertex float4 e7_replay_vertex(uint id [[vertex_id]]) {
    const float2 p = id == 0u ? float2(-1.0f, -1.0f)
        : (id == 1u ? float2(3.0f, -1.0f) : float2(-1.0f, 3.0f));
    return float4(p, 0.0f, 1.0f);
}

fragment float4 e7_replay_fragment() {
    return float4(1.0f, 0.0f, 0.0f, 1.0f);
}
