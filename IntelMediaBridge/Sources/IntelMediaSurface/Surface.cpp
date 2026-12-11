// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaSurface/Surface.hpp>

#include <limits>

namespace imb::surface {
namespace {
bool add(std::uint64_t a, std::uint64_t b, std::uint64_t &result) noexcept {
    if (b > std::numeric_limits<std::uint64_t>::max() - a) return false;
    result = a + b;
    return true;
}
bool multiply(std::uint64_t a, std::uint64_t b, std::uint64_t &result) noexcept {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) return false;
    result = a * b;
    return true;
}
bool validAlignment(std::uint32_t value) noexcept {
    return value != 0 && value <= 4096 && (value & (value - 1)) == 0;
}
bool align(std::uint64_t value, std::uint32_t alignment, std::uint64_t &result) noexcept {
    if (!add(value, alignment - 1, result)) return false;
    result &= ~(std::uint64_t(alignment) - 1);
    return true;
}
unsigned bytesPerComponent(PixelFormat format) noexcept {
    switch (format) {
        case PixelFormat::NV12: return 1;
        case PixelFormat::P010: return 2;
    }
    return 0;
}
bool validDimensions(std::uint32_t width, std::uint32_t height) noexcept {
    return width != 0 && height != 0 && width <= MaxWidth && height <= MaxHeight;
}
std::uint32_t updateCRC(std::uint32_t crc, const std::uint8_t *data,
                        std::size_t size) noexcept {
    // The reflected Castagnoli polynomial. A small table avoids data-dependent
    // allocation and does not assume SSE4.2 on the host used for validation.
    static constexpr auto table = [] {
        std::array<std::uint32_t, 256> values {};
        for (std::uint32_t i = 0; i < values.size(); ++i) {
            auto word = i;
            for (unsigned bit = 0; bit < 8; ++bit)
                word = (word >> 1) ^ ((word & 1) ? 0x82F63B78U : 0);
            values[i] = word;
        }
        return values;
    }();
    for (std::size_t i = 0; i < size; ++i)
        crc = table[(crc ^ data[i]) & 0xffU] ^ (crc >> 8);
    return crc;
}
} // namespace

Error makeLinearLayout(PixelFormat format, std::uint32_t width, std::uint32_t height,
                       std::uint32_t strideAlignment, std::uint32_t planeAlignment,
                       Layout &output) noexcept {
    output = {};
    const auto componentBytes = bytesPerComponent(format);
    if (!componentBytes) return Error::UnsupportedFormat;
    if (!validDimensions(width, height) || !validAlignment(strideAlignment) ||
        !validAlignment(planeAlignment)) return Error::InvalidArgument;
    Layout candidate {};
    candidate.format = format;
    candidate.width = width;
    candidate.height = height;
    candidate.planes[0].width = width;
    candidate.planes[0].height = height;
    candidate.planes[0].rowBytes = std::uint64_t(width) * componentBytes;
    candidate.planes[1].width = (width + 1) / 2;
    candidate.planes[1].height = (height + 1) / 2;
    candidate.planes[1].rowBytes = std::uint64_t(candidate.planes[1].width) * 2 * componentBytes;
    // An odd luma width still requires a complete final UV pair.
    const auto minimumStride = candidate.planes[1].rowBytes;
    if (!align(minimumStride, strideAlignment, candidate.planes[0].bytesPerRow))
        return Error::ArithmeticOverflow;
    candidate.planes[1].bytesPerRow = candidate.planes[0].bytesPerRow;
    for (auto &plane : candidate.planes)
        if (!multiply(plane.bytesPerRow, plane.height, plane.storageBytes))
            return Error::ArithmeticOverflow;
    if (!align(candidate.planes[0].storageBytes, planeAlignment, candidate.planes[1].offset) ||
        !add(candidate.planes[1].offset, candidate.planes[1].storageBytes,
             candidate.allocationBytes) ||
        !align(candidate.allocationBytes, planeAlignment, candidate.allocationBytes))
        return Error::ArithmeticOverflow;
    const auto error = validateLayout(candidate);
    if (error != Error::None) return error;
    output = candidate;
    return Error::None;
}

