// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaHAL/NativeVp9Decoder.hpp>
#include <cstdio>
#include <cstdlib>

#if defined(__APPLE__)
namespace hal = imb::hal;
#define CHECK(expression) do { if (!(expression)) { \
    std::fprintf(stderr, "native_vp9_tests:%d: %s\n", __LINE__, #expression); \
    std::exit(1); } } while (false)

int main() {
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
        // No session or compressed submission is opened automatically by this
        // unit test, even if run on the user's target. Hardware qualification
        // belongs to the explicit dext-authorized decode client.
        std::printf("native target observed: gpu=%llu pci=%llu; decode NOT RUN\n",
            static_cast<unsigned long long>(device.gpuRegistryID),
            static_cast<unsigned long long>(device.pciRegistryID));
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
    std::puts("PASS: native API admission/lifecycle and real target discovery; no decode performed");
}
#else
#error "native_vp9_tests requires the macOS SDK and real CoreMedia/VideoToolbox/IOKit"
#endif
