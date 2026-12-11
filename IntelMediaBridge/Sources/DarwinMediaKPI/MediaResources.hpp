// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <DarwinMediaKPI/Runtime.hpp>

namespace imb::kpi {
// Sizes describe selected upstream scratch resources, not a complete GPU
// allocation. No MOS_RESOURCE, GMM object, DMA mapping or fence is fabricated.
enum class ScratchKind : std::uint32_t {
    DeblockLine, DeblockTileLine, DeblockTileColumn,
    MetadataLine, MetadataTileLine, MetadataTileColumn,
    CurrentMotionVectors, CollocatedMotionVectors, SegmentIds, HvdLine, HvdTile,
    Count,
};
constexpr std::size_t Vp9ScratchCount = static_cast<std::size_t>(ScratchKind::Count);
struct Vp9ScratchPlan {
    std::uint32_t widthInSuperblocks{};
    std::uint32_t heightInSuperblocks{};
    std::uint64_t bytes[Vp9ScratchCount]{};
    std::uint64_t totalBytes{};
};
Error planVp9Scratch(std::uint32_t width, std::uint32_t height, std::uint32_t bitDepth,
                     Vp9ScratchPlan& output) noexcept;
struct Av1TemporalPlan {
    std::uint64_t segmentIdBytes{};
    std::uint64_t motionVectorBytes{};
};
Error planAv1Temporal(std::uint32_t width, std::uint32_t height, bool superblock128,
                      Av1TemporalPlan& output) noexcept;

// A Gmm/MOS metadata boundary for the existing CPU-linear surface adapter.
// Pitch and plane offsets are independent; pitch * nominal height is not an
// assumed UV offset. A CoreVideo buffer may carry native padding. Its descriptor
// never implies Intel tiling, CCS, a GPU address or the right to import it.
enum class ImageFormat : std::uint32_t { NV12 = 1, P010 = 2 };
struct LinearImageInfo {
    ImageFormat format = ImageFormat::NV12;
    MemoryKind memory = MemoryKind::CpuVirtual;
    std::uint32_t width{}, height{};
    std::uint64_t pitch[2]{};
    std::uint64_t offset[2]{};
    std::uint64_t storage[2]{};
    std::uint64_t allocationBytes{};
};
// Validate observable linear byte ranges only. OwnerGpu is always refused:
// linear metadata cannot prove owner allocation, tiling or coherency.
Error validateLinearImage(const LinearImageInfo& image) noexcept;
} // namespace imb::kpi
