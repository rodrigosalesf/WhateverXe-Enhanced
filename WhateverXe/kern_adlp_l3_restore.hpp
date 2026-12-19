// SPDX-License-Identifier: MIT
#ifndef KERN_ADLP_L3_RESTORE_HPP
#define KERN_ADLP_L3_RESTORE_HPP

#include <stdint.h>

namespace ADLPL3Restore {
constexpr unsigned L3Entries = 32;
constexpr uint32_t RenderMode = 0x229C;
constexpr uint32_t ComputeMode = 0x1A29C;

inline bool renderDomain(uint32_t mode) {
    return mode == RenderMode || mode == ComputeMode;
}

enum class Result { Unavailable, Captured, Unchanged, Restored, VerifyFailed };

class Snapshot {
    uint32_t golden[L3Entries + 1] {};
    unsigned count {};
    bool resetSeen {};

    static uint32_t reg(unsigned index) {
        return index == L3Entries ? 0x1A0B4 : 0xB020 + 4 * index;
    }

public:
    bool canCapture() const { return !count && !resetSeen; }
    void beginReset() { resetSeen = true; }

    // Commit only a complete, stable table. An all-zero table is not a
    // healthy policy even when the optional CCS mask is nonzero.
    template <typename IO>
    Result capture(IO &io, bool ccs) {
        if (!canCapture()) return Result::Unchanged;
        const unsigned entries = L3Entries + (ccs ? 1 : 0);
        uint32_t aggregate = 0;
        for (unsigned i = 0; i < entries; ++i) {
            const auto value = io.read(reg(i));
            if (value == UINT32_MAX) return Result::Unavailable;
            golden[i] = value;
            if (i < L3Entries) aggregate |= value;
        }
        if (!aggregate) return Result::Unavailable;
        for (unsigned i = 0; i < entries; ++i)
            if (io.read(reg(i)) != golden[i]) return Result::Unavailable;
        count = entries;
        return Result::Captured;
    }

    template <typename IO>
    Result restore(IO &io) const {
        if (!count) return Result::Unavailable;
        for (unsigned i = 0; i < count; ++i)
            if (io.read(reg(i)) == UINT32_MAX) return Result::Unavailable;

        bool changed = false;
        for (unsigned i = 0; i < count; ++i) {
            const auto offset = reg(i);
            const auto current = io.read(offset);
            if (current == UINT32_MAX) return Result::VerifyFailed;
            if (current == golden[i]) continue;
            io.write(offset, golden[i]);
            if (io.read(offset) != golden[i]) return Result::VerifyFailed;
            changed = true;
        }
        return changed ? Result::Restored : Result::Unchanged;
    }

    bool captured() const { return count != 0; }
};
}

#endif
