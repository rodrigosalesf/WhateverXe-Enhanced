// SPDX-License-Identifier: MIT
#ifndef KERN_ADLP_POWER_GATING_HPP
#define KERN_ADLP_POWER_GATING_HPP

#include "kern_xelp_gt_resources.hpp"

namespace ADLPPowerGating {
constexpr uint32_t Enable = 0xA210;
constexpr uint32_t MediaIdle = 0xA0C4;
constexpr uint32_t RenderIdle = 0xA0C8;
constexpr uint32_t RCControl = 0xA090;
constexpr uint32_t HostRC6 = (1U << 31) | (1U << 18);
constexpr uint32_t IdleTicks = 60;
constexpr uint32_t Fuses[] {0x9138, 0x913C, 0x9134, 0x9118, 0x9140};

enum class Result { Unavailable, Unchanged, Applied, Restored, WriteFailed, RollbackFailed };

struct Policy {
    uint32_t enableBits {};
    bool mediaIdle {};
    bool renderIdle {};
    bool inhibited {};

    // Record only bits added by this trial and timer values initialized from
    // zero. Native nonzero hysteresis and unrelated enable bits stay intact.
    template <typename IO>
    Result rollback(IO &io, uint32_t failedTimer = 0) {
        bool ok = true;
        if (enableBits) {
            const auto current = io.read(Enable);
            if (current == UINT32_MAX) return Result::RollbackFailed;
            const auto restored = current & ~enableBits;
            if (current != restored && !set(io, Enable, restored))
                return Result::RollbackFailed;
            enableBits = 0;
        }
        ok = restoreTimer(io, RenderIdle, renderIdle, failedTimer == RenderIdle) && ok;
        ok = restoreTimer(io, MediaIdle, mediaIdle, failedTimer == MediaIdle) && ok;
        return ok ? Result::Restored : Result::RollbackFailed;
    }

    template <typename IO>
    Result apply(IO &io) {
        if (inhibited) return Result::Unavailable;
        const auto rc = io.read(RCControl);
        if (rc == UINT32_MAX || (rc & HostRC6) != HostRC6) return Result::Unavailable;

        uint32_t fuses[5];
        for (unsigned i = 0; i < 5; ++i) fuses[i] = io.read(Fuses[i]);
        XELP::GTResources resources;
        if (!XELP::decodeMobileGT(fuses, resources)) return Result::Unavailable;

        // i915 gen11_rc6_enable: render, media, sampler and HCP/MFX only for
        // each physically present VCS. Fuse bits name physical instances.
        uint32_t mask = 7;
        const auto vcs = ~fuses[4] & 0xFF;
        for (unsigned i = 0; i < 8; ++i)
            if (vcs & (1U << i)) mask |= 3U << (3 + 2 * i);

        const auto media = io.read(MediaIdle);
        const auto render = io.read(RenderIdle);
        const auto enable = io.read(Enable);
        if (media == UINT32_MAX || render == UINT32_MAX || enable == UINT32_MAX)
            return Result::Unavailable;
        const auto add = mask & ~enable;
        if (!add && media && render) return Result::Unchanged;

        if (!media) {
            mediaIdle = true;
            if (!set(io, MediaIdle, IdleTicks)) return fail(io, MediaIdle);
        }
        if (!render) {
            renderIdle = true;
            if (!set(io, RenderIdle, IdleTicks)) return fail(io, RenderIdle);
        }
        if (add) {
            enableBits |= add;
            if (!set(io, Enable, enable | add)) return fail(io);
        }
        return Result::Applied;
    }

private:
    template <typename IO>
    static bool set(IO &io, uint32_t reg, uint32_t value) {
        io.write(reg, value);
        return io.read(reg) == value;
    }

    template <typename IO>
    static bool restoreTimer(IO &io, uint32_t reg, bool &owned, bool failed) {
        if (!owned) return true;
        const auto current = io.read(reg);
        if (current == UINT32_MAX || (current && (failed || current == IdleTicks) && !set(io, reg, 0))) return false;
        owned = false;
        return true;
    }

    template <typename IO>
    Result fail(IO &io, uint32_t failedTimer = 0) {
        inhibited = true;
        return rollback(io, failedTimer) == Result::Restored ? Result::WriteFailed : Result::RollbackFailed;
    }
};
}

#endif
