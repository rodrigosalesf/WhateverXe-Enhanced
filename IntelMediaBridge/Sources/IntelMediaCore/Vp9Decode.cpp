// SPDX-License-Identifier: MIT AND BSD-3-Clause
/*
 * Probability update decision adapted from Intel Media Driver
 * CodechalDecodeVp9::DetermineInternalBufferUpdate, commit
 * 1b5e6626308a50878b2cd593f7fddc63902597bd.
 * Copyright (c) 2012-2020, Intel Corporation
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR
 * OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 */
// Header parsing is original code against the VP9 bitstream specification.
// Quantization tables retain their separate WebM notice in Vp9QuantTables.inc.
// The iHD derivation prepares CPU metadata only; no MOS/GPU operations are ported.
#include "Vp9Decode.hpp"

namespace imb::core {
namespace {
constexpr size_t kMaximumPacketBytes = 32U * 1024U * 1024U;

#include "Vp9QuantTables.inc"

class HeaderBits {
public:
    explicit HeaderBits(ByteView input) noexcept : input_(input) {}
    uint32_t read(unsigned count) noexcept {
        if (failed_ || count > 32 || count > input_.size * 8 - position_) {
            failed_ = true;
            return 0;
        }
        uint32_t value = 0;
        for (unsigned bit = 0; bit < count; ++bit, ++position_)
            value = (value << 1) |
                    ((input_.data[position_ / 8] >> (7 - position_ % 8)) & 1U);
        return value;
    }
    bool flag() noexcept { return read(1) != 0; }
    int16_t signedLiteral(unsigned count) noexcept {
        const int16_t magnitude = static_cast<int16_t>(read(count));
        return flag() ? static_cast<int16_t>(-magnitude) : magnitude;
    }
    bool moveTo(size_t position) noexcept {
        if (failed_ || position > input_.size * 8) { failed_ = true; return false; }
        position_ = position;
        return true;
    }
    bool good() const noexcept { return !failed_; }
    size_t bytesRead() const noexcept { return (position_ + 7) / 8; }
    bool zeroPadding() noexcept {
        while (position_ % 8 != 0 && good()) if (flag()) return false;
        return good();
    }
private:
    ByteView input_;
    size_t position_{};
    bool failed_{};
};

int clamp(int value, int minimum, int maximum) noexcept {
    return value < minimum ? minimum : (value > maximum ? maximum : value);
}

uint16_t dequant(uint8_t index, int8_t delta, bool dc, uint8_t depth) noexcept {
    const auto q = static_cast<unsigned>(clamp(static_cast<int>(index) + delta, 0, 255));
    const int16_t* table = depth == 8 ? (dc ? dc_qlookup : ac_qlookup)
                                     : (dc ? dc_qlookup_10 : ac_qlookup_10);
    return static_cast<uint16_t>(table[q]);
}

void parseLoopFilter(HeaderBits& bits, Vp9LoopFilter& filter) noexcept {
    filter.level = static_cast<uint8_t>(bits.read(6));
    filter.sharpness = static_cast<uint8_t>(bits.read(3));
    filter.deltaEnabled = bits.flag();
    filter.deltaUpdate = filter.deltaEnabled && bits.flag();
    if (filter.deltaUpdate) {
        for (auto& delta : filter.referenceDeltas)
            if (bits.flag()) delta = static_cast<int8_t>(bits.signedLiteral(6));
        for (auto& delta : filter.modeDeltas)
            if (bits.flag()) delta = static_cast<int8_t>(bits.signedLiteral(6));
    }
}

void parseQuantization(HeaderBits& bits, Vp9Quantization& quant) noexcept {
    quant.baseIndex = static_cast<uint8_t>(bits.read(8));
    quant.yDcDelta = bits.flag() ? static_cast<int8_t>(bits.signedLiteral(4)) : 0;
    quant.uvDcDelta = bits.flag() ? static_cast<int8_t>(bits.signedLiteral(4)) : 0;
    quant.uvAcDelta = bits.flag() ? static_cast<int8_t>(bits.signedLiteral(4)) : 0;
    quant.lossless = quant.baseIndex == 0 && quant.yDcDelta == 0 &&
                     quant.uvDcDelta == 0 && quant.uvAcDelta == 0;
}

void parseSegmentation(HeaderBits& bits, Vp9Segmentation& seg) noexcept {
    seg.enabled = bits.flag();
    seg.updateMap = false;
    seg.temporalUpdate = false;
    seg.updateData = false;
    if (!seg.enabled) return;
    seg.updateMap = bits.flag();
    if (seg.updateMap) {
        for (auto& probability : seg.treeProbabilities)
            probability = bits.flag() ? static_cast<uint8_t>(bits.read(8)) : 255;
        seg.temporalUpdate = bits.flag();
        for (auto& probability : seg.predictionProbabilities)
            probability = seg.temporalUpdate && bits.flag()
                        ? static_cast<uint8_t>(bits.read(8)) : 255;
    }
    seg.updateData = bits.flag();
    if (!seg.updateData) return;
    seg.absoluteValues = bits.flag();
    constexpr unsigned featureBits[4]{8, 6, 2, 0};
    for (unsigned segment = 0; segment < 8; ++segment) {
        for (unsigned feature = 0; feature < 4; ++feature) {
            const bool enabled = bits.flag();
            seg.featureEnabled[segment][feature] = enabled;
            seg.featureData[segment][feature] = !enabled ? 0 :
                (feature < 2 ? bits.signedLiteral(featureBits[feature])
                             : static_cast<int16_t>(bits.read(featureBits[feature])));
        }
    }
}

void deriveSegments(Vp9Picture& picture) noexcept {
    const auto& seg = picture.segmentation;
    const auto& quant = picture.quantization;
    const auto& filter = picture.loopFilter;
    const int scale = 1 << (filter.level >> 5);
    for (unsigned index = 0; index < 8; ++index) {
        auto& result = picture.segments[index];
        int qindex = quant.baseIndex;
        if (seg.enabled && seg.featureEnabled[index][0]) {
            qindex = seg.featureData[index][0] + (seg.absoluteValues ? 0 : qindex);
        }
        result.quantizerIndex = static_cast<uint8_t>(clamp(qindex, 0, 255));
        result.lumaDcQuantScale = dequant(result.quantizerIndex, quant.yDcDelta, true, picture.frame.bitDepth);
        result.lumaAcQuantScale = dequant(result.quantizerIndex, 0, false, picture.frame.bitDepth);
        result.chromaDcQuantScale = dequant(result.quantizerIndex, quant.uvDcDelta, true, picture.frame.bitDepth);
        result.chromaAcQuantScale = dequant(result.quantizerIndex, quant.uvAcDelta, false, picture.frame.bitDepth);
        result.referenceEnabled = seg.enabled && seg.featureEnabled[index][2];
        result.reference = result.referenceEnabled ? static_cast<uint8_t>(seg.featureData[index][2]) : 0;
        // iHD AddHcpVp9SegmentState receives INTRA for an enabled segment
        // reference on key/intra-only frames, irrespective of the coded value.
        if (picture.frame.keyFrame || picture.frame.intraOnly) result.reference = 0;
        result.skip = seg.enabled && seg.featureEnabled[index][3];
        int level = filter.level;
        if (seg.enabled && seg.featureEnabled[index][1]) {
            level = clamp(seg.featureData[index][1] + (seg.absoluteValues ? 0 : level), 0, 63);
        }
        for (unsigned reference = 0; reference < 4; ++reference) {
            for (unsigned mode = 0; mode < 2; ++mode) {
                int adjusted = level;
                if (filter.deltaEnabled) {
                    adjusted += filter.referenceDeltas[reference] * scale;
                    if (reference != 0) adjusted += filter.modeDeltas[mode] * scale;
                }
                // iHD SetFrameStates clears all levels when the picture's
                // filter_level is zero. No filtering is performed in that case.
                result.filterLevels[reference][mode] = filter.level == 0 ? 0 :
                    static_cast<uint8_t>(clamp(adjusted, 0, 63));
            }
        }
    }
}

uint16_t tileOffset(uint32_t index, uint32_t pixels, uint8_t log2Tiles) noexcept {
    const uint32_t mi = (pixels + 7) / 8;
    const uint32_t superblocks = (mi + 7) / 8;
    const uint32_t offset = ((index * superblocks) >> log2Tiles) * 8;
    return static_cast<uint16_t>(offset < mi ? offset : mi);
}

Result parseTiles(ByteView packet, HeaderBits& bits, Vp9Picture& picture) noexcept {
    const uint32_t sbColumns = (picture.frame.width + 63) / 64;
    uint8_t minimum = 0;
    while ((64U << minimum) < sbColumns) ++minimum;
    uint8_t maximum = 0;
    while ((sbColumns >> (maximum + 1)) >= 4) ++maximum;
    picture.log2TileColumns = minimum;
    while (picture.log2TileColumns < maximum && bits.flag()) ++picture.log2TileColumns;
    picture.log2TileRows = bits.flag() ? 1 : 0;
    if (picture.log2TileRows != 0 && bits.flag()) ++picture.log2TileRows;
    picture.firstPartitionBytes = static_cast<uint16_t>(bits.read(16));
    if (!bits.good()) return Result::truncated;
    if (picture.firstPartitionBytes == 0) return Result::malformed;
    if (!bits.zeroPadding()) return bits.good() ? Result::malformed : Result::truncated;
    const size_t headerBytes = bits.bytesRead();
    if (headerBytes > 255) return Result::unsupported; // iHD's picture field is 8-bit.
    picture.uncompressedHeaderBytes = static_cast<uint16_t>(headerBytes);
    if (picture.firstPartitionBytes > packet.size - headerBytes) return Result::truncated;
    picture.compressedHeader = {packet.data + headerBytes, picture.firstPartitionBytes};
    // VP9's arithmetic-coded partition starts with a zero marker. This is a
    // useful structural check, not compressed-header probability decoding.
    if ((picture.compressedHeader.data[0] & 0x80U) != 0) return Result::malformed;
    size_t offset = headerBytes + picture.firstPartitionBytes;
    const uint32_t rows = 1U << picture.log2TileRows;
    const uint32_t columns = 1U << picture.log2TileColumns;
    const uint32_t count = rows * columns;
    if (count > 256) return Result::limit_exceeded;
    for (uint32_t tile = 0; tile < count; ++tile) {
        size_t bytes = packet.size - offset;
        if (tile + 1 < count) {
            if (bytes < 4) return Result::truncated;
            bytes = (static_cast<uint32_t>(packet.data[offset]) << 24) |
                    (static_cast<uint32_t>(packet.data[offset + 1]) << 16) |
                    (static_cast<uint32_t>(packet.data[offset + 2]) << 8) |
                     static_cast<uint32_t>(packet.data[offset + 3]);
            offset += 4;
        }
        if (bytes == 0) return Result::malformed;
        if (bytes > packet.size - offset) return Result::truncated;
        if ((packet.data[offset] & 0x80U) != 0) return Result::malformed;
        auto& entry = picture.tiles[tile];
        entry.data = {packet.data + offset, bytes};
        entry.offset = static_cast<uint32_t>(offset);
        entry.row = static_cast<uint8_t>(tile / columns);
        entry.column = static_cast<uint8_t>(tile % columns);
        entry.miRowStart = tileOffset(entry.row, picture.frame.height, picture.log2TileRows);
        entry.miRowEnd = tileOffset(entry.row + 1U, picture.frame.height, picture.log2TileRows);
        entry.miColumnStart = tileOffset(entry.column, picture.frame.width, picture.log2TileColumns);
        entry.miColumnEnd = tileOffset(entry.column + 1U, picture.frame.width, picture.log2TileColumns);
        offset += bytes;
    }
    picture.tileCount = static_cast<uint16_t>(count);
    return Result::ok;
}
} // namespace

void Vp9Frontend::planProbabilityUpdates(Vp9Picture& picture, State& next) noexcept {
    // Selected algorithm port of DetermineInternalBufferUpdate. The state is
    // transactional; flags become persistent only with commitSyntax(). Buffer
    // contents and entropy adaptation after decode remain backend-owned.
    const auto& frame = picture.frame;
    const uint8_t signaledContext = picture.frameContextIndex;
    auto& plan = picture.probabilityPlan;
    const bool resetAll = frame.keyFrame || frame.errorResilient ||
                           (picture.resetFrameContext == 3 && frame.intraOnly);
    const bool resetSpecified = picture.resetFrameContext == 2 && frame.intraOnly;
    plan.contextIndex = frame.keyFrame || frame.intraOnly || frame.errorResilient ? 0 : signaledContext;
    plan.resetSegmentMap = frame.keyFrame || frame.intraOnly || frame.errorResilient ||
                           frame.width != next.previousWidth || frame.height != next.previousHeight;
    if (picture.segmentation.enabled && picture.segmentation.updateMap) {
        plan.copySegmentProbabilities = true;
        for (auto& pending : next.pendingSegmentCopy) pending = true;
        next.pendingSegmentCopy[plan.contextIndex] = false;
        for (unsigned i = 0; i < 7; ++i) next.savedTreeProbabilities[i] = picture.segmentation.treeProbabilities[i];
        for (unsigned i = 0; i < 3; ++i) next.savedPredictionProbabilities[i] = picture.segmentation.predictionProbabilities[i];
    } else if (picture.segmentation.enabled && next.pendingSegmentCopy[plan.contextIndex]) {
        plan.copySegmentProbabilities = true;
        next.pendingSegmentCopy[plan.contextIndex] = false;
    }
    if (resetAll) {
        plan.resetFull = true;
        next.pendingPartialReset = frame.keyFrame || frame.intraOnly;
        for (unsigned i = 1; i < 4; ++i) next.pendingFullReset[i] = true;
        next.savedInterProbabilities = false;
    } else if (resetSpecified) {
        if (signaledContext == 0) {
            plan.resetFull = true;
            next.pendingPartialReset = true;
            next.savedInterProbabilities = false;
        } else {
            next.pendingFullReset[signaledContext] = true;
            if (!next.pendingPartialReset) {
                if (!next.savedInterProbabilities) {
                    plan.saveInterProbabilities = true;
                    next.savedInterProbabilities = true;
                }
                plan.resetPartial = true;
            }
        }
    } else if (frame.intraOnly) {
        if (!next.pendingPartialReset) {
            if (!next.savedInterProbabilities) {
                plan.saveInterProbabilities = true;
                next.savedInterProbabilities = true;
            }
            plan.resetPartial = true;
        }
    } else if (next.pendingFullReset[signaledContext]) {
        plan.resetFull = true;
        next.pendingFullReset[signaledContext] = false;
    } else if (signaledContext == 0 && next.pendingPartialReset) {
        plan.resetPartial = true;
        next.pendingPartialReset = false;
    } else if (signaledContext == 0 && next.savedInterProbabilities) {
        plan.restoreInterProbabilities = true;
        next.savedInterProbabilities = false;
    }
    plan.keyDefaults = frame.keyFrame || frame.intraOnly;
    plan.fullBufferUpdate = plan.resetFull && plan.copySegmentProbabilities;
    if (plan.copySegmentProbabilities) {
        for (unsigned i = 0; i < 7; ++i) plan.treeProbabilities[i] = next.savedTreeProbabilities[i];
        for (unsigned i = 0; i < 3; ++i) plan.predictionProbabilities[i] = next.savedPredictionProbabilities[i];
    }
}

Result Vp9Frontend::prepare(ByteView packet, Vp9Picture& output) noexcept {
    return prepareImpl(packet, output, false);
}

Result Vp9Frontend::prepareCompressed(ByteView packet, Vp9Picture& output) noexcept {
    return prepareImpl(packet, output, true);
}

Result Vp9Frontend::prepareImpl(ByteView packet, Vp9Picture& output,
                              bool compressedHeader) noexcept {
    if (pending() || eos_) return Result::invalid_argument;
    if (packet.data == nullptr) return Result::invalid_argument;
    if (packet.size > kMaximumPacketBytes) return Result::limit_exceeded;
    if (nextSerial_ == UINT64_MAX || state_.parsedFrames == UINT64_MAX ||
        state_.codedFrames == UINT64_MAX || state_.displayFrames == UINT64_MAX)
        return Result::limit_exceeded;
    Vp9Picture picture{};
    const auto prefixStatus = inspectVp9(packet, state_.references, picture.frame);
    if (prefixStatus != Result::ok) return prefixStatus;
    State next = state_;
    auto& frame = picture.frame;
    picture.serial = nextSerial_;
    picture.epoch = epoch_;
    picture.codedFrameIndex = state_.codedFrames;
    picture.displayIndex = state_.displayFrames;
    picture.packetBytes = static_cast<uint32_t>(packet.size);
    picture.colorSpace = state_.colorSpace;
    if (frame.showExisting) {
        if (packet.size != 1) return Result::malformed;
        picture.colorSpace = state_.referenceColorSpaces[frame.showExistingIndex];
        picture.uncompressedHeaderBytes = 1;
    } else {
        HeaderBits bits(packet);
        bits.moveTo(8); // Existing prefix inspector already checked marker/profile/type.
        if (frame.keyFrame) {
            bits.read(24); // sync_code
            if (frame.profile == 2) bits.read(1); // twelve_bit (rejected by inspector)
            picture.colorSpace = static_cast<uint8_t>(bits.read(3));
        } else {
            if (!frame.showFrame) bits.read(1); // intra_only
            if (!frame.errorResilient) picture.resetFrameContext = static_cast<uint8_t>(bits.read(2));
            if (frame.intraOnly) {
                bits.read(24);
                picture.colorSpace = 1; // Profile 0 intra-only implicitly BT.601.
                if (frame.profile == 2) {
                    bits.read(1);
                    picture.colorSpace = static_cast<uint8_t>(bits.read(3));
                }
            } else {
                bits.read(8); // refresh_frame_flags
                for (unsigned i = 0; i < 3; ++i) {
                    bits.read(3); // indices are validated by the prefix inspector
                    picture.referenceSignBias[i] = bits.flag();
                    picture.references[i] = state_.references.slots[frame.referenceIndices[i]];
                }
                bool validScale = false;
                for (const auto& reference : picture.references) {
                    validScale |= 2U * frame.width >= reference.width &&
                                  2U * frame.height >= reference.height &&
                                  frame.width <= 16U * reference.width &&
                                  frame.height <= 16U * reference.height;
                }
                if (!validScale) return Result::malformed;
            }
        }
        if (!bits.moveTo(frame.inspectedBits)) return Result::truncated;
        if (!frame.keyFrame && !frame.intraOnly) {
            picture.allowHighPrecisionMv = bits.flag();
            constexpr uint8_t filters[4]{1, 0, 2, 3};
            picture.interpolationFilter = bits.flag() ? 4 : filters[bits.read(2)];
        }
        picture.refreshFrameContext = !frame.errorResilient && bits.flag();
        picture.frameParallelDecoding = frame.errorResilient || bits.flag();
        picture.frameContextIndex = static_cast<uint8_t>(bits.read(2));
        if (!bits.good()) return Result::truncated;
        if (frame.keyFrame || frame.intraOnly || frame.errorResilient) {
            next.loopFilter = Vp9LoopFilter{};
            next.segmentation.absoluteValues = false;
            for (auto& features : next.segmentation.featureEnabled)
                for (auto& feature : features) feature = false;
            for (auto& values : next.segmentation.featureData)
                for (auto& value : values) value = 0;
            for (auto& sign : picture.referenceSignBias) sign = false;
        }
        picture.loopFilter = next.loopFilter;
        picture.segmentation = next.segmentation;
        parseLoopFilter(bits, picture.loopFilter);
        parseQuantization(bits, picture.quantization);
        parseSegmentation(bits, picture.segmentation);
        if (!bits.good()) return Result::truncated;
        const auto tileStatus = parseTiles(packet, bits, picture);
        if (tileStatus != Result::ok) return tileStatus;
        if (compressedHeader) {
            const auto entropyStatus = parseVp9CompressedHeader(picture, picture.entropy);
            if (entropyStatus != Result::ok) return entropyStatus;
        }
        deriveSegments(picture);
        // Gen12 AddHcpVp9PicStateCmd programs this only for an inter picture.
        picture.usePreviousFrameMvs = !frame.keyFrame && !frame.intraOnly && !frame.errorResilient &&
            frame.width == next.previousWidth && frame.height == next.previousHeight &&
            !next.previousIntraOnly && next.previousShowFrame && !next.previousKey;
        picture.resolutionChanged = next.previousWidth != 0 &&
            (frame.width != next.previousWidth || frame.height != next.previousHeight);
        planProbabilityUpdates(picture, next);
        const auto referenceStatus = commitVp9References(frame, next.references);
        if (referenceStatus != Result::ok) return referenceStatus;
        for (unsigned i = 0; i < 8; ++i)
            if ((frame.refreshFrameFlags & (1U << i)) != 0) next.referenceColorSpaces[i] = picture.colorSpace;
        next.loopFilter = picture.loopFilter;
        next.segmentation = picture.segmentation;
        next.colorSpace = picture.colorSpace;
        next.previousWidth = frame.width;
        next.previousHeight = frame.height;
        next.previousKey = frame.keyFrame;
        next.previousIntraOnly = frame.intraOnly;
        next.previousShowFrame = frame.showFrame;
        ++next.codedFrames;
    }
    ++next.parsedFrames;
    if (frame.showFrame) ++next.displayFrames;
    candidate_ = next;
    pendingSerial_ = nextSerial_++;
    output = picture;
    return Result::ok;
}

Result Vp9Frontend::commitSyntax(uint64_t serial) noexcept {
    if (serial == 0 || serial != pendingSerial_) return Result::invalid_argument;
    state_ = candidate_;
    candidate_ = State{};
    pendingSerial_ = 0;
    return Result::ok;
}

Result Vp9Frontend::cancel(uint64_t serial) noexcept {
    if (serial == 0 || serial != pendingSerial_) return Result::invalid_argument;
    candidate_ = State{};
    pendingSerial_ = 0;
    return Result::ok;
}

Result Vp9Frontend::flush() noexcept {
    if (epoch_ == UINT64_MAX) return Result::limit_exceeded;
    state_ = State{};
    candidate_ = State{};
    pendingSerial_ = 0;
    eos_ = false;
    ++epoch_;
    return Result::ok;
}

Result Vp9Frontend::endOfStream() noexcept {
    if (pending()) return Result::invalid_argument;
    eos_ = true;
    return Result::ok;
}
} // namespace imb::core
