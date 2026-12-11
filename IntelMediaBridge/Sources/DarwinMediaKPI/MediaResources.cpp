// SPDX-License-Identifier: MIT
// Selected sizing algorithms adapted from Intel Media Driver 26.3.5,
// MhwVdboxHcpInterfaceG12::GetVp9BufferSize and
// MhwVdboxAvpInterfaceG12::GetAv1BufferSize (segmentIdBuf/mvTemporalBuf only).
// Original arithmetic is widened and guarded; only 4:2:0 ADL-P decode sizes
// are admitted. No command builder, OS callback or GPU allocation is imported.
//
// Copyright (c) 2017-2023, Intel Corporation
// Copyright (c) 2020-2024, Intel Corporation
//
// Permission is hereby granted, free of charge, to any person obtaining a
// copy of this software and associated documentation files (the "Software"),
// to deal in the Software without restriction, including without limitation
// the rights to use, copy, modify, merge, publish, distribute, sublicense,
// and/or sell copies of the Software, and to permit persons to whom the
// Software is furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included
// in all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
// OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
// THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR
// OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
// ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
// OTHER DEALINGS IN THE SOFTWARE.

#include <DarwinMediaKPI/MediaResources.hpp>

namespace imb::kpi {
namespace {
bool dimensions(std::uint32_t width, std::uint32_t height) noexcept {
    return width && height && width <= 3840 && height <= 2160;
}
}
Error planVp9Scratch(std::uint32_t width, std::uint32_t height, std::uint32_t bitDepth,
                     Vp9ScratchPlan& output) noexcept {
    if (!dimensions(width, height) || (bitDepth != 8 && bitDepth != 10))
        return Error::InvalidArgument;
    Vp9ScratchPlan result{};
    result.widthInSuperblocks = (width + 63) / 64;
    result.heightInSuperblocks = (height + 63) / 64;
    const std::uint64_t w = result.widthInSuperblocks, h = result.heightInSuperblocks;
    const std::uint64_t rowMultiplier = bitDepth > 8 ? 36 : 18;
    const std::uint64_t columnMultiplier = bitDepth > 8 ? 34 : 17;
    const std::uint64_t cachelines[Vp9ScratchCount] = {
        w * rowMultiplier, w * rowMultiplier, h * columnMultiplier,
        w * 5, w * 5, h * 5, w * h * 9, w * h * 9, w * h, w, w,
    };
    for (std::size_t i = 0; i < Vp9ScratchCount; ++i) {
        if (!checkedMultiply(cachelines[i], 64, result.bytes[i]) ||
            !checkedAdd(result.totalBytes, result.bytes[i], result.totalBytes)) return Error::Overflow;
    }
    output = result;
    return Error::None;
}
Error planAv1Temporal(std::uint32_t width, std::uint32_t height, bool superblock128,
                      Av1TemporalPlan& output) noexcept {
    if (!dimensions(width, height)) return Error::InvalidArgument;
    const std::uint32_t sb = superblock128 ? 128u : 64u;
    const std::uint64_t blocks = std::uint64_t((width + sb - 1) / sb) * ((height + sb - 1) / sb);
    Av1TemporalPlan result{};
    if (!checkedMultiply(blocks, (superblock128 ? 8u : 2u) * 64u, result.segmentIdBytes) ||
        !checkedMultiply(blocks, (superblock128 ? 16u : 4u) * 64u, result.motionVectorBytes))
        return Error::Overflow;
    output = result;
    return Error::None;
}

// Original adapter for reviewed GMM/MOS pitch/offset semantics; not a port of
// GmmLib's tiling calculator or resource allocator.
Error validateLinearImage(const LinearImageInfo& image) noexcept {
    if (image.memory == MemoryKind::OwnerGpu) return Error::OwnerUnavailable;
    if (image.memory != MemoryKind::CpuVirtual && image.memory != MemoryKind::NativeSurface)
        return Error::InvalidArgument;
    if (!dimensions(image.width, image.height) || !image.allocationBytes)
        return Error::InvalidArgument;
    const std::uint32_t componentBytes = image.format == ImageFormat::NV12 ? 1u :
                                        image.format == ImageFormat::P010 ? 2u : 0u;
    if (!componentBytes) return Error::UnsupportedLayout;
    std::uint64_t previousEnd = 0;
    for (std::size_t i = 0; i != 2; ++i) {
        const auto rows = i ? (image.height + 1) / 2 : image.height;
        const std::uint64_t rowBytes = i ? std::uint64_t((image.width + 1) / 2) * 2 * componentBytes :
                                                std::uint64_t(image.width) * componentBytes;
        std::uint64_t minimumStorage = 0, end = 0;
        if (!checkedMultiply(image.pitch[i], rows, minimumStorage) ||
            !checkedAdd(image.offset[i], image.storage[i], end)) return Error::Overflow;
        if (image.pitch[i] < rowBytes ||
            image.pitch[i] % componentBytes || image.offset[i] % componentBytes ||
            image.offset[i] < previousEnd || image.storage[i] < minimumStorage ||
            end > image.allocationBytes) return Error::UnsupportedLayout;
        previousEnd = end;
    }
    return Error::None;
}
} // namespace imb::kpi
