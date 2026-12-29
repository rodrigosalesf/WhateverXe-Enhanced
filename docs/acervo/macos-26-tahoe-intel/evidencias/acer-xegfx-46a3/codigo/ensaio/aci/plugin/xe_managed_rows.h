// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Acer XeGfx, opt-in compatibility for read-only BGRA8 tiled requests.
// Only the staging introduced above R1's cap consumes this process-wide budget.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>

enum { XE_ROWS_R1 = 4u << 20, XE_ROWS_ONE = 8u << 20, XE_ROWS_TOTAL = 16u << 20 };

static inline size_t xe_rows_pitch(size_t bytes, size_t alignment) {
    return (!bytes || bytes > SIZE_MAX - (alignment - 1)) ? 0 :
        (bytes + alignment - 1) & ~(alignment - 1);
}

static _Atomic size_t xe_rows_live;
static _Atomic size_t xe_rows_peak;
static inline int xe_rows_reserve(size_t amount) {
    if (!amount || amount > XE_ROWS_ONE) return 0;
    size_t used = atomic_load_explicit(&xe_rows_live, memory_order_relaxed);
    do {
        if (used > XE_ROWS_TOTAL - amount) return 0;
    } while (!atomic_compare_exchange_weak_explicit(&xe_rows_live, &used, used + amount,
                                                     memory_order_relaxed, memory_order_relaxed));
    size_t peak = atomic_load_explicit(&xe_rows_peak, memory_order_relaxed);
    while (peak < used + amount &&
           !atomic_compare_exchange_weak_explicit(&xe_rows_peak, &peak, used + amount,
                                                   memory_order_relaxed, memory_order_relaxed)) {}
    return 1;
}

// Return a lease only when the backend has actually destroyed the buffer.
// The argument is an integer token, never a pointer into an Objective-C object.
static inline void xe_rows_release(void *amount, int later) {
    (void)later;
    atomic_fetch_sub_explicit(&xe_rows_live, (size_t)(uintptr_t)amount, memory_order_relaxed);
}

// Do not infer freshness from a pointer, didModifyRange, or a frame number.
// Direct Shared CPU stores need no notification. Compare the exact payload.
static inline size_t xe_rows_refresh(unsigned char *dst, const unsigned char *src,
                                     size_t dstPitch, size_t srcPitch,
                                     size_t payload, size_t rows, int compare) {
    size_t copied = 0;
    for (size_t y = 0; y < rows; ++y) {
        unsigned char *to = dst + y * dstPitch;
        const unsigned char *from = src + y * srcPitch;
        if (!compare || memcmp(to, from, payload) != 0) {
            memcpy(to, from, payload);
            copied += payload;
        }
    }
    return copied;
}
