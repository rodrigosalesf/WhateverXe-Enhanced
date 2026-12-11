// SPDX-License-Identifier: BSD-3-Clause AND LicenseRef-WebM-Patent-Grant
/*
 * Copyright (c) 2010, 2013 The WebM project authors. All Rights Reserved.
 * Copyright (c) 2026 IntelMediaBridge contributors.
 *
 * Adapted from WebM libvpx at ae5ba64a703f7170b9f285615216de434ddaad48:
 * vpx_dsp/bitreader.{h,c}, vp9/decoder/vp9_dsubexp.c and selected compressed
 * header update functions in vp9/decoder/vp9_decodeframe.c.
 * Use is governed by Dependencies/licenses/media_libvpx.LICENSE (BSD-3-Clause).
 * The additional IP grant and authors are retained in
 * Dependencies/licenses/libvpx.PATENTS and libvpx.AUTHORS.
 *
 * Changes: bounded C++17 bytewise reader, no decoder/OS/decryption dependency;
 * capture update symbols in the existing Intel probability-buffer layout;
 * transactional output validation; separate application to a known CPU context.
 * No tile decoding, arithmetic entropy feedback, pixel output or GPU submission.
 */
#include "Vp9CompressedHeader.hpp"
#include "Vp9Decode.hpp"

