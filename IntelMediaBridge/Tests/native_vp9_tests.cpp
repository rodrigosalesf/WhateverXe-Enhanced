// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaHAL/NativeVp9Decoder.hpp>
#include <cstdio>
#include <cstdlib>

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
// Test the production property parser, not a duplicated admission model.
namespace imb::hal::detail {
bool nativeVp9PCIIdentity(CFDictionaryRef, NativeVp9Device &) noexcept;
bool sameNativeVp9Device(const NativeVp9Device &, const NativeVp9Device &) noexcept;
}
namespace hal = imb::hal;
#define CHECK(expression) do { if (!(expression)) { \
    std::fprintf(stderr, "native_vp9_tests:%d: %s\n", __LINE__, #expression); \
    std::exit(1); } } while (false)

static void identityContract() {
    // Basis: WhateverXe's mobileDisplay13 policy admits physical 46A3 under
    // policy 46A3 or 9A49; adlnBootstrap publishes N97PhysicalIdentity as an
    // OSNumber from configRead32(0). These are CF snapshots, not live hardware
    // or simulated GPU execution. The real ancestor walk is observed below.
    auto properties = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CHECK(properties);
    const auto data32 = [properties](CFStringRef key, std::uint32_t value) {
        const std::uint8_t bytes[] {static_cast<std::uint8_t>(value),
            static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value >> 16),
            static_cast<std::uint8_t>(value >> 24)};
        auto data = CFDataCreate(kCFAllocatorDefault, bytes, sizeof(bytes));
        CHECK(data);
        CFDictionarySetValue(properties, key, data);
        CFRelease(data);
    };
    const auto report = [properties](std::int64_t value) {
        auto number = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &value);
        CHECK(number);
        CFDictionarySetValue(properties, CFSTR("N97PhysicalIdentity"), number);
        CFRelease(number);
    };
    hal::NativeVp9Device target {};
    const auto rejected = [&target](CFDictionaryRef values) {
        target = {9, 8, 7, 6, 5, 4};
        CHECK(!hal::detail::nativeVp9PCIIdentity(values, target));
        CHECK(!target.gpuRegistryID && !target.pciRegistryID && !target.vendorID &&
              !target.deviceID && !target.registryDeviceID && !target.whateverXeIdentity);
    };
    rejected(nullptr);
    rejected(properties);
    data32(CFSTR("vendor-id"), 0x8086);
    data32(CFSTR("device-id"), 0x46a3);
    data32(CFSTR("class-code"), 0x030000);
    CHECK(hal::detail::nativeVp9PCIIdentity(properties, target));
    CHECK(target.vendorID == 0x8086 && target.deviceID == 0x46a3 &&
          target.registryDeviceID == 0x46a3 && !target.whateverXeIdentity);
    data32(CFSTR("device-id"), 0x9a49);
    rejected(properties); // A native 9A49 by itself is not the Acer target.
    report(0x46a38086);
    CHECK(hal::detail::nativeVp9PCIIdentity(properties, target));
    CHECK(target.deviceID == 0x46a3 && target.registryDeviceID == 0x9a49 &&
          target.whateverXeIdentity == 0x46a38086);
    CHECK(!target.gpuRegistryID && !target.pciRegistryID); // Properties grant no handles.
    data32(CFSTR("device-id"), 0x46a3);
    CHECK(hal::detail::nativeVp9PCIIdentity(properties, target));
    report(0x46a68086);
    rejected(properties); // A conflicting report overrides a matching policy ID.
    report(-1);
    rejected(properties);
    report(0x146a38086LL);
    rejected(properties);
    CFDictionarySetValue(properties, CFSTR("N97PhysicalIdentity"), kCFBooleanTrue);
    rejected(properties);
    data32(CFSTR("N97PhysicalIdentity"), 0x46a38086);
    rejected(properties); // The producer uses OSNumber, not arbitrary CFData.
    const double fractionalType = 0x46a38086;
    auto floating = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &fractionalType);
    CHECK(floating);
    CFDictionarySetValue(properties, CFSTR("N97PhysicalIdentity"), floating);
    CFRelease(floating);
    rejected(properties);
    report(0x46a38086);
    data32(CFSTR("device-id"), 0x9a48);
    rejected(properties); // Not a policy admitted by the producer's ADL-P contract.
    data32(CFSTR("device-id"), 0x9a49);
    data32(CFSTR("vendor-id"), 0x1002);
    rejected(properties);
    data32(CFSTR("vendor-id"), 0x8086);
    data32(CFSTR("class-code"), 0x020000);
    rejected(properties);
    data32(CFSTR("class-code"), 0x030200);
    CHECK(hal::detail::nativeVp9PCIIdentity(properties, target));
    const std::uint8_t truncated[] {0x49, 0x9a};
    auto shortID = CFDataCreate(kCFAllocatorDefault, truncated, sizeof(truncated));
    CHECK(shortID);
    CFDictionarySetValue(properties, CFSTR("device-id"), shortID);
    CFRelease(shortID);
    rejected(properties);
    CFDictionarySetValue(properties, CFSTR("device-id"), CFSTR("9a49"));
    rejected(properties);
    data32(CFSTR("device-id"), 0x9a49);
    // A property on another node must not be merged into this node's evidence.
    auto otherNode = CFDictionaryCreateCopy(kCFAllocatorDefault, properties);
    CHECK(otherNode);
    CFDictionaryRemoveValue(properties, CFSTR("N97PhysicalIdentity"));
    CFDictionarySetValue(properties, CFSTR("another-registry-node"), otherNode);
    CFRelease(otherNode);
    rejected(properties);
    CFRelease(properties);
}

