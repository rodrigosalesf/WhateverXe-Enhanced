#include <metal_stdlib>
using namespace metal;
// Independent authored controls; offline compiler acceptance only.
#if WEX_baseline || WEX_equivalent
kernel void e7_resource(device uint *out [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    if (i < 16u) {
#if WEX_baseline
        out[i] = i * 19u + 7u;
#else
        out[i] = (i << 4u) + (i << 1u) + i + 7u;
#endif
    }
}
#elif WEX_threadgroup
kernel void e7_group(device uint *out [[buffer(0)]], uint i [[thread_index_in_threadgroup]]) {
    threadgroup uint scratch[16];
    if (i < 16u) scratch[i] = i;
    threadgroup_barrier(mem_flags::mem_threadgroup);
    if (i < 16u) out[i] = scratch[15u-i];
}
#elif WEX_atomic
kernel void e7_atomic(device atomic_uint *out [[buffer(0)]]) {
    atomic_fetch_add_explicit(out, 1u, memory_order_relaxed);
}
#elif WEX_simd
kernel void e7_simd(device uint *out [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    out[i] = simd_sum(i);
}
#elif WEX_int64
kernel void e7_int64(device ulong *out [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    out[i] = ulong(i) * 4294967299ul + 7ul;
}
#else
#error Select one independent case
#endif
