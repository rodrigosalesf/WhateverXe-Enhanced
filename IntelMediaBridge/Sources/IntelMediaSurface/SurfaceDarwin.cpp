// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaSurface/Surface.hpp>

#if defined(__APPLE__)
#include <IOSurface/IOSurface.h>
#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace imb::surface {
namespace {
template <typename T> struct ScopedCF {
    T value = nullptr;
    ~ScopedCF() { if (value) CFRelease(value); }
    ScopedCF() noexcept = default;
    ScopedCF(const ScopedCF &) = delete;
    ScopedCF &operator=(const ScopedCF &) = delete;
};

bool setNumber(CFMutableDictionaryRef dictionary, CFStringRef key, std::int64_t value) {
    ScopedCF<CFNumberRef> number;
    number.value = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &value);
    if (!number.value) return false;
    CFDictionarySetValue(dictionary, key, number.value);
    return true;
}

CFMutableDictionaryRef dictionary() {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
                                     &kCFTypeDictionaryKeyCallBacks,
                                     &kCFTypeDictionaryValueCallBacks);
}

OSType nativeFormat(PixelFormat format) noexcept {
    switch (format) {
        case PixelFormat::NV12: return kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
        case PixelFormat::P010: return kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange;
    }
    return 0;
}

Error cvError(CVReturn result) noexcept {
    if (result == kCVReturnWouldExceedAllocationThreshold) return Error::PoolExhausted;
    if (result == kCVReturnAllocationFailed) return Error::AllocationFailed;
    return Error::SurfaceUnavailable;
}

struct ScopedReadLock {
    CVPixelBufferRef buffer = nullptr;
    ~ScopedReadLock() { unlock(); }
    ScopedReadLock() noexcept = default;
    ScopedReadLock(const ScopedReadLock &) = delete;
    ScopedReadLock &operator=(const ScopedReadLock &) = delete;
    CVReturn unlock() noexcept {
        const auto locked = std::exchange(buffer, nullptr);
        return locked ? CVPixelBufferUnlockBaseAddress(locked, kCVPixelBufferLock_ReadOnly)
                      : kCVReturnSuccess;
    }
};

