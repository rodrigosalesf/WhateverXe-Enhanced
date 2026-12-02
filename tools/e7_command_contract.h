// Standalone bounded reference command contract; not a native driver ABI.
#ifndef WEX_E7_COMMAND_CONTRACT_H
#define WEX_E7_COMMAND_CONTRACT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
enum { WEX_BYTES = 128, WEX_OFFSET = 16, WEX_LENGTH = 64, WEX_GUARD = 0xA5 };
static inline bool wex_range(size_t total, size_t offset, size_t length) {
    return length != 0 && offset % 4 == 0 && length % 4 == 0 &&
           offset <= total && length <= total - offset;
}
static inline uint8_t wex_value(size_t i) {
    return (uint8_t)((i * 13u + 7u) & 0x7fu);
}
static inline void wex_fill(uint8_t *bytes, bool input) {
    memset(bytes, WEX_GUARD, WEX_BYTES);
    if (input) for (size_t i = 0; i < WEX_LENGTH; ++i)
        bytes[WEX_OFFSET + i] = wex_value(i);
}
static inline bool wex_check(const uint8_t *input, const uint8_t *middle, const uint8_t *output) {
    if (!input || !middle || !output) return false;
    for (size_t i = 0; i < WEX_BYTES; ++i) {
        uint8_t expected = i >= WEX_OFFSET && i < WEX_OFFSET + WEX_LENGTH
            ? wex_value(i - WEX_OFFSET) : WEX_GUARD;
        if (input[i] != expected || middle[i] != expected || output[i] != expected) return false;
    }
    return true;
}
#endif
