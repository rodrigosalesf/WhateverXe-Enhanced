// SPDX-License-Identifier: MIT
// Original implementation of the published AV1 syntax (sections 5.5, 5.9,
// 5.10 and 5.11), pinned by Dependencies/lock.json. No AOM/Intel kernel,
// arithmetic decoder or proprietary payload is imported by this component.
#include "Av1Decode.hpp"

namespace imb::core {
namespace {
constexpr size_t kMaxPacketBytes = 64U * 1024U * 1024U;

class Reader {
public:
    explicit Reader(ByteView bytes) noexcept : bytes_(bytes) {}
    uint32_t get(uint32_t count) noexcept {
        if (!good_ || count > 32 || count > bytes_.size * 8 - bit_) {
            good_ = false;
            return 0;
        }
        uint32_t result = 0;
        for (uint32_t i = 0; i < count; ++i, ++bit_)
            result = (result << 1) | ((bytes_.data[bit_ / 8] >> (7 - bit_ % 8)) & 1U);
        return result;
    }
    uint8_t byte(uint32_t count) noexcept { return static_cast<uint8_t>(get(count)); }
    bool flag() noexcept { return get(1) != 0; }
    int32_t signedValue(uint32_t count) noexcept {
        const uint32_t raw = get(count);
        const uint32_t sign = 1U << (count - 1);
        return static_cast<int32_t>(raw & (sign - 1)) - static_cast<int32_t>(raw & sign);
    }
    uint32_t uvlc() noexcept {
        uint32_t zeros = 0;
        while (good_ && !flag()) {
            if (++zeros == 32) return UINT32_MAX;
        }
        const uint32_t tail = get(zeros);
        return ((1U << zeros) - 1) + tail;
    }
    uint32_t nonsymmetric(uint32_t count) noexcept {
        if (count <= 1) return 0;
        uint32_t width = 0;
        while ((1U << width) < count) ++width;
        const uint32_t shortCount = (1U << width) - count;
        const uint32_t value = get(width - 1);
        return value < shortCount ? value : (value << 1) - shortCount + get(1);
    }
    bool zeroAlign() noexcept {
        while (good_ && bit_ % 8 != 0)
            if (flag()) return false;
        return good_;
    }
    bool trailing() noexcept {
        if (!flag() || !zeroAlign()) return false;
        while (good_ && bit_ / 8 < bytes_.size)
            if (get(8) != 0) return false;
        return good_;
    }
    bool good() const noexcept { return good_; }
    size_t position() const noexcept { return bit_; }
    Result malformed() const noexcept { return good_ ? Result::malformed : Result::truncated; }
private:
    ByteView bytes_{};
    size_t bit_{};
    bool good_{true};
};

Result checkInput(ByteView bytes) noexcept {
    if (bytes.data == nullptr) return Result::invalid_argument;
    if (bytes.size == 0) return Result::truncated;
    if (bytes.size > kMaxPacketBytes) return Result::limit_exceeded;
    return Result::ok;
}

uint32_t smaller(uint32_t a, uint32_t b) noexcept { return a < b ? a : b; }
uint32_t larger(uint32_t a, uint32_t b) noexcept { return a > b ? a : b; }
int32_t clamp(int32_t value, int32_t lo, int32_t hi) noexcept {
    return value < lo ? lo : (value > hi ? hi : value);
}
uint8_t log2Ceil(uint32_t block, uint32_t target) noexcept {
    uint8_t result = 0;
    while (block < target) { block <<= 1; ++result; }
    return result;
}

Result checkTiles(const Av1TileLayout& tiles) noexcept {
    if (tiles.columns == 0 || tiles.rows == 0 || tiles.columns > 64 || tiles.rows > 64 ||
        tiles.miColumns == 0 || tiles.miRows == 0 || tiles.miColumns > 2048 || tiles.miRows > 2048 ||
        tiles.columnBits != log2Ceil(1, tiles.columns) ||
        tiles.rowBits != log2Ceil(1, tiles.rows) || tiles.sizeBytes > 4)
        return Result::invalid_argument;
    const uint32_t count = static_cast<uint32_t>(tiles.columns) * tiles.rows;
    if (count > kAv1MaxTiles) return Result::limit_exceeded;
    if (tiles.contextUpdateTile >= count || (count > 1 && tiles.sizeBytes == 0) ||
        tiles.columnStarts[0] != 0 || tiles.rowStarts[0] != 0 ||
        tiles.columnStarts[tiles.columns] != tiles.miColumns ||
        tiles.rowStarts[tiles.rows] != tiles.miRows)
        return Result::invalid_argument;
    for (uint16_t i = 0; i < tiles.columns; ++i)
        if (tiles.columnStarts[i] >= tiles.columnStarts[i + 1] ||
            tiles.columnStarts[i + 1] > tiles.miColumns)
            return Result::invalid_argument;
    for (uint16_t i = 0; i < tiles.rows; ++i)
        if (tiles.rowStarts[i] >= tiles.rowStarts[i + 1] ||
            tiles.rowStarts[i + 1] > tiles.miRows)
            return Result::invalid_argument;
    return Result::ok;
}

Result readTileInfo(Reader& bits, const Av1DecodeSequence& sequence,
                    Av1StillPicture& frame) noexcept {
    auto& layout = frame.tiles;
    layout.miColumns = 2 * ((frame.width + 7) >> 3);
    layout.miRows = 2 * ((frame.height + 7) >> 3);
    const uint32_t sbShift = sequence.use128x128Superblock ? 5 : 4;
    const uint32_t sbColumns = (layout.miColumns + (1U << sbShift) - 1) >> sbShift;
    const uint32_t sbRows = (layout.miRows + (1U << sbShift) - 1) >> sbShift;
    const uint32_t maxWidth = 4096U >> (sbShift + 2);
    uint32_t maxArea = (4096U * 2304U) >> (2 * (sbShift + 2));
    const uint8_t minColumnBits = log2Ceil(maxWidth, sbColumns);
    const uint8_t maxColumnBits = log2Ceil(1, smaller(sbColumns, 64));
    const uint8_t maxRowBits = log2Ceil(1, smaller(sbRows, 64));
    const uint8_t minTileBits = static_cast<uint8_t>(larger(minColumnBits,
                                                          log2Ceil(maxArea, sbColumns * sbRows)));
    layout.uniform = bits.flag();
    if (layout.uniform) {
        layout.columnBits = minColumnBits;
        while (layout.columnBits < maxColumnBits && bits.flag()) ++layout.columnBits;
        const uint32_t width = (sbColumns + (1U << layout.columnBits) - 1) >> layout.columnBits;
        for (uint32_t start = 0; start < sbColumns; start += width)
            layout.columnStarts[layout.columns++] = start << sbShift;
        layout.columnStarts[layout.columns] = layout.miColumns;
        layout.rowBits = minTileBits > layout.columnBits ?
                         static_cast<uint8_t>(minTileBits - layout.columnBits) : 0;
        while (layout.rowBits < maxRowBits && bits.flag()) ++layout.rowBits;
        const uint32_t height = (sbRows + (1U << layout.rowBits) - 1) >> layout.rowBits;
        for (uint32_t start = 0; start < sbRows; start += height)
            layout.rowStarts[layout.rows++] = start << sbShift;
        layout.rowStarts[layout.rows] = layout.miRows;
    } else {
        uint32_t widest = 0;
        for (uint32_t start = 0; start < sbColumns;) {
            if (layout.columns == 64) return Result::limit_exceeded;
            layout.columnStarts[layout.columns++] = start << sbShift;
            const uint32_t width = bits.nonsymmetric(smaller(sbColumns - start, maxWidth)) + 1;
            if (!bits.good()) return Result::truncated;
            widest = larger(widest, width);
            start += width;
        }
        layout.columnStarts[layout.columns] = layout.miColumns;
        layout.columnBits = log2Ceil(1, layout.columns);
        // Validated nonzero dimensions imply at least one positive-width
        // column. Enforce that local precondition before dividing, rather than
        // treating an empty/invalid grid as a one-superblock tile.
        if (widest == 0) return Result::malformed;
        maxArea = (sbRows * sbColumns) >> (minTileBits > 0 ? minTileBits + 1 : 0);
        const uint32_t maxHeight = larger(maxArea / widest, 1);
        for (uint32_t start = 0; start < sbRows;) {
            if (layout.rows == 64) return Result::limit_exceeded;
            layout.rowStarts[layout.rows++] = start << sbShift;
            const uint32_t height = bits.nonsymmetric(smaller(sbRows - start, maxHeight)) + 1;
            if (!bits.good()) return Result::truncated;
            start += height;
        }
        layout.rowStarts[layout.rows] = layout.miRows;
        layout.rowBits = log2Ceil(1, layout.rows);
    }
    if (layout.columnBits != 0 || layout.rowBits != 0) {
        layout.contextUpdateTile = static_cast<uint16_t>(bits.get(layout.columnBits + layout.rowBits));
        layout.sizeBytes = static_cast<uint8_t>(bits.get(2) + 1);
    }
    if (!bits.good()) return Result::truncated;
    const Result checked = checkTiles(layout);
    return checked == Result::invalid_argument ? Result::malformed : checked;
}

int8_t deltaQ(Reader& bits) noexcept {
    return bits.flag() ? static_cast<int8_t>(bits.signedValue(7)) : 0;
}

void readQuantization(Reader& bits, const Av1DecodeSequence& sequence,
                      Av1StillPicture& frame) noexcept {
    frame.baseQIndex = bits.byte(8);
    frame.deltaQ[0] = deltaQ(bits);
    const bool different = sequence.separateUvDeltaQ && bits.flag();
    frame.deltaQ[1] = deltaQ(bits);
    frame.deltaQ[2] = deltaQ(bits);
    frame.deltaQ[3] = different ? deltaQ(bits) : frame.deltaQ[1];
    frame.deltaQ[4] = different ? deltaQ(bits) : frame.deltaQ[2];
    frame.useQMatrix = bits.flag();
    if (frame.useQMatrix) {
        frame.qMatrix[0] = bits.byte(4);
        frame.qMatrix[1] = bits.byte(4);
        frame.qMatrix[2] = sequence.separateUvDeltaQ ? bits.byte(4) : frame.qMatrix[1];
    }
}

void readSegmentation(Reader& bits, Av1StillPicture& frame) noexcept {
    frame.segmentationEnabled = bits.flag();
    if (frame.segmentationEnabled) {
        // KEY_FRAME has PRIMARY_REF_NONE: all data updates are explicit and no
        // map/data flags or previous reference segmentation can be inherited.
        for (uint8_t segment = 0; segment < 8; ++segment) {
            for (uint8_t feature = 0; feature < 8; ++feature) {
                if (!bits.flag()) continue;
                frame.segmentFeatureMask[segment] |= static_cast<uint8_t>(1U << feature);
                const uint32_t width = feature == 0 ? 8U : (feature < 5 ? 6U : (feature == 5 ? 3U : 0U));
                const int32_t limit = feature == 0 ? 255 : (feature < 5 ? 63 : (feature == 5 ? 7 : 0));
                const int32_t value = feature < 5 ? bits.signedValue(width + 1) :
                                                   static_cast<int32_t>(bits.get(width));
                frame.segmentFeature[segment][feature] = static_cast<int16_t>(clamp(value, -limit, limit));
                frame.lastActiveSegment = segment;
                if (feature >= 5) frame.segmentIdPreSkip = true;
            }
        }
    }
    if (frame.baseQIndex != 0) frame.deltaQPresent = bits.flag();
    if (frame.deltaQPresent) {
        frame.deltaQResolution = bits.byte(2);
        if (!frame.allowIntraBlockCopy) frame.deltaLfPresent = bits.flag();
        if (frame.deltaLfPresent) {
            frame.deltaLfResolution = bits.byte(2);
            frame.deltaLfMulti = bits.flag();
        }
    }
    frame.codedLossless = true;
    for (uint8_t segment = 0; segment < 8; ++segment) {
        int32_t index = frame.baseQIndex;
        if ((frame.segmentFeatureMask[segment] & 1U) != 0)
            index = clamp(index + frame.segmentFeature[segment][0], 0, 255);
        if (index != 0) frame.codedLossless = false;
    }
    for (const auto delta : frame.deltaQ)
        if (delta != 0) frame.codedLossless = false;
    frame.allLossless = frame.codedLossless && frame.width == frame.upscaledWidth;
}

void readFilters(Reader& bits, const Av1DecodeSequence& sequence,
                  Av1StillPicture& frame) noexcept {
    if (!frame.codedLossless && !frame.allowIntraBlockCopy) {
        frame.loopFilterLevel[0] = bits.byte(6);
        frame.loopFilterLevel[1] = bits.byte(6);
        if (frame.loopFilterLevel[0] != 0 || frame.loopFilterLevel[1] != 0) {
            frame.loopFilterLevel[2] = bits.byte(6);
            frame.loopFilterLevel[3] = bits.byte(6);
        }
        frame.loopFilterSharpness = bits.byte(3);
        frame.loopFilterDeltaEnabled = bits.flag();
        if (frame.loopFilterDeltaEnabled && bits.flag()) {
            for (auto& delta : frame.loopFilterReferenceDeltas)
                if (bits.flag()) delta = static_cast<int8_t>(bits.signedValue(7));
            for (auto& delta : frame.loopFilterModeDeltas)
                if (bits.flag()) delta = static_cast<int8_t>(bits.signedValue(7));
        }
    }
    if (!frame.codedLossless && !frame.allowIntraBlockCopy && sequence.enableCdef) {
        frame.cdefDamping = static_cast<uint8_t>(bits.get(2) + 3);
        frame.cdefBits = bits.byte(2);
        for (uint32_t i = 0; i < (1U << frame.cdefBits); ++i) {
            frame.cdefYPri[i] = bits.byte(4);
            frame.cdefYSec[i] = bits.byte(2);
            if (frame.cdefYSec[i] == 3) ++frame.cdefYSec[i];
            frame.cdefUvPri[i] = bits.byte(4);
            frame.cdefUvSec[i] = bits.byte(2);
            if (frame.cdefUvSec[i] == 3) ++frame.cdefUvSec[i];
        }
    }
    if (!frame.allLossless && !frame.allowIntraBlockCopy && sequence.enableRestoration) {
        bool usesRestoration = false;
        for (auto& type : frame.restorationType) {
            type = bits.byte(2);
            if (type != 0) usesRestoration = true;
        }
        if (usesRestoration) {
            uint32_t shift = bits.get(1);
            if (sequence.use128x128Superblock) ++shift;
            else if (shift != 0) shift += bits.get(1);
            const bool chroma = frame.restorationType[1] != 0 || frame.restorationType[2] != 0;
            const uint32_t uvShift = chroma ? bits.get(1) : 0;
            frame.restorationUnit[0] = static_cast<uint16_t>(256U >> (2 - shift));
            frame.restorationUnit[1] = static_cast<uint16_t>(frame.restorationUnit[0] >> uvShift);
            frame.restorationUnit[2] = frame.restorationUnit[1];
        }
    }
    frame.txMode = frame.codedLossless ? 0 : (bits.flag() ? 2 : 1);
    frame.reducedTxSet = bits.flag();
}

Result readGrainPoints(Reader& bits, uint8_t maximum, uint8_t& count,
                       uint8_t* values, uint8_t* scaling) noexcept {
    count = bits.byte(4);
    if (!bits.good()) return Result::truncated;
    if (count > maximum) return Result::malformed;
    for (uint8_t i = 0; i < count; ++i) {
        values[i] = bits.byte(8);
        scaling[i] = bits.byte(8);
        if (!bits.good()) return Result::truncated;
        if (i != 0 && values[i] <= values[i - 1]) return Result::malformed;
    }
    return Result::ok;
}

Result readStillGrain(Reader& bits, Av1FilmGrain& grain) noexcept {
    grain.apply = bits.flag();
    if (!grain.apply) return bits.good() ? Result::ok : Result::truncated;
    grain.seed = static_cast<uint16_t>(bits.get(16));
    // Still KEY_FRAME implies update_grain=1, so no reference can supply data.
    Result status = readGrainPoints(bits, 14, grain.yCount, grain.yValue, grain.yScaling);
    if (status != Result::ok) return status;
    grain.chromaScalingFromLuma = bits.flag();
    if (!grain.chromaScalingFromLuma && grain.yCount != 0) {
        status = readGrainPoints(bits, 10, grain.cbCount, grain.cbValue, grain.cbScaling);
        if (status != Result::ok) return status;
        status = readGrainPoints(bits, 10, grain.crCount, grain.crValue, grain.crScaling);
        if (status != Result::ok) return status;
        if ((grain.cbCount == 0) != (grain.crCount == 0)) return Result::malformed;
    }
    grain.scalingShift = static_cast<uint8_t>(bits.get(2) + 8);
    grain.arLag = bits.byte(2);
    const uint32_t yPositions = 2U * grain.arLag * (grain.arLag + 1U);
    const uint32_t chromaPositions = yPositions + (grain.yCount != 0 ? 1U : 0U);
    if (grain.yCount != 0)
        for (uint32_t i = 0; i < yPositions; ++i)
            grain.arY[i] = static_cast<int8_t>(static_cast<int32_t>(bits.get(8)) - 128);
    if (grain.chromaScalingFromLuma || grain.cbCount != 0)
        for (uint32_t i = 0; i < chromaPositions; ++i)
            grain.arCb[i] = static_cast<int8_t>(static_cast<int32_t>(bits.get(8)) - 128);
    if (grain.chromaScalingFromLuma || grain.crCount != 0)
        for (uint32_t i = 0; i < chromaPositions; ++i)
            grain.arCr[i] = static_cast<int8_t>(static_cast<int32_t>(bits.get(8)) - 128);
    grain.arShift = static_cast<uint8_t>(bits.get(2) + 6);
    grain.grainScaleShift = bits.byte(2);
    if (grain.cbCount != 0) {
        grain.cbMultiplier = bits.byte(8);
        grain.cbLumaMultiplier = bits.byte(8);
        grain.cbOffset = static_cast<uint16_t>(bits.get(9));
    }
    if (grain.crCount != 0) {
        grain.crMultiplier = bits.byte(8);
        grain.crLumaMultiplier = bits.byte(8);
        grain.crOffset = static_cast<uint16_t>(bits.get(9));
    }
    grain.overlap = bits.flag();
    grain.clipToRestrictedRange = bits.flag();
    return bits.good() ? Result::ok : Result::truncated;
}

Result readStillHeader(ByteView payload, const Av1DecodeSequence& sequence,
                       bool frameObu, Av1StillPicture& output, size_t& bytes) noexcept {
    const Result input = checkInput(payload);
    if (input != Result::ok) return input;
    if (!sequence.info.reducedStillPictureHeader) return Result::unsupported;
    Av1StillPicture frame{};
    Reader bits(payload);
    frame.disableCdfUpdate = bits.flag();
    frame.allowScreenContentTools = bits.flag();
    // Intra frames infer force_integer_mv=1 after consuming the signaled value.
    if (frame.allowScreenContentTools) bits.get(1);
    frame.upscaledWidth = sequence.info.maxWidth;
    frame.height = sequence.info.maxHeight;
    if (sequence.enableSuperres && bits.flag())
        frame.superresDenominator = static_cast<uint8_t>(bits.get(3) + 9);
    frame.width = (frame.upscaledWidth * 8U + frame.superresDenominator / 2U) /
                  frame.superresDenominator;
    if (bits.flag()) {
        frame.renderWidth = bits.get(16) + 1;
        frame.renderHeight = bits.get(16) + 1;
    } else {
        frame.renderWidth = frame.upscaledWidth;
        frame.renderHeight = frame.height;
    }
    if (!bits.good()) return Result::truncated;
    if (frame.renderWidth > 8192 || frame.renderHeight > 8192) return Result::unsupported;
    if (frame.allowScreenContentTools && frame.width == frame.upscaledWidth)
        frame.allowIntraBlockCopy = bits.flag();
    Result status = readTileInfo(bits, sequence, frame);
    if (status != Result::ok) return status;
    readQuantization(bits, sequence, frame);
    readSegmentation(bits, frame);
    readFilters(bits, sequence, frame);
    if (!bits.good()) return Result::truncated;
    if (sequence.info.filmGrainPresent) {
        status = readStillGrain(bits, frame.grain);
        if (status != Result::ok) return status;
    }
    frame.headerBits = bits.position();
    if (!(frameObu ? bits.zeroAlign() : bits.trailing())) return bits.malformed();
    bytes = bits.position() / 8;
    output = frame;
    return Result::ok;
}
} // namespace

Result parseAv1DecodeSequence(ByteView payload, Av1DecodeSequence& output) noexcept {
    Av1DecodeSequence parsed{};
    // Preserve the established format, bounds and trailing-bits admission. This
    // extraction retains the values that the earlier inspector only skipped.
    Result status = inspectAv1Sequence(payload, parsed.info);
    if (status != Result::ok) return status;
    Reader bits(payload);
    bits.get(5); // profile, still_picture, reduced_still_picture_header.
    if (parsed.info.reducedStillPictureHeader) {
        parsed.level = bits.byte(5);
    } else {
        parsed.timingPresent = bits.flag();
        if (parsed.timingPresent) {
            parsed.displayTick = bits.get(32);
            parsed.timeScale = bits.get(32);
            parsed.equalPictureInterval = bits.flag();
            if (parsed.equalPictureInterval) parsed.ticksPerPictureMinus1 = bits.uvlc();
            parsed.decoderModelPresent = bits.flag();
            if (parsed.decoderModelPresent) {
                parsed.bufferDelayBits = static_cast<uint8_t>(bits.get(5) + 1);
                parsed.decodingTick = bits.get(32);
                parsed.bufferRemovalTimeBits = static_cast<uint8_t>(bits.get(5) + 1);
                parsed.presentationTimeBits = static_cast<uint8_t>(bits.get(5) + 1);
            }
        }
        const bool initialDisplayDelay = bits.flag();
        bits.get(5); // one admitted operating point
        bits.get(12); // operating_point_idc=0
        parsed.level = bits.byte(5);
        if (parsed.level > 7) parsed.tier = bits.byte(1);
        if (parsed.decoderModelPresent) {
            parsed.decoderModelForOperatingPoint = bits.flag();
            if (parsed.decoderModelForOperatingPoint) {
                parsed.decoderBufferDelay = bits.get(parsed.bufferDelayBits);
                parsed.encoderBufferDelay = bits.get(parsed.bufferDelayBits);
                parsed.lowDelayMode = bits.flag();
            }
        }
        if (initialDisplayDelay && bits.flag())
            parsed.initialDisplayDelay = static_cast<uint8_t>(bits.get(4) + 1);
    }
    parsed.widthBits = static_cast<uint8_t>(bits.get(4) + 1);
    parsed.heightBits = static_cast<uint8_t>(bits.get(4) + 1);
    bits.get(parsed.widthBits);
    bits.get(parsed.heightBits);
    if (!parsed.info.reducedStillPictureHeader) parsed.frameIdsPresent = bits.flag();
    if (parsed.frameIdsPresent) {
        parsed.deltaFrameIdBits = static_cast<uint8_t>(bits.get(4) + 2);
        parsed.frameIdBits = static_cast<uint8_t>(parsed.deltaFrameIdBits + bits.get(3) + 1);
    }
    parsed.use128x128Superblock = bits.flag();
    parsed.enableFilterIntra = bits.flag();
    parsed.enableIntraEdgeFilter = bits.flag();
    if (!parsed.info.reducedStillPictureHeader) {
        parsed.enableInterIntraCompound = bits.flag();
        parsed.enableMaskedCompound = bits.flag();
        parsed.enableWarpedMotion = bits.flag();
        parsed.enableDualFilter = bits.flag();
        parsed.enableOrderHint = bits.flag();
        if (parsed.enableOrderHint) {
            parsed.enableJointCompound = bits.flag();
            parsed.enableReferenceFrameMvs = bits.flag();
        }
        parsed.forceScreenContentTools = bits.flag() ? 2 : bits.byte(1);
        if (parsed.forceScreenContentTools != 0)
            parsed.forceIntegerMv = bits.flag() ? 2 : bits.byte(1);
        if (parsed.enableOrderHint) bits.get(3);
    }
    parsed.enableSuperres = bits.flag();
    parsed.enableCdef = bits.flag();
    parsed.enableRestoration = bits.flag();
    bits.get(2); // high_bitdepth, mono_chrome=0 (validated by inspector).
    if (bits.flag()) {
        parsed.colorPrimaries = bits.byte(8);
        parsed.transferCharacteristics = bits.byte(8);
        parsed.matrixCoefficients = bits.byte(8);
    }
    bits.get(1); // color_range
    parsed.chromaSamplePosition = bits.byte(2);
    parsed.separateUvDeltaQ = bits.flag();
    bits.get(1); // film_grain_params_present
    if (!bits.good() || !bits.trailing()) return bits.malformed();
    output = parsed;
    return Result::ok;
}

Result parseAv1TileGroup(ByteView payload, const Av1TileLayout& layout,
                         uint16_t expectedFirst, bool frameObu,
                         Av1TileGroup& output) noexcept {
    Result status = checkInput(payload);
    if (status != Result::ok) return status;
    status = checkTiles(layout);
    if (status != Result::ok) return status;
    const uint32_t total = static_cast<uint32_t>(layout.columns) * layout.rows;
    if (expectedFirst >= total) return Result::invalid_argument;
    Reader bits(payload);
    Av1TileGroup group{};
    const bool explicitRange = total > 1 && bits.flag();
    if (explicitRange) {
        if (frameObu) return Result::malformed;
        group.first = static_cast<uint16_t>(bits.get(layout.columnBits + layout.rowBits));
        group.last = static_cast<uint16_t>(bits.get(layout.columnBits + layout.rowBits));
    } else {
        group.last = static_cast<uint16_t>(total - 1);
    }
    if (!bits.good()) return Result::truncated;
    if (group.first != expectedFirst || group.last < group.first || group.last >= total)
        return Result::malformed;
    if (!bits.zeroAlign()) return bits.malformed();
    size_t offset = bits.position() / 8;
    group.headerBytes = offset;
    for (uint16_t index = group.first; index <= group.last; ++index) {
        size_t size = payload.size - offset;
        if (index != group.last) {
            if (layout.sizeBytes > size) return Result::truncated;
            uint32_t sizeMinusOne = 0;
            for (uint32_t i = 0; i < layout.sizeBytes; ++i)
                sizeMinusOne |= static_cast<uint32_t>(payload.data[offset++]) << (i * 8);
            const uint64_t declared = static_cast<uint64_t>(sizeMinusOne) + 1;
            if (declared > payload.size - offset) return Result::truncated;
            size = static_cast<size_t>(declared);
        }
        if (size == 0) return Result::truncated;
        auto& tile = group.tiles[group.count++];
        tile.index = index;
        tile.row = static_cast<uint16_t>(index / layout.columns);
        tile.column = static_cast<uint16_t>(index % layout.columns);
        tile.miColumnStart = layout.columnStarts[tile.column];
        tile.miColumnEnd = layout.columnStarts[tile.column + 1];
        tile.miRowStart = layout.rowStarts[tile.row];
        tile.miRowEnd = layout.rowStarts[tile.row + 1];
        tile.bytes = {payload.data + offset, size};
        offset += size;
    }
    output = group;
    return Result::ok;
}

Result prepareAv1StillFrame(ByteView packet, Av1StillFrame& output) noexcept {
    Av1ObuList list{};
    Result status = inspectAv1Obus(packet, list);
    if (status != Result::ok) return status;
    Av1StillFrame frame{};
    bool haveSequence = false;
    bool haveHeader = false;
    bool complete = false;
    for (uint32_t i = 0; i < list.count; ++i) {
        const auto& obu = list.obus[i];
        if (obu.type == 1) {
            if (haveSequence || haveHeader) return Result::malformed;
            status = parseAv1DecodeSequence(obu.payload, frame.sequence);
            if (status != Result::ok) return status;
            if (!frame.sequence.info.reducedStillPictureHeader) return Result::unsupported;
            haveSequence = true;
        } else if (obu.type == 2) {
            if (haveSequence || haveHeader) return Result::malformed;
        } else if (obu.type == 3 || obu.type == 6) {
            if (!haveSequence) return Result::missing_reference;
            if (haveHeader || complete) return Result::malformed;
            size_t headerBytes = 0;
            status = readStillHeader(obu.payload, frame.sequence, obu.type == 6,
                                     frame.picture, headerBytes);
            if (status != Result::ok) return status;
            haveHeader = true;
            if (obu.type == 6) {
                Av1TileGroup group{};
                status = parseAv1TileGroup({obu.payload.data + headerBytes,
                                            obu.payload.size - headerBytes},
                                           frame.picture.tiles, 0, true, group);
                if (status != Result::ok) return status;
                for (uint16_t j = 0; j < group.count; ++j) frame.tiles[j] = group.tiles[j];
                frame.tileCount = group.count;
                frame.tileGroupCount = 1;
                complete = true;
            }
        } else if (obu.type == 4) {
            if (!haveHeader || complete) return Result::malformed;
            Av1TileGroup group{};
            status = parseAv1TileGroup(obu.payload, frame.picture.tiles,
                                       frame.tileCount, false, group);
            if (status != Result::ok) return status;
            for (uint16_t j = 0; j < group.count; ++j)
                frame.tiles[frame.tileCount++] = group.tiles[j];
            ++frame.tileGroupCount;
            complete = frame.tileCount == frame.picture.tiles.columns * frame.picture.tiles.rows;
        } else if (obu.type != 5 && obu.type != 15) {
            return Result::unsupported;
        }
    }
    if (!complete) return Result::truncated;
    output = frame;
    return Result::ok;
}
} // namespace imb::core
