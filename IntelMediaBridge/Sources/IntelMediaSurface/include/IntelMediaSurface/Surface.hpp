// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace imb::surface {

enum class PixelFormat : std::uint32_t { NV12 = 1, P010 = 2 };

enum class Error : std::uint32_t {
    None = 0,
    InvalidArgument,
    UnsupportedFormat,
    ArithmeticOverflow,
    InvalidLayout,
    AllocationFailed,
    BudgetExceeded,
    PoolExhausted,
    SurfaceUnavailable,
    LockFailed,
    InvalidState,
};

constexpr std::uint32_t MaxWidth = 3840;
constexpr std::uint32_t MaxHeight = 2160;
constexpr std::uint32_t MaxPoolCapacity = 32;
constexpr std::uint64_t MaxPoolBytes = 512ULL * 1024 * 1024;

struct PlaneLayout {
    std::uint32_t width = 0;       // Chroma width counts interleaved UV pairs.
    std::uint32_t height = 0;
    std::uint64_t rowBytes = 0;    // Active bytes, excluding row padding.
    std::uint64_t bytesPerRow = 0;
    std::uint64_t offset = 0;
    std::uint64_t storageBytes = 0;
};

struct Layout {
    PixelFormat format = PixelFormat::NV12;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::array<PlaneLayout, 2> planes {};
    std::uint64_t allocationBytes = 0;
};

// A CPU-linear layout only. It does not describe an Intel tiled/compressed
// allocation and must never be supplied as a GPU virtual address mapping.
// On error, output is cleared. Alignment must be a power of two <= 4096.
Error makeLinearLayout(PixelFormat format, std::uint32_t width, std::uint32_t height,
                       std::uint32_t strideAlignment, std::uint32_t planeAlignment,
                       Layout &output) noexcept;
Error validateLayout(const Layout &layout) noexcept;
const char *errorName(Error error) noexcept;

struct ConstPlaneView {
    const std::uint8_t *data = nullptr;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t bytesPerRow = 0;
    std::uint64_t accessibleBytes = 0;
};

// CRC-32C (Castagnoli), in plane order: all active Y rows, then UV rows.
// Padding is excluded. P010 includes the exact stored little-endian samples;
// references must be converted to P010 before comparison. This is a content
// checksum, not an authenticity primitive or evidence of GPU execution.
Error activeRowCRC32C(const Layout &layout,
                     const std::array<ConstPlaneView, 2> &views,
                     std::uint32_t &checksum) noexcept;

} // namespace imb::surface

#if defined(__APPLE__)
#include <CoreVideo/CoreVideo.h>
#include <memory>

namespace imb::surface {

struct PoolConfig {
    PixelFormat format = PixelFormat::NV12;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t requestedCapacity = 8;
    std::uint64_t byteBudget = 256ULL * 1024 * 1024;
    std::uint32_t strideAlignment = 64;
};

class ReadLock;

// Owns one CoreVideo reference. Native consumers may retain the borrowed
// buffer; CVPixelBufferPool will not reuse it until those references expire.
// CPU access is exclusively through ReadLock or CoreVideo's lock protocol.
class PixelBuffer final {
public:
    PixelBuffer() noexcept = default;
    ~PixelBuffer();
    PixelBuffer(PixelBuffer &&other) noexcept;
    PixelBuffer &operator=(PixelBuffer &&other) noexcept;
    PixelBuffer(const PixelBuffer &) = delete;
    PixelBuffer &operator=(const PixelBuffer &) = delete;
    // Retain a buffer returned by a completed native decoder operation. The
    // caller establishes completion; this checks IOSurface storage/layout and
    // ownership only. It does not import a surface into a GPU or issue a fence.
    // NV12 accepts native video/full-range variants. Output must be empty.
    static Error retainCompleted(CVPixelBufferRef buffer, PixelFormat format,
                                 PixelBuffer &output) noexcept;
    void reset() noexcept;
    CVPixelBufferRef native() const noexcept { return buffer_; }
    const Layout &layout() const noexcept { return layout_; }
    explicit operator bool() const noexcept { return buffer_ != nullptr; }
private:
    friend class PixelBufferPool;
    CVPixelBufferRef buffer_ = nullptr;
    Layout layout_ {};
};

class PixelBufferPool final {
public:
    static Error create(const PoolConfig &config,
                        std::unique_ptr<PixelBufferPool> &output) noexcept;
    ~PixelBufferPool();
    PixelBufferPool(const PixelBufferPool &) = delete;
    PixelBufferPool &operator=(const PixelBufferPool &) = delete;
    // Nonblocking. Exhaustion is explicit. The CoreVideo allocation threshold
    // applies even when a renderer retains a returned buffer independently.
    // Calls on one pool must be serialized by its owning session/queue.
    Error acquire(PixelBuffer &output) noexcept;
    std::uint32_t capacity() const noexcept;
    std::uint64_t bytesPerBuffer() const noexcept;
    std::uint64_t maximumAllocationBytes() const noexcept;
private:
    struct Impl;
    explicit PixelBufferPool(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

class ReadLock final {
public:
    ReadLock() noexcept = default;
    ~ReadLock();
    ReadLock(const ReadLock &) = delete;
    ReadLock &operator=(const ReadLock &) = delete;
    // Retains the pixel buffer until unlock; destroying the originating
    // PixelBuffer while this lock is alive cannot recycle its allocation.
    Error lock(const PixelBuffer &buffer) noexcept;
    void unlock() noexcept;
    const std::array<ConstPlaneView, 2> &planes() const noexcept { return planes_; }
    Error checksum(std::uint32_t &output) const noexcept;
private:
    CVPixelBufferRef buffer_ = nullptr;
    Layout layout_ {};
    std::array<ConstPlaneView, 2> planes_ {};
};

} // namespace imb::surface
#endif