Error validateLayout(const Layout &layout) noexcept {
    const auto componentBytes = bytesPerComponent(layout.format);
    if (!componentBytes) return Error::UnsupportedFormat;
    if (!validDimensions(layout.width, layout.height) || !layout.allocationBytes)
        return Error::InvalidLayout;
    std::uint64_t previousEnd = 0;
    for (std::size_t index = 0; index < layout.planes.size(); ++index) {
        const auto &plane = layout.planes[index];
        const auto width = index == 0 ? layout.width : (layout.width + 1) / 2;
        const auto height = index == 0 ? layout.height : (layout.height + 1) / 2;
        const auto rowBytes = std::uint64_t(width) * componentBytes * (index + 1);
        if (plane.width != width || plane.height != height || plane.rowBytes != rowBytes ||
            plane.bytesPerRow < rowBytes || plane.bytesPerRow % componentBytes != 0 ||
            plane.offset % componentBytes != 0 || plane.offset < previousEnd)
            return Error::InvalidLayout;
        std::uint64_t required = 0, end = 0;
        if (!multiply(plane.bytesPerRow, plane.height, required) ||
            !add(plane.offset, plane.storageBytes, end)) return Error::ArithmeticOverflow;
        if (plane.storageBytes < required || end > layout.allocationBytes)
            return Error::InvalidLayout;
        previousEnd = end;
    }
    return Error::None;
}

Error activeRowCRC32C(const Layout &layout,
                     const std::array<ConstPlaneView, 2> &views,
                     std::uint32_t &checksum) noexcept {
    checksum = 0;
    const auto error = validateLayout(layout);
    if (error != Error::None) return error;
    // Validate all views before dereferencing any input data.
    for (std::size_t index = 0; index < views.size(); ++index) {
        const auto &view = views[index];
        const auto &plane = layout.planes[index];
        std::uint64_t span = 0;
        if (!view.data || view.width != plane.width || view.height != plane.height ||
            view.bytesPerRow < plane.rowBytes ||
            view.bytesPerRow % bytesPerComponent(layout.format) != 0)
            return Error::InvalidLayout;
        if (!multiply(view.bytesPerRow, view.height - 1, span) ||
            !add(span, plane.rowBytes, span)) return Error::ArithmeticOverflow;
        if (span > view.accessibleBytes || span > std::numeric_limits<std::size_t>::max())
            return Error::InvalidLayout;
    }
    std::uint32_t crc = 0xffffffffU;
    for (std::size_t index = 0; index < views.size(); ++index) {
        const auto &view = views[index];
        const auto rowBytes = static_cast<std::size_t>(layout.planes[index].rowBytes);
        for (std::uint32_t row = 0; row < view.height; ++row)
            crc = updateCRC(crc, view.data + static_cast<std::size_t>(view.bytesPerRow * row),
                            rowBytes);
    }
    checksum = crc ^ 0xffffffffU;
    return Error::None;
}

const char *errorName(Error error) noexcept {
    switch (error) {
        case Error::None: return "none";
        case Error::InvalidArgument: return "invalid_argument";
        case Error::UnsupportedFormat: return "unsupported_format";
        case Error::ArithmeticOverflow: return "arithmetic_overflow";
        case Error::InvalidLayout: return "invalid_layout";
        case Error::AllocationFailed: return "allocation_failed";
        case Error::BudgetExceeded: return "budget_exceeded";
        case Error::PoolExhausted: return "pool_exhausted";
        case Error::SurfaceUnavailable: return "surface_unavailable";
        case Error::LockFailed: return "lock_failed";
        case Error::InvalidState: return "invalid_state";
    }
    return "unknown";
}
} // namespace imb::surface
