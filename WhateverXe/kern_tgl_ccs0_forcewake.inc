// Tahoe Graphics 0.4.6 diagnostic dispatch (upstream WhateverXe issue #298).
namespace TGLCCS0ForceWake {
enum class Status {Unavailable, Installed, RollbackFailed};

template <typename Patcher>
Status install(Patcher &patcher, size_t index, uintptr_t image, size_t size, bool eligible) {
    constexpr uintptr_t entry = 0x2DBAC, dispatch = 0x2DBE9, tail = 0x2E3D1;
    constexpr uintptr_t epilogue = 0x2E438, table = 0x2E448, site = table + 4;
    constexpr uint8_t head[] {0x55,0x48,0x89,0xE5,0x41,0x57,0x41,0x56,
                              0x41,0x55,0x41,0x54,0x53,0x50,0x89,0xF3};
    constexpr uint8_t dispatchCode[] {0x31,0xC0,0x80,0xFB,0x05,0x0F,0x87,0x44,0x08,0,0,
        0xBB,0x04,0,0,0,0x48,0x8D,0x0D,0x48,0x08,0,0,0x4A,0x63,0x14,0xB1,0x48,0x01,0xCA,0xFF,0xE2};
    constexpr uint8_t readCode[] {0x49,0x8B,0x8C,0x24,0x40,0x12,0,0,
        0x4B,0x8D,0x94,0x2C,0xB8,0x16,0,0,0x31,0xF6,0x89,0xC0,0x8B,0x3C,0x01};
    constexpr uint8_t releaseCode[] {0x4C,0x89,0xE7,0x31,0xF6,0x89,0xDA,0xE8,0xF4,0xA7,0xFF,0xFF,0xB0,0x01};
    constexpr uint8_t returnCode[] {0x48,0x83,0xC4,0x08,0x5B,0x41,0x5C,0x41,
                                    0x5D,0x41,0x5E,0x41,0x5F,0x5D,0xC3,0x90};
    constexpr uint8_t destinations[] {0xC1,0xF7,0xFF,0xFF,0x89,0xFF,0xFF,0xFF,
        0xB0,0xF9,0xFF,0xFF,0xA2,0xFB,0xFF,0xFF,0xF0,0xFF,0xFF,0xFF,0x94,0xFD,0xFF,0xFF};
    constexpr uintptr_t resetCaller = 0x43958;
    constexpr uint8_t continueIfUnavailable[] {0xE8,0x4F,0xA2,0xFE,0xFF,0x84,0xC0,0x74,0x10};
    if (!eligible || !image || size < resetCaller + sizeof(continueIfUnavailable))
        return Status::Unavailable;
    const auto fn = patcher.template solveSymbol<uintptr_t>(index,
        "__ZN16IntelAccelerator17gatherKeyRingDataE10IGHwCsType", image, size);
    patcher.clearError();
    const auto matches = [image](uintptr_t offset, const uint8_t *bytes, size_t count) {
        return !memcmp(reinterpret_cast<const void *>(image + offset), bytes, count);
    };
    if (fn != image + entry || !matches(entry, head, sizeof(head)) ||
        !matches(dispatch, dispatchCode, sizeof(dispatchCode)) || !matches(tail, readCode, sizeof(readCode)) ||
        !matches(0x2E42A, releaseCode, sizeof(releaseCode)) || !matches(epilogue, returnCode, sizeof(returnCode)) ||
        !matches(table, destinations, sizeof(destinations)) ||
        !matches(resetCaller, continueIfUnavailable, sizeof(continueIfUnavailable)))
        return Status::Unavailable;

    // CCS0 reaches the common tail with zero CSB base and no wake lease. The
    // native unsupported-case return keeps that receipt unavailable. The high
    // three displacement bytes match, so only its low byte needs to change.
    uint8_t original = destinations[4], replacement = destinations[16];
    auto current = reinterpret_cast<const volatile uint8_t *>(image + site);
    patcher.routeBlock(image + site, &replacement, 1);
    const bool ready = patcher.getError() == Patcher::Error::NoError && *current == replacement;
    patcher.clearError();
    if (ready) return Status::Installed;
    if (*current != original) {
        patcher.routeBlock(image + site, &original, 1);
        patcher.clearError();
    }
    return *current == original ? Status::Unavailable : Status::RollbackFailed;
}
}
