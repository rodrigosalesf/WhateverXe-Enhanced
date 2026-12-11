// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <IntelMediaCore/Bitstream.hpp>
#include <IntelMediaSurface/Surface.hpp>
#include <cstddef>
#include <cstdint>

#if defined(__APPLE__)
#include <memory>

namespace imb::hal {

// A public VideoToolbox backend. This is not an iHD/MOS GPU submission backend.
enum class NativeVp9Error : std::uint32_t {
    None, InvalidArgument, InvalidState, TargetUnavailable, AmbiguousTarget,
    AllocationFailed, HardwareUnavailable, BindingUnavailable, WrongGPU,
    InvalidBitstream, UnsupportedStream, NeedKeyFrame, ConfigurationChanged,
    NativeFailure, CallbackMismatch, FrameDropped, NoOutput, InvalidSurface,
    ExportLimit, EndOfStream,
};

struct NativeVp9Result {
    NativeVp9Error error = NativeVp9Error::None;
    std::int32_t osStatus = 0;
    core::Result syntax = core::Result::ok;
    explicit operator bool() const noexcept { return error == NativeVp9Error::None; }
};
const char *nativeVp9ErrorName(NativeVp9Error error) noexcept;

struct NativeVp9Device {
    std::uint64_t gpuRegistryID = 0;
    std::uint64_t pciRegistryID = 0;
    // Selected target identity, supported by the registry properties below.
    // Neither registry observation nor a WhateverXe property is attestation.
    std::uint32_t vendorID = 0;
    std::uint32_t deviceID = 0;
    std::uint32_t registryDeviceID = 0; // device-id may select a donor policy.
    std::uint32_t whateverXeIdentity = 0; // N97PhysicalIdentity, or zero if absent.
};

struct NativeVp9Completion {
    std::uint64_t operationID = 0;
    std::uint64_t frameID = 0;
    std::uint64_t gpuRegistryID = 0;
    std::int64_t presentationValue = 0;
    std::int32_t presentationTimescale = 0;
    std::int32_t callbackStatus = 0;
    std::uint32_t callbackFlags = 0;
    bool hardwareSelected = false;
};

struct NativeVp9ExportBudget;
class NativeVp9Decoder;

// Retains the actual completed native output, with bounded library export leases.
// One decoder's lease budget persists across close/open and seek.
// A caller that independently retains pixels().native() owns that extra lifetime.
class NativeVp9Frame final {
public:
    NativeVp9Frame() noexcept = default;
    ~NativeVp9Frame();
    NativeVp9Frame(NativeVp9Frame &&other) noexcept;
    NativeVp9Frame &operator=(NativeVp9Frame &&other) noexcept;
    NativeVp9Frame(const NativeVp9Frame &) = delete;
    NativeVp9Frame &operator=(const NativeVp9Frame &) = delete;
    void reset() noexcept;
    explicit operator bool() const noexcept { return bool(pixels_); }
    const surface::PixelBuffer &pixels() const noexcept { return pixels_; }
    const NativeVp9Completion &completion() const noexcept { return completion_; }
private:
    friend class NativeVp9Decoder;
    surface::PixelBuffer pixels_;
    NativeVp9Completion completion_ {};
    NativeVp9ExportBudget *budget_ = nullptr;
};

// macOS-only; callers serialize methods on one instance. Never linked into a dext.
// The product client separately requires its authorized dext PREPARE operation.
// This class also validates the complete uncompressed VP9 header/tile envelope
// itself before passing the compressed frame to the OS decoder.
class NativeVp9Decoder final {
public:
    NativeVp9Decoder() noexcept;
    ~NativeVp9Decoder();
    NativeVp9Decoder(const NativeVp9Decoder &) = delete;
    NativeVp9Decoder &operator=(const NativeVp9Decoder &) = delete;
    static NativeVp9Result probeTarget(NativeVp9Device &output) noexcept;
    NativeVp9Result open(std::uint32_t width, std::uint32_t height, bool fullRange,
                         std::uint8_t colorSpace = 0) noexcept;
    // One complete, visible VP9 frame per call. Hidden frames are explicitly
    // unsupported; split superframes before this call. Decode flags are zero:
    // documented synchronous callback/completion, one operation in flight.
    // frameID and rational presentation timestamps must increase after each
    // completed frame. Seek/open start a new stream and reset this ordering.
    NativeVp9Result decode(core::ByteView packet, std::uint64_t frameID,
                           std::int64_t presentationValue, std::int32_t timescale,
                           NativeVp9Frame &output) noexcept;
    // Drain retains references. Seek recreates the native session and resets
    // syntax references. EOS drains and rejects further work until seek/open.
    NativeVp9Result flush() noexcept;
    NativeVp9Result seek() noexcept;
    NativeVp9Result endOfStream() noexcept;
    void close() noexcept;
    bool isOpen() const noexcept;
    NativeVp9Device device() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    NativeVp9ExportBudget *budget_ = nullptr; // Decoder lifetime, not session lifetime.
    std::uint64_t nextOperationID_ = 1;
};

} // namespace imb::hal
#endif