Error inspect(CVPixelBufferRef buffer, PixelFormat format, Layout &output,
              bool allowFullRange = false) noexcept {
    output = {};
    if (!buffer) return Error::InvalidArgument;
    const auto actualFormat = CVPixelBufferGetPixelFormatType(buffer);
    const bool acceptedFormat = actualFormat == nativeFormat(format) ||
        (allowFullRange && format == PixelFormat::NV12 &&
         actualFormat == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange);
    if (!acceptedFormat ||
        CVPixelBufferGetPlaneCount(buffer) != 2) return Error::InvalidLayout;
    const auto width = CVPixelBufferGetWidth(buffer);
    const auto height = CVPixelBufferGetHeight(buffer);
    if (!width || !height || width > MaxWidth || height > MaxHeight) return Error::InvalidLayout;
    const auto surface = CVPixelBufferGetIOSurface(buffer);
    if (!surface || IOSurfaceGetPlaneCount(surface) != 2 ||
        IOSurfaceGetPixelFormat(surface) != actualFormat ||
        IOSurfaceGetWidth(surface) != width || IOSurfaceGetHeight(surface) != height)
        return Error::SurfaceUnavailable;
    Layout candidate {};
    candidate.width = static_cast<std::uint32_t>(width);
    candidate.height = static_cast<std::uint32_t>(height);
    candidate.format = format;
    candidate.allocationBytes = IOSurfaceGetAllocSize(surface);
    ScopedReadLock access;
    if (CVPixelBufferLockBaseAddress(buffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
        return Error::LockFailed;
    access.buffer = buffer;
    // The public SDK has no IOSurfaceGetOffsetOfPlane. Derive each offset
    // from its actual locked mapping, never from a guessed pitch/height sum.
    // The planar CVPixelBuffer base may be a descriptor; use IOSurface's base.
    const auto base = reinterpret_cast<std::uintptr_t>(IOSurfaceGetBaseAddress(surface));
    if (!base) return Error::SurfaceUnavailable;
    if (candidate.allocationBytes > std::numeric_limits<std::uintptr_t>::max() - base)
        return Error::ArithmeticOverflow;
    const std::uint64_t componentBytes = format == PixelFormat::NV12 ? 1 : 2;
    for (std::size_t index = 0; index < candidate.planes.size(); ++index) {
        auto &plane = candidate.planes[index];
        const auto planeWidth = CVPixelBufferGetWidthOfPlane(buffer, index);
        const auto planeHeight = CVPixelBufferGetHeightOfPlane(buffer, index);
        if (planeWidth > MaxWidth || planeHeight > MaxHeight ||
            planeWidth != IOSurfaceGetWidthOfPlane(surface, index) ||
            planeHeight != IOSurfaceGetHeightOfPlane(surface, index) ||
            CVPixelBufferGetBytesPerRowOfPlane(buffer, index) !=
                IOSurfaceGetBytesPerRowOfPlane(surface, index)) return Error::InvalidLayout;
        plane.width = static_cast<std::uint32_t>(planeWidth);
        plane.height = static_cast<std::uint32_t>(planeHeight);
        plane.rowBytes = planeWidth * componentBytes * (index + 1);
        plane.bytesPerRow = CVPixelBufferGetBytesPerRowOfPlane(buffer, index);
        const auto *surfacePlane = IOSurfaceGetBaseAddressOfPlane(surface, index);
        const auto *pixelPlane = CVPixelBufferGetBaseAddressOfPlane(buffer, index);
        const auto address = reinterpret_cast<std::uintptr_t>(surfacePlane);
        if (!surfacePlane || pixelPlane != surfacePlane || address < base ||
            address - base >= candidate.allocationBytes) return Error::InvalidLayout;
        plane.offset = address - base;
        if (planeHeight && plane.bytesPerRow >
            std::numeric_limits<std::uint64_t>::max() / planeHeight)
            return Error::ArithmeticOverflow;
        plane.storageBytes = plane.bytesPerRow * planeHeight;
    }
    const auto result = validateLayout(candidate);
    if (result != Error::None) return result;
    if (access.unlock() != kCVReturnSuccess) return Error::LockFailed;
    output = candidate;
    return Error::None;
}

bool sameLayout(const Layout &a, const Layout &b) noexcept {
    if (a.width != b.width || a.height != b.height || a.format != b.format ||
        a.allocationBytes != b.allocationBytes) return false;
    for (std::size_t i = 0; i < a.planes.size(); ++i) {
        const auto &x = a.planes[i];
        const auto &y = b.planes[i];
        if (x.width != y.width || x.height != y.height || x.rowBytes != y.rowBytes ||
            x.bytesPerRow != y.bytesPerRow || x.offset != y.offset ||
            x.storageBytes != y.storageBytes) return false;
    }
    return true;
}

struct WarmBuffers {
    std::array<CVPixelBufferRef, MaxPoolCapacity> values {};
    ~WarmBuffers() {
        for (auto value : values) if (value) CVPixelBufferRelease(value);
    }
};
} // namespace

struct PixelBufferPool::Impl {
    CVPixelBufferPoolRef pool = nullptr;
    CFMutableDictionaryRef threshold = nullptr;
    Layout expected {};
    std::uint32_t capacity = 0;
    ~Impl() {
        if (threshold) CFRelease(threshold);
        if (pool) CVPixelBufferPoolRelease(pool);
    }
};

PixelBuffer::~PixelBuffer() { reset(); }
PixelBuffer::PixelBuffer(PixelBuffer &&other) noexcept
    : buffer_(std::exchange(other.buffer_, nullptr)), layout_(other.layout_) {
    other.layout_ = {};
}
PixelBuffer &PixelBuffer::operator=(PixelBuffer &&other) noexcept {
    if (this != &other) {
        reset();
        buffer_ = std::exchange(other.buffer_, nullptr);
        layout_ = other.layout_;
        other.layout_ = {};
    }
    return *this;
}
void PixelBuffer::reset() noexcept {
    if (buffer_) CVPixelBufferRelease(buffer_);
    buffer_ = nullptr;
    layout_ = {};
}

Error PixelBuffer::retainCompleted(CVPixelBufferRef buffer, PixelFormat format,
                                   PixelBuffer &output) noexcept {
    if (output) return Error::InvalidState;
    if (!buffer) return Error::InvalidArgument;
    const auto retained = CVPixelBufferRetain(buffer);
    Layout layout {};
    const auto result = inspect(retained, format, layout, true);
    if (result != Error::None) {
        CVPixelBufferRelease(retained);
        return result;
    }
    output.buffer_ = retained;
    output.layout_ = layout;
    return Error::None;
}

PixelBufferPool::PixelBufferPool(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
PixelBufferPool::~PixelBufferPool() = default;

Error PixelBufferPool::create(const PoolConfig &config,
                              std::unique_ptr<PixelBufferPool> &output) noexcept {
    // A caller must deliberately retire an existing pool before replacement.
    if (output) return Error::InvalidState;
    Layout requested {};
    const auto geometry = makeLinearLayout(config.format, config.width, config.height,
                                           config.strideAlignment, 1, requested);
    if (geometry != Error::None) return geometry;
    if (!config.requestedCapacity || config.requestedCapacity > MaxPoolCapacity ||
        !config.byteBudget || config.byteBudget > MaxPoolBytes) return Error::InvalidArgument;
    if (requested.allocationBytes > config.byteBudget) return Error::BudgetExceeded;

    std::unique_ptr<Impl> state(new (std::nothrow) Impl);
    if (!state) return Error::AllocationFailed;
    ScopedCF<CFMutableDictionaryRef> attributes, surfaceProperties;
    attributes.value = dictionary();
    surfaceProperties.value = dictionary();
    state->threshold = dictionary();
    if (!attributes.value || !surfaceProperties.value || !state->threshold)
        return Error::AllocationFailed;
    if (!setNumber(attributes.value, kCVPixelBufferPixelFormatTypeKey, nativeFormat(config.format)) ||
        !setNumber(attributes.value, kCVPixelBufferWidthKey, config.width) ||
        !setNumber(attributes.value, kCVPixelBufferHeightKey, config.height) ||
        !setNumber(attributes.value, kCVPixelBufferBytesPerRowAlignmentKey, config.strideAlignment) ||
        !setNumber(state->threshold, kCVPixelBufferPoolAllocationThresholdKey, 1))
        return Error::AllocationFailed;
    CFDictionarySetValue(attributes.value, kCVPixelBufferIOSurfacePropertiesKey,
                         surfaceProperties.value);
    auto result = CVPixelBufferPoolCreate(kCFAllocatorDefault, nullptr, attributes.value, &state->pool);
    if (result != kCVReturnSuccess || !state->pool)
        return result == kCVReturnSuccess ? Error::AllocationFailed : cvError(result);

    // Establish actual native allocation size before deciding the capacity.
    // Formula-derived pitch is never substituted for IOSurface's allocation.
    WarmBuffers warm;
    result = CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(
        kCFAllocatorDefault, state->pool, state->threshold, &warm.values[0]);
    if (result != kCVReturnSuccess) return cvError(result);
    auto error = inspect(warm.values[0], config.format, state->expected);
    if (error != Error::None) return error;
    if (state->expected.width != config.width || state->expected.height != config.height)
        return Error::InvalidLayout;
    if (state->expected.allocationBytes > config.byteBudget) return Error::BudgetExceeded;
    state->capacity = static_cast<std::uint32_t>(std::min<std::uint64_t>(
        config.requestedCapacity, config.byteBudget / state->expected.allocationBytes));
    if (!setNumber(state->threshold, kCVPixelBufferPoolAllocationThresholdKey, state->capacity))
        return Error::AllocationFailed;
    // Warm the bounded pool and validate every allocation. Native consumers
    // may retain buffers; the allocation threshold remains mandatory on acquire.
    for (std::uint32_t i = 1; i < state->capacity; ++i) {
        result = CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(
            kCFAllocatorDefault, state->pool, state->threshold, &warm.values[i]);
        if (result != kCVReturnSuccess) return cvError(result);
        Layout actual {};
        error = inspect(warm.values[i], config.format, actual);
        if (error != Error::None) return error;
        if (!sameLayout(actual, state->expected)) return Error::InvalidLayout;
    }
    auto *created = new (std::nothrow) PixelBufferPool(std::move(state));
    if (!created) return Error::AllocationFailed;
    output.reset(created);
    return Error::None;
}

Error PixelBufferPool::acquire(PixelBuffer &output) noexcept {
    if (output || !impl_) return Error::InvalidState;
    CVPixelBufferRef native = nullptr;
    const auto result = CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(
        kCFAllocatorDefault, impl_->pool, impl_->threshold, &native);
    if (result != kCVReturnSuccess) return cvError(result);
    Layout actual {};
    auto error = inspect(native, impl_->expected.format, actual);
    if (error == Error::None && !sameLayout(actual, impl_->expected)) error = Error::InvalidLayout;
    if (error != Error::None) {
        if (native) CVPixelBufferRelease(native);
        return error;
    }
    output.buffer_ = native;
    output.layout_ = actual;
    return Error::None;
}

std::uint32_t PixelBufferPool::capacity() const noexcept { return impl_->capacity; }
std::uint64_t PixelBufferPool::bytesPerBuffer() const noexcept { return impl_->expected.allocationBytes; }
std::uint64_t PixelBufferPool::maximumAllocationBytes() const noexcept {
    return impl_->expected.allocationBytes * impl_->capacity;
}

ReadLock::~ReadLock() { unlock(); }
Error ReadLock::lock(const PixelBuffer &buffer) noexcept {
    if (buffer_) return Error::InvalidState;
    if (!buffer) return Error::InvalidArgument;
    auto retained = CVPixelBufferRetain(buffer.native());
    const auto result = CVPixelBufferLockBaseAddress(retained, kCVPixelBufferLock_ReadOnly);
    if (result != kCVReturnSuccess) {
        CVPixelBufferRelease(retained);
        return Error::LockFailed;
    }
    buffer_ = retained;
    layout_ = buffer.layout();
    for (std::size_t index = 0; index < planes_.size(); ++index) {
        const auto &description = layout_.planes[index];
        auto &plane = planes_[index];
        plane.data = static_cast<const std::uint8_t *>(CVPixelBufferGetBaseAddressOfPlane(buffer_, index));
        plane.width = description.width;
        plane.height = description.height;
        plane.bytesPerRow = CVPixelBufferGetBytesPerRowOfPlane(buffer_, index);
        plane.accessibleBytes = description.storageBytes;
        if (!plane.data || plane.bytesPerRow != description.bytesPerRow) {
            unlock();
            return Error::InvalidLayout;
        }
    }
    return Error::None;
}
void ReadLock::unlock() noexcept {
    if (buffer_) {
        CVPixelBufferUnlockBaseAddress(buffer_, kCVPixelBufferLock_ReadOnly);
        CVPixelBufferRelease(buffer_);
    }
    buffer_ = nullptr;
    layout_ = {};
    planes_ = {};
}
Error ReadLock::checksum(std::uint32_t &output) const noexcept {
    if (!buffer_) {
        output = 0;
        return Error::InvalidState;
    }
    return activeRowCRC32C(layout_, planes_, output);
}
} // namespace imb::surface
#endif
