// Derived from moliyu's hardware-verified sideband correction in
// b00t0x/WhateverXe#235 (comment 7506029912).
namespace TGLH264SurfacePitch {

constexpr auto CommandSymbol = "__ZN19IGAccelVideoContext29patch_codechal_command_bufferER24IOAccelCommandStreamInfoPj";
constexpr uintptr_t CommandOffset = 0x77A6E;
constexpr uintptr_t StoreOffset = 0x77D13;
constexpr uintptr_t ResumeOffset = 0x77D21;
constexpr size_t RequiredSize = 0x77E40;

enum class Status {Unavailable, Installed, RollbackFailed};

// Registers and control flow of the pinned Tahoe accelerator donor.
constexpr uint8_t FirstRecordBounds[] {
    0x49, 0x8D, 0x4F, 0x18, 0x48, 0x39, 0xC1, 0x0F, 0x86, 0xC4, 0x00, 0x00,
    0x00,
};
constexpr uint8_t ResourceDispatch[] {
    0xFF, 0x93, 0x78, 0x0B, 0x00, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0x2B, 0x02,
    0x00, 0x00, 0x8B, 0x45, 0xD4, 0x85, 0xC0, 0x0F, 0x84, 0x2F, 0x02, 0x00,
    0x00, 0x41, 0x8B, 0x74, 0x24, 0xD8, 0x89, 0xF1, 0xD1, 0xE9, 0x83, 0xE1,
    0x07, 0xFF, 0xC9, 0x83, 0xF9, 0x05, 0x77, 0x4C, 0x48, 0x8D, 0x15, 0x23,
    0x02, 0x00, 0x00, 0x48, 0x63, 0x0C, 0x8A, 0x48, 0x01, 0xD1, 0xFF, 0xE1,
};
constexpr uint8_t PitchCase[] {
    0xFF, 0xC8, 0xEB, 0x7C,
};
constexpr uint8_t ShiftAndDestinationBounds[] {
    0x41, 0x8B, 0x74, 0x24, 0xD8, 0x85, 0xF6, 0x0F, 0x88, 0xA1, 0x00, 0x00,
    0x00, 0x89, 0xF1, 0xC1, 0xE9, 0x19, 0x80, 0xE1, 0x1F, 0x48, 0x89, 0xC2,
    0x48, 0xD3, 0xE2, 0x48, 0xD3, 0xE8, 0x0F, 0xBA, 0xE6, 0x1E, 0x48, 0x0F,
    0x43, 0xC2, 0xC1, 0xEE, 0x05, 0x81, 0xE6, 0xFF, 0xFF, 0x0F, 0x00, 0x48,
    0x8B, 0x4D, 0x90, 0x48, 0x8D, 0x0C, 0xB1, 0x4C, 0x39, 0xE9, 0x0F, 0x87,
    0x07, 0x01, 0x00, 0x00,
};
constexpr uint8_t NativeStore[] {
    0x41, 0x8B, 0x4C, 0x24, 0xE0, 0x01, 0xC1, 0x48, 0x8B, 0x55, 0xA8, 0x89,
    0x0C, 0xB2,
};
constexpr uint8_t StoreContinuation[] {
    0x41, 0x8B, 0x4C, 0x24, 0xD8, 0x89, 0xCA, 0xD1, 0xEA, 0x83, 0xE2, 0x07,
    0x83, 0xFA, 0x05, 0x77, 0x28, 0xBE, 0x31, 0x00, 0x00, 0x00, 0x0F, 0xA3,
    0xD6, 0x73, 0x1E, 0x41, 0x8B, 0x54, 0x24, 0xE0, 0x48, 0x01, 0xD0, 0x48,
    0xC1, 0xE8, 0x20, 0x48, 0xC1, 0xE9, 0x03, 0x81, 0xE1, 0xFC, 0xFF, 0x3F,
    0x00, 0x48, 0x8B, 0x55, 0xA8, 0x89, 0x44, 0x11, 0x04,
};
constexpr uint8_t NextRecordBounds[] {
    0x4D, 0x3B, 0xA6, 0x28, 0x06, 0x00, 0x00, 0x0F, 0x87, 0xB3, 0x00, 0x00,
    0x00, 0x41, 0x8B, 0x44, 0x24, 0xEC, 0x49, 0x83, 0xC4, 0x14, 0xA8, 0x01,
    0x48, 0x8B, 0x75, 0xC8, 0x0F, 0x85, 0x35, 0xFE, 0xFF, 0xFF, 0xE9, 0x56,
    0xFD, 0xFF, 0xFF,
};
constexpr uint8_t OpTable[] {
    0x2B, 0xFE, 0xFF, 0xFF, 0x2F, 0xFE, 0xFF, 0xFF, 0x3F, 0xFF, 0xFF, 0xFF,
    0xE6, 0xFD, 0xFF, 0xFF, 0xE6, 0xFD, 0xFF, 0xFF, 0x68, 0xFE, 0xFF, 0xFF,
};

// Published once during the kext-load callback, before replacing the store.
[[gnu::used, gnu::visibility("hidden")]]
uintptr_t resume asm("wexTGLH264PitchResume");

[[gnu::naked, gnu::used]] static void storeBridge() {
    asm volatile(
        "movl -0x20(%r12), %ecx\n"
        "movl -0x28(%r12), %edx\n"
        "andl $0x7e00000e, %edx\n" // bit 30 = right, 29:25 = shift, 3:1 = op
        "cmpl $0x06000002, %edx\n" // left shift by 3, patchOp 1
        "jne 1f\n"
        "andl $0xffe00007, %ecx\n" // already-clear MFX/PAK bases are unchanged
        "1: addl %eax, %ecx\n"
        "movq -0x58(%rbp), %rdx\n"
        "movl %ecx, (%rdx,%rsi,4)\n"
        "jmpq *wexTGLH264PitchResume(%rip)\n");
}

[[gnu::noinline]] static Status install(KernelPatcher &patcher, KernelPatcher::KextInfo *graphics,
                                        size_t index, uintptr_t address,
                                        size_t size, bool enabled, uint32_t physicalPCI) {
    if (!enabled || (physicalPCI != 0x46A38086 && physicalPCI != 0x46808086) ||
        !graphics || !address || size < RequiredSize || size > UINTPTR_MAX - address)
        return Status::Unavailable;

    const auto entry = patcher.solveSymbol(index, CommandSymbol, address, size);
    patcher.clearError();
    if (entry != address + CommandOffset)
        return Status::Unavailable;

    auto matches = [address](uintptr_t offset, const auto &bytes) {
        return memcmp(reinterpret_cast<const void *>(address + offset), bytes, sizeof(bytes)) == 0;
    };
    if (!matches(0x77AC6, FirstRecordBounds) || !matches(0x77BD2, ResourceDispatch) ||
        !matches(0x77C53, PitchCase) || !matches(0x77CD3, ShiftAndDestinationBounds) ||
        !matches(ResumeOffset, StoreContinuation) || !matches(0x77D5A, NextRecordBounds) ||
        !matches(0x77E28, OpTable))
        return Status::Unavailable;

    // The 14-byte indirect jump replaces exactly four complete instructions.
    uint8_t jump[sizeof(NativeStore)] {0xFF, 0x25, 0, 0, 0, 0};
    static_assert(sizeof(jump) == 6 + sizeof(uintptr_t));
    const auto bridge = reinterpret_cast<uintptr_t>(storeBridge);
    memcpy(jump + 6, &bridge, sizeof(bridge));
    const auto continuation = address + ResumeOffset;
    if (resume) {
        if (resume != continuation)
            return Status::Unavailable;
        return matches(StoreOffset, jump) ? Status::Installed : Status::RollbackFailed;
    }
    if (!matches(StoreOffset, NativeStore))
        return Status::Unavailable;

    // Reuse Lilu's kernel-write protection handling during kext load. The
    // bridge follows native input/output bounds and uses a local copy of base_dw.
    // EDX is dead until the overwritten native reload, and ADD restores flags.
    resume = continuation;
    patcher.routeBlock(address + StoreOffset, jump, sizeof(jump));
    const auto applied = patcher.getError() == KernelPatcher::Error::NoError;
    patcher.clearError();
    if (applied && matches(StoreOffset, jump))
        return Status::Installed;

    // A failed route can leave a prefix of the jump behind. Restore only our
    // original/replacement bytes and match the current snapshot under Lilu's
    // writer lock. One bounded retry recovers a partial first restoration;
    // foreign changes are never overwritten to make admission succeed.
    auto *const site = reinterpret_cast<uint8_t *>(address + StoreOffset);
    uint8_t observed[sizeof(NativeStore)] {};
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        memcpy(observed, site, sizeof(observed));
        if (!memcmp(observed, NativeStore, sizeof(observed)))
            break;
        for (size_t i = 0; i < sizeof(observed); ++i)
            if (observed[i] != NativeStore[i] && observed[i] != jump[i])
                return Status::RollbackFailed;
        KernelPatcher::LookupPatch patch {graphics, observed, NativeStore, sizeof(observed), 1};
        patcher.applyLookupPatch(&patch, site, sizeof(observed) + 1);
        patcher.clearError();
    }
    if (!matches(StoreOffset, NativeStore))
        return Status::RollbackFailed;
    resume = 0;
    return Status::Unavailable;
}

} // namespace TGLH264SurfacePitch
