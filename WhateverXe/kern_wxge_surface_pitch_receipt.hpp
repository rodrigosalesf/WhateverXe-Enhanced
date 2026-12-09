// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace WXGESurfacePitch {
inline constexpr char Property[] = "WhateverXeEnhancedSurfacePitchV1";
inline constexpr size_t RevisionSize = 40;

enum class State : uint32_t {
    Inactive = 0,
    Pending = 1,
    Incompatible = 2,
    RouteInstalled = 3,
    RollbackFailed = 4,
    RouteUnavailable = 5,
};

enum class RouteResult { Unavailable, Installed, RollbackFailed };
enum class Configuration : uint32_t { Debug = 1, Release = 2 };

struct Receipt {
    uint8_t bytes[20 + RevisionSize];
};

inline constexpr State bootState(bool requested) {
    return requested ? State::Pending : State::Inactive;
}

inline constexpr State routeState(bool eligible, RouteResult result) {
    if (result == RouteResult::RollbackFailed)
        return State::RollbackFailed;
    if (!eligible)
        return State::Incompatible;
    return result == RouteResult::Installed ? State::RouteInstalled : State::RouteUnavailable;
}

inline void writeLE32(uint8_t *output, uint32_t value) {
    for (size_t byte = 0; byte < 4; ++byte)
        output[byte] = static_cast<uint8_t>(value >> (byte * 8));
}

inline Receipt encode(bool requested, State state, uint32_t physicalPCI, Configuration configuration,
                      const char *revision) {
    Receipt receipt {};
    writeLE32(receipt.bytes, 1);
    writeLE32(receipt.bytes + 4, requested ? 1 : 0);
    writeLE32(receipt.bytes + 8, static_cast<uint32_t>(state));
    writeLE32(receipt.bytes + 12, physicalPCI);
    writeLE32(receipt.bytes + 16, static_cast<uint32_t>(configuration));
    for (size_t i = 0; i < RevisionSize; ++i) {
        const char character = revision[i];
        if (!((character >= '0' && character <= '9') || (character >= 'a' && character <= 'f')))
            return receipt;
    }
    if (revision[RevisionSize] == '\0') {
        for (size_t i = 0; i < RevisionSize; ++i)
            receipt.bytes[20 + i] = static_cast<uint8_t>(revision[i]);
    }
    return receipt;
}

void publish(bool requested, State state, uint32_t physicalPCI);
} // namespace WXGESurfacePitch
