// SPDX-License-Identifier: BSD-2-Clause
#include "kern_wxge_surface_pitch_receipt.hpp"
#include <array>
#include <cassert>
#include <cstring>

using namespace WXGESurfacePitch;

int main() {
    constexpr auto build = "0123456789012345678901234567890123456789";
    const auto active = encode(true, State::RouteInstalled, 0x46A38086, Configuration::Release, build);
    const std::array<uint8_t, 20> activePrefix {
        1, 0, 0, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0x86, 0x80, 0xA3, 0x46, 2, 0, 0, 0
    };
    assert(std::strcmp(Property, "WhateverXeEnhancedSurfacePitchV1") == 0);
    assert(sizeof(active.bytes) == 60);
    assert(std::memcmp(active.bytes, activePrefix.data(), activePrefix.size()) == 0);
    assert(std::memcmp(active.bytes + activePrefix.size(), build, 40) == 0);

    const auto inactive = encode(false, State::Inactive, 0, Configuration::Debug, "");
    const std::array<uint8_t, 60> inactiveWire {
        1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0
    };
    assert(std::memcmp(inactive.bytes, inactiveWire.data(), inactiveWire.size()) == 0);

    const auto pending = encode(true, bootState(true), 0, Configuration::Debug, "invalid");
    assert(pending.bytes[4] == 1);
    assert(pending.bytes[8] == 1);
    assert(std::memcmp(pending.bytes + 20, inactiveWire.data() + 20, 40) == 0);

    assert(bootState(false) == State::Inactive);
    assert(routeState(false, RouteResult::Unavailable) == State::Incompatible);
    assert(routeState(true, RouteResult::Unavailable) == State::RouteUnavailable);
    assert(routeState(true, RouteResult::Installed) == State::RouteInstalled);
    assert(routeState(true, RouteResult::RollbackFailed) == State::RollbackFailed);
}