namespace imb::core {
namespace {
constexpr size_t kCoefficientsOffset = 64;
constexpr size_t kCoefficientProbabilities = 396;
constexpr size_t kSkipOffset = 1664;
constexpr size_t kInterModeOffset = 1667;
constexpr size_t kInterpolationOffset = 1688;
constexpr size_t kIntraInterOffset = 1696;
constexpr size_t kCompoundModeOffset = 1700;
constexpr size_t kSingleReferenceOffset = 1705;
constexpr size_t kCompoundReferenceOffset = 1715;
constexpr size_t kLumaModeOffset = 1720;
constexpr size_t kPartitionOffset = 1756;
constexpr size_t kMotionVectorOffset = 1804;
constexpr size_t kMotionVectorFractionOffset = 1851;
constexpr size_t kMotionVectorHighPrecisionOffset = 1869;
constexpr size_t kMotionVectorEnd = 1873;
static_assert(kCoefficientsOffset + 4 * kCoefficientProbabilities == 1648);
static_assert(kSkipOffset + 3 == kVp9InterProbabilityOffset);
static_assert(kMotionVectorEnd + 47 + 90 == kVp9SegmentationProbabilityOffset);

// Same refill/end-of-input semantics as libvpx's vpx_reader. A fixed-width
// reservoir avoids machine-word/unaligned/endian dependencies. The bytewise
// refill never reads beyond ByteView; final arithmetic-coder lookahead follows
// the upstream sentinel convention rather than silently accepting exhaustion.
class BooleanReader final {
public:
    explicit BooleanReader(ByteView input) noexcept : input_(input) { fill(); }
    unsigned read(unsigned probability) noexcept {
        if (failed_) return 0;
        if (count_ < 0) fill();
        if (failed_) return 0;
        const unsigned split = (range_ * probability + (256U - probability)) >> 8;
        const uint64_t boundary = static_cast<uint64_t>(split) << 56;
        unsigned bit = 0;
        if (value_ >= boundary) {
            value_ -= boundary;
            range_ -= split;
            bit = 1;
        } else {
            range_ = split;
        }
        while (range_ < 128U) {
            range_ <<= 1;
            value_ <<= 1;
            --count_;
        }
        ++symbols_;
        failed_ = count_ > 64 && count_ < kEndSentinel;
        return bit;
    }
    unsigned bit() noexcept { return read(128); }
    unsigned literal(unsigned bits) noexcept {
        unsigned value = 0;
        for (unsigned i = 0; i < bits; ++i) value = (value << 1) | bit();
        return value;
    }
    bool good() const noexcept { return !failed_; }
    uint32_t symbolsRead() const noexcept { return symbols_; }
    uint32_t bytesFetched() const noexcept { return static_cast<uint32_t>(position_); }
private:
    void fill() noexcept {
        // Initial count is -8; normalization can request a refill only with
        // -7..-1. Check that invariant before negation or cursor arithmetic.
        // An invalid internal state fails closed, never reaching a shift/load.
        if (count_ < -8 || count_ >= 0 || position_ > input_.size ||
            (input_.size != 0 && input_.data == nullptr)) {
            failed_ = true;
            return;
        }
        unsigned bitOffset = 48U + static_cast<unsigned>(-count_); // 49..56.
        const size_t available = input_.size - position_;
        const size_t capacity = bitOffset / 8U + 1U; // At most eight actual bytes.
        size_t remaining = available < capacity ? available : capacity;
        // Equivalent to upstream bits_left <= shift + CHAR_BIT, without
        // signed subtraction/multiplication. Sentinel lookahead is unchanged.
        if (available <= capacity) count_ += kEndSentinel;
        while (remaining != 0) {
            if (bitOffset > 56U || position_ >= input_.size) {
                failed_ = true;
                return;
            }
            value_ |= static_cast<uint64_t>(input_.data[position_++]) << bitOffset;
            count_ += 8;
            --remaining;
            if (remaining != 0) {
                if (bitOffset < 8U) {
                    failed_ = true;
                    return;
                }
                bitOffset -= 8U;
            }
        }
    }
    static constexpr int kEndSentinel = 0x40000000;
    ByteView input_{};
    uint64_t value_{};
    size_t position_{};
    uint32_t symbols_{};
    unsigned range_{255};
    int count_{-8};
    bool failed_{};
};

unsigned differentialSymbol(BooleanReader& reader) noexcept {
    if (!reader.bit()) return reader.literal(4);
    if (!reader.bit()) return reader.literal(4) + 16;
    if (!reader.bit()) return reader.literal(5) + 32;
    const unsigned value = reader.literal(7);
    return (value < 65 ? value : (value << 1) - 65 + reader.bit()) + 64;
}

void updateRange(BooleanReader& reader, Vp9CompressedHeader& output,
                 size_t offset, size_t count, bool absolute = false) noexcept {
    for (size_t i = 0; i < count; ++i) {
        if (reader.read(252)) {
            output.updates[offset + i] = static_cast<uint8_t>(absolute
                ? ((reader.literal(7) << 1) | 1U)
                : differentialSymbol(reader) + 1U);
            ++output.updateCount;
        }
    }
}

bool differentialOffset(size_t offset) noexcept {
    return offset < 12 ||
           (offset >= kCoefficientsOffset && offset < 1648) ||
           (offset >= kSkipOffset && offset < kMotionVectorOffset);
}

unsigned inverseRecenter(unsigned value, unsigned center) noexcept {
    if (value > 2 * center) return value;
    return (value & 1U) ? center - ((value + 1) >> 1) : center + (value >> 1);
}

uint8_t inverseRemap(unsigned delta, uint8_t probability) noexcept {
    // Normative inverse map from libvpx vp9_dsubexp.c. Formulaically enumerates
    // the 20 values 7+13*n first, then the remaining positive values in order.
    // delta is in [0,254], as guaranteed by the terminated subexponential code.
    unsigned value = 0;
    if (delta < 20) value = 7 + 13 * delta;
    else {
        unsigned remaining = delta - 20;
        for (value = 1; value <= 254; ++value) {
            if (value >= 7 && (value - 7) % 13 == 0) continue;
            if (remaining == 0) break;
            --remaining;
        }
        // The normative table duplicates its final 253 entry at symbol 254.
        if (value > 254) value = 253;
    }
    const unsigned center = static_cast<unsigned>(probability) - 1;
    return static_cast<uint8_t>(2 * center <= 255
        ? 1 + inverseRecenter(value, center)
        : 255 - inverseRecenter(value, 254 - center));
}
} // namespace

Result parseVp9CompressedHeader(const Vp9Picture& picture,
                               Vp9CompressedHeader& output) noexcept {
    if (picture.frame.showExisting || picture.compressedHeader.data == nullptr)
        return Result::invalid_argument;
    if (picture.compressedHeader.size == 0) return Result::truncated;
    if (picture.compressedHeader.size > UINT16_MAX) return Result::limit_exceeded;
    if (picture.interpolationFilter > 4) return Result::malformed;
    BooleanReader reader(picture.compressedHeader);
    if (reader.bit() != 0) return Result::malformed;
    if (!reader.good()) return Result::truncated;
    Vp9CompressedHeader result{};
    if (!picture.quantization.lossless) {
        result.transformMode = static_cast<uint8_t>(reader.literal(2));
        if (result.transformMode == 3)
            result.transformMode = static_cast<uint8_t>(3 + reader.bit());
    }
    if (result.transformMode == 4) updateRange(reader, result, 0, 12);
    const unsigned largestTransform = result.transformMode < 3 ? result.transformMode : 3;
    for (unsigned transform = 0; transform <= largestTransform; ++transform) {
        if (reader.bit())
            updateRange(reader, result, kCoefficientsOffset + transform * kCoefficientProbabilities,
                        kCoefficientProbabilities);
    }
    updateRange(reader, result, kSkipOffset, 3);
    if (!picture.frame.keyFrame && !picture.frame.intraOnly) {
        updateRange(reader, result, kInterModeOffset, 21);
        if (picture.interpolationFilter == 4) updateRange(reader, result, kInterpolationOffset, 8);
        updateRange(reader, result, kIntraInterOffset, 4);
        const bool compoundAllowed = picture.referenceSignBias[0] != picture.referenceSignBias[1] ||
                                     picture.referenceSignBias[0] != picture.referenceSignBias[2];
        if (compoundAllowed && reader.bit()) result.referenceMode = static_cast<uint8_t>(1 + reader.bit());
        if (result.referenceMode == 2) updateRange(reader, result, kCompoundModeOffset, 5);
        if (result.referenceMode != 1) updateRange(reader, result, kSingleReferenceOffset, 10);
        if (result.referenceMode != 0) updateRange(reader, result, kCompoundReferenceOffset, 5);
        updateRange(reader, result, kLumaModeOffset, 36);
        updateRange(reader, result, kPartitionOffset, 48);
        updateRange(reader, result, kMotionVectorOffset, 3 + 44, true);
        updateRange(reader, result, kMotionVectorFractionOffset, 18, true);
        if (picture.allowHighPrecisionMv)
            updateRange(reader, result, kMotionVectorHighPrecisionOffset, 4, true);
    }
    if (!reader.good()) return Result::truncated;
    result.parsed = true;
    result.symbolsRead = reader.symbolsRead();
    result.bytesFetched = reader.bytesFetched();
    result.requiresEntropyFeedback = picture.refreshFrameContext && !picture.frameParallelDecoding;
    output = result;
    return Result::ok;
}

Result applyVp9ProbabilityUpdates(const Vp9CompressedHeader& header,
                                  ByteView knownContext,
                                  uint8_t* destination,
                                  size_t destinationBytes) noexcept {
    if (!header.parsed || knownContext.data == nullptr || destination == nullptr)
        return Result::invalid_argument;
    if (knownContext.size < kVp9ProbabilityBytes || destinationBytes < kVp9ProbabilityBytes)
        return Result::truncated;
    if (header.transformMode > 4 || header.referenceMode > 2) return Result::malformed;
    uint8_t candidate[kVp9ProbabilityBytes]{};
    uint16_t changed = 0;
    for (size_t i = 0; i < kVp9ProbabilityBytes; ++i) {
        candidate[i] = knownContext.data[i];
        const uint8_t update = header.updates[i];
        if (update == 0) continue;
        ++changed;
        if (i >= kMotionVectorOffset && i < kMotionVectorEnd) {
            if ((update & 1U) == 0) return Result::malformed;
            candidate[i] = update;
        } else if (differentialOffset(i)) {
            if (knownContext.data[i] == 0) return Result::missing_reference;
            candidate[i] = inverseRemap(static_cast<unsigned>(update) - 1, knownContext.data[i]);
        } else return Result::malformed;
    }
    if (changed != header.updateCount) return Result::malformed;
    for (size_t i = 0; i < kVp9ProbabilityBytes; ++i) destination[i] = candidate[i];
    return Result::ok;
}
} // namespace imb::core