static void identityLifetimeContract() {
    // The same production equality check is used before submission and after
    // callback. A changed report with unchanged registry IDs must still fail.
    // These value checks do not simulate a callback or GPU operation.
    const hal::NativeVp9Device original {31, 72, 0x8086, 0x46a3, 0x9a49, 0x46a38086};
    auto current = original;
    CHECK(hal::detail::sameNativeVp9Device(current, original));
    current.registryDeviceID = 0x46a3;
    CHECK(!hal::detail::sameNativeVp9Device(current, original));
    current = original; current.whateverXeIdentity = 0;
    CHECK(!hal::detail::sameNativeVp9Device(current, original));
    current = original; ++current.gpuRegistryID;
    CHECK(!hal::detail::sameNativeVp9Device(current, original));
    current = original; ++current.pciRegistryID;
    CHECK(!hal::detail::sameNativeVp9Device(current, original));
    current = original; current.vendorID = 0x1002;
    CHECK(!hal::detail::sameNativeVp9Device(current, original));
    current = original; current.deviceID = 0x46a6;
    CHECK(!hal::detail::sameNativeVp9Device(current, original));
}

int main() {
    identityContract();
    identityLifetimeContract();
    hal::NativeVp9Decoder decoder;
    hal::NativeVp9Frame frame;
    CHECK(!decoder.isOpen() && !frame);
    CHECK(decoder.open(0, 1080, false).error == hal::NativeVp9Error::InvalidArgument);
    CHECK(decoder.open(3841, 2160, false).error == hal::NativeVp9Error::InvalidArgument);
    CHECK(decoder.open(32, 24, false, 7).error == hal::NativeVp9Error::InvalidArgument);
    CHECK(decoder.flush().error == hal::NativeVp9Error::InvalidState);
    CHECK(decoder.seek().error == hal::NativeVp9Error::InvalidState);
    CHECK(decoder.endOfStream().error == hal::NativeVp9Error::InvalidState);
    CHECK(decoder.decode({}, 1, 0, 30, frame).error == hal::NativeVp9Error::InvalidArgument);
    const std::uint8_t malformed[] {0};
    CHECK(decoder.decode({malformed, sizeof(malformed)}, 1, 0, 30, frame).error ==
          hal::NativeVp9Error::InvalidState);
    CHECK(!frame && frame.completion().operationID == 0);

    // The following is a REAL read-only registry observation, not injected
    // hardware. An absent target is recorded as unavailable, never as a frame.
    hal::NativeVp9Device device {};
    const auto observed = hal::NativeVp9Decoder::probeTarget(device);
    if (observed) {
        CHECK(device.vendorID == 0x8086 && device.deviceID == 0x46a3);
        CHECK(device.gpuRegistryID && device.pciRegistryID);
        CHECK((device.registryDeviceID == 0x46a3 && !device.whateverXeIdentity) ||
              ((device.registryDeviceID == 0x46a3 || device.registryDeviceID == 0x9a49) &&
               device.whateverXeIdentity == 0x46a38086));
        // No session or compressed submission is opened automatically by this
        // unit test, even if run on the user's target. Hardware qualification
        // belongs to the explicit dext-authorized decode client.
        std::printf("native target observed: gpu=%llu pci=%llu policy=%04x source=%s; "
            "identity NOT ATTESTED; decode NOT RUN\n",
            static_cast<unsigned long long>(device.gpuRegistryID),
            static_cast<unsigned long long>(device.pciRegistryID), device.registryDeviceID,
            device.whateverXeIdentity ? "WhateverXe.N97PhysicalIdentity" : "IORegistry.device-id");
    } else {
        CHECK(!device.gpuRegistryID && !device.pciRegistryID);
        CHECK(observed.error == hal::NativeVp9Error::TargetUnavailable ||
              observed.error == hal::NativeVp9Error::AmbiguousTarget ||
              observed.error == hal::NativeVp9Error::AllocationFailed);
        std::printf("native target probe: %s (OSStatus %d); decode NOT RUN\n",
            hal::nativeVp9ErrorName(observed.error), observed.osStatus);
    }
    decoder.close();
    decoder.close();
    CHECK(!decoder.isOpen() && decoder.device().gpuRegistryID == 0);
    std::puts("PASS: native API admission/lifecycle, PCI property contract and real target discovery; no decode performed");
}
#else
#error "native_vp9_tests requires the macOS SDK and real CoreMedia/VideoToolbox/IOKit"
#endif
