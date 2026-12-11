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

void readSegmentation(Reader& bits, Av1StillPicture& frame,
                      const Av1StillPicture* previous = nullptr,
                      Av1Picture* video = nullptr) noexcept {
    frame.segmentationEnabled = bits.flag();
    bool updateData = true;
    if (frame.segmentationEnabled) {
        bool updateMap = true;
        bool temporalUpdate = false;
        if (previous != nullptr) {
            updateMap = bits.flag();
            if (updateMap) temporalUpdate = bits.flag();
            updateData = bits.flag();
        }
        if (video != nullptr) {
            video->segmentationUpdateMap = updateMap;
            video->segmentationTemporalUpdate = temporalUpdate;
            video->segmentationUpdateData = updateData;
        }
        if (!updateData && previous != nullptr) {
            for (uint8_t segment = 0; segment < 8; ++segment) {
                frame.segmentFeatureMask[segment] = previous->segmentFeatureMask[segment];
                for (uint8_t feature = 0; feature < 8; ++feature)
                    frame.segmentFeature[segment][feature] = previous->segmentFeature[segment][feature];
            }
        }
        // A missing primary reference implies explicit new data, as in the
        // original reduced-still path. Reference inheritance never invents a
        // segment-ID map: a real decoder must provide that separate resource.
        if (updateData)
        for (uint8_t segment = 0; segment < 8; ++segment) {
            for (uint8_t feature = 0; feature < 8; ++feature) {
                if (!bits.flag()) continue;
                frame.segmentFeatureMask[segment] |= static_cast<uint8_t>(1U << feature);
                const uint32_t width = feature == 0 ? 8U : (feature < 5 ? 6U : (feature == 5 ? 3U : 0U));
                const int32_t limit = feature == 0 ? 255 : (feature < 5 ? 63 : (feature == 5 ? 7 : 0));
                const int32_t value = feature < 5 ? bits.signedValue(width + 1) :
                                                   static_cast<int32_t>(bits.get(width));
                frame.segmentFeature[segment][feature] = static_cast<int16_t>(clamp(value, -limit, limit));
            }
        }
    }
    for (uint8_t segment = 0; segment < 8; ++segment) {
        if (frame.segmentFeatureMask[segment] != 0) frame.lastActiveSegment = segment;
        if ((frame.segmentFeatureMask[segment] & 0xe0U) != 0) frame.segmentIdPreSkip = true;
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
                  Av1StillPicture& frame, bool readReducedTx = true) noexcept {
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
    if (readReducedTx) frame.reducedTxSet = bits.flag();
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

Result readGrainData(Reader& bits, Av1FilmGrain& grain) noexcept {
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

Result readStillGrain(Reader& bits, Av1FilmGrain& grain) noexcept {
    grain.apply = bits.flag();
    if (!grain.apply) return bits.good() ? Result::ok : Result::truncated;
    grain.seed = static_cast<uint16_t>(bits.get(16));
    // Still KEY_FRAME implies update_grain=1, so no reference can supply data.
    return readGrainData(bits, grain);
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
    if (!bits.good()) return Result::truncated;
    if (frame.codedLossless && frame.deltaQPresent) return Result::malformed;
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

namespace {
bool sameSequence(const Av1DecodeSequence& a, const Av1DecodeSequence& b) noexcept {
#define AV1_SAME(field) if (a.field != b.field) return false
    AV1_SAME(info.maxWidth); AV1_SAME(info.maxHeight); AV1_SAME(info.profile);
    AV1_SAME(info.bitDepth); AV1_SAME(info.orderHintBits); AV1_SAME(info.reducedStillPictureHeader);
    AV1_SAME(info.stillPicture); AV1_SAME(info.filmGrainPresent); AV1_SAME(info.fullRange);
    AV1_SAME(displayTick); AV1_SAME(timeScale); AV1_SAME(ticksPerPictureMinus1);
    AV1_SAME(decodingTick); AV1_SAME(decoderBufferDelay); AV1_SAME(encoderBufferDelay);
    AV1_SAME(widthBits); AV1_SAME(heightBits); AV1_SAME(level); AV1_SAME(tier);
    AV1_SAME(bufferDelayBits); AV1_SAME(bufferRemovalTimeBits); AV1_SAME(presentationTimeBits);
    AV1_SAME(initialDisplayDelay); AV1_SAME(deltaFrameIdBits); AV1_SAME(frameIdBits);
    AV1_SAME(forceScreenContentTools); AV1_SAME(forceIntegerMv); AV1_SAME(colorPrimaries);
    AV1_SAME(transferCharacteristics); AV1_SAME(matrixCoefficients); AV1_SAME(chromaSamplePosition);
    AV1_SAME(timingPresent); AV1_SAME(equalPictureInterval); AV1_SAME(decoderModelPresent);
    AV1_SAME(decoderModelForOperatingPoint); AV1_SAME(lowDelayMode); AV1_SAME(frameIdsPresent);
    AV1_SAME(use128x128Superblock); AV1_SAME(enableFilterIntra); AV1_SAME(enableIntraEdgeFilter);
    AV1_SAME(enableInterIntraCompound); AV1_SAME(enableMaskedCompound); AV1_SAME(enableWarpedMotion);
    AV1_SAME(enableDualFilter); AV1_SAME(enableOrderHint); AV1_SAME(enableJointCompound);
    AV1_SAME(enableReferenceFrameMvs); AV1_SAME(enableSuperres); AV1_SAME(enableCdef);
    AV1_SAME(enableRestoration); AV1_SAME(separateUvDeltaQ);
#undef AV1_SAME
    return true;
}

int32_t relativeHint(uint32_t a, uint32_t b, uint8_t bits) noexcept {
    if (bits == 0) return 0;
    const uint32_t difference = a - b;
    const uint32_t sign = 1U << (bits - 1);
    return static_cast<int32_t>(difference & (sign - 1)) - static_cast<int32_t>(difference & sign);
}

// The order-hint search deliberately includes all eight slots as prescribed by
// the spec. Validity is checked for every selected reference afterwards.
Result shortReferences(Reader& bits, const Av1Reference* refs, Av1Picture& frame) noexcept {
    const uint8_t last = bits.byte(3);
    const uint8_t golden = bits.byte(3);
    if (!bits.good()) return Result::truncated;
    int32_t hints[8]{};
    bool used[8]{};
    int indices[7]{-1, -1, -1, -1, -1, -1, -1};
    indices[0] = last;
    indices[3] = golden;
    used[last] = used[golden] = true;
    for (uint8_t i = 0; i < 8; ++i)
        hints[i] = relativeHint(refs[i].orderHint, frame.orderHint, frame.sequence.info.orderHintBits);
    if (hints[last] >= 0 || hints[golden] >= 0) return Result::malformed;
    const auto choose = [&](bool backward, bool latest) noexcept -> int {
        int found = -1;
        for (int i = 0; i < 8; ++i) {
            if (used[i] || (hints[i] >= 0) != backward) continue;
            if (found < 0 || (latest ? hints[i] >= hints[found] : hints[i] < hints[found])) found = i;
        }
        if (found >= 0) used[found] = true;
        return found;
    };
    indices[6] = choose(true, true);
    indices[4] = choose(true, false);
    indices[5] = choose(true, false);
    constexpr uint8_t forwardOrder[]{1, 2, 4, 5, 6};
    for (const uint8_t index : forwardOrder)
        if (indices[index] < 0) indices[index] = choose(false, true);
    int earliest = 0;
    for (int i = 1; i < 8; ++i)
        if (hints[i] < hints[earliest]) earliest = i;
    for (uint8_t i = 0; i < 7; ++i)
        frame.referenceIndices[i] = static_cast<uint8_t>(indices[i] < 0 ? earliest : indices[i]);
    return Result::ok;
}

void superresSize(Reader& bits, const Av1DecodeSequence& sequence,
                   Av1StillPicture& frame) noexcept {
    if (sequence.enableSuperres && bits.flag())
        frame.superresDenominator = static_cast<uint8_t>(bits.get(3) + 9);
    frame.width = (frame.upscaledWidth * 8U + frame.superresDenominator / 2U) / frame.superresDenominator;
}

void explicitSize(Reader& bits, const Av1DecodeSequence& sequence,
                   bool overrideSize, Av1StillPicture& frame) noexcept {
    frame.upscaledWidth = overrideSize ? bits.get(sequence.widthBits) + 1 : sequence.info.maxWidth;
    frame.height = overrideSize ? bits.get(sequence.heightBits) + 1 : sequence.info.maxHeight;
    superresSize(bits, sequence, frame);
    if (bits.flag()) {
        frame.renderWidth = bits.get(16) + 1;
        frame.renderHeight = bits.get(16) + 1;
    } else {
        frame.renderWidth = frame.upscaledWidth;
        frame.renderHeight = frame.height;
    }
}

void readSkipMode(Reader& bits, const Av1Reference* refs, Av1Picture& frame) noexcept {
    if (!frame.referenceSelect || !frame.sequence.enableOrderHint) return;
    int forward = -1, backward = -1, second = -1;
    const uint8_t width = frame.sequence.info.orderHintBits;
    const auto hint = [&](int i) noexcept { return refs[frame.referenceIndices[i]].orderHint; };
    for (int i = 0; i < 7; ++i) {
        const int32_t distance = relativeHint(hint(i), frame.orderHint, width);
        if (distance < 0 && (forward < 0 || relativeHint(hint(i), hint(forward), width) > 0)) forward = i;
        if (distance > 0 && (backward < 0 || relativeHint(hint(i), hint(backward), width) < 0)) backward = i;
    }
    if (forward < 0) return;
    if (backward >= 0) second = backward;
    else {
        for (int i = 0; i < 7; ++i)
            if (relativeHint(hint(i), hint(forward), width) < 0 &&
                (second < 0 || relativeHint(hint(i), hint(second), width) > 0)) second = i;
    }
    if (second >= 0) {
        frame.skipModeReferences[0] = static_cast<uint8_t>(1 + (forward < second ? forward : second));
        frame.skipModeReferences[1] = static_cast<uint8_t>(1 + (forward > second ? forward : second));
        frame.skipModePresent = bits.flag();
    }
}

Result videoGrain(Reader& bits, const Av1Reference* refs, Av1Picture& frame) noexcept {
    if (!frame.sequence.info.filmGrainPresent || (!frame.showFrame && !frame.showableFrame))
        return Result::ok;
    auto& grain = frame.picture.grain;
    grain.apply = bits.flag();
    if (!grain.apply) return bits.good() ? Result::ok : Result::truncated;
    grain.seed = static_cast<uint16_t>(bits.get(16));
    const bool update = frame.frameType != 1 || bits.flag();
    if (!bits.good()) return Result::truncated;
    if (update) return readGrainData(bits, grain);
    frame.grainReference = bits.byte(3);
    if (!bits.good()) return Result::truncated;
    bool selectedReference = false;
    for (const auto index : frame.referenceIndices)
        if (index == frame.grainReference) selectedReference = true;
    if (!selectedReference) return Result::malformed;
    const auto& reference = refs[frame.grainReference];
    if (!reference.valid) return Result::missing_reference;
    const uint16_t seed = grain.seed;
    grain = reference.picture.grain;
    // load_grain_params reuses parameter data, not the current apply_grain bit.
    // A reference with no grain is legal and supplies zero-initialized data.
    grain.apply = true;
    grain.seed = seed;
    frame.grainReused = true;
    return Result::ok;
}

Result videoHeader(ByteView payload, bool frameObu, Av1Reference* refs,
                    uint32_t previousFrameId, bool havePreviousFrameId,
                    Av1Picture& frame, size_t& headerBytes) noexcept {
    Result status = checkInput(payload);
    if (status != Result::ok) return status;
    const auto& sequence = frame.sequence;
    auto& picture = frame.picture;
    if (sequence.info.reducedStillPictureHeader) {
        status = readStillHeader(payload, sequence, frameObu, picture, headerBytes);
        if (status != Result::ok) return status;
        frame.showFrame = true;
        frame.errorResilient = true;
        frame.forceIntegerMv = true;
        frame.refreshFrameFlags = 0xff;
        frame.disableFrameEndUpdateCdf = true;
        frame.segmentationUpdateMap = picture.segmentationEnabled;
        frame.segmentationUpdateData = picture.segmentationEnabled;
        frame.cdf.adaptDuringTiles = !picture.disableCdfUpdate;
        frame.cdf.contextUpdateTile = picture.tiles.contextUpdateTile;
        return Result::ok;
    }
    Reader bits(payload);
    frame.showExisting = bits.flag();
    if (frame.showExisting) {
        if (frameObu) return Result::malformed; // AV1 6.8.2 forbids this combination.
        frame.showExistingIndex = bits.byte(3);
        if (sequence.decoderModelPresent && !sequence.equalPictureInterval)
            frame.presentationTime = bits.get(sequence.presentationTimeBits);
        uint32_t displayId = 0;
        if (sequence.frameIdsPresent) displayId = bits.get(sequence.frameIdBits);
        if (!bits.good()) return Result::truncated;
        const auto& shown = refs[frame.showExistingIndex];
        if (!shown.valid) return Result::missing_reference;
        if (!shown.showable || (sequence.frameIdsPresent && displayId != shown.frameId))
            return Result::malformed;
        frame.frameType = shown.frameType;
        frame.picture = shown.picture;
        frame.currentFrameId = shown.frameId;
        frame.orderHint = shown.orderHint;
        frame.showFrame = true;
        frame.showableFrame = shown.showable;
        frame.refreshFrameFlags = shown.frameType == 0 ? 0xff : 0;
        frame.cdf.source = Av1CdfSource::reference;
        frame.cdf.referenceSlot = frame.showExistingIndex;
        frame.cdf.referenceSerial = shown.serial;
        frame.picture.headerBits = bits.position();
        if (!bits.trailing()) return bits.malformed();
        headerBytes = bits.position() / 8;
        return Result::ok;
    }
    frame.frameType = bits.byte(2);
    const bool intra = frame.frameType == 0 || frame.frameType == 2;
    frame.showFrame = bits.flag();
    if (!bits.good()) return Result::truncated;
    if (sequence.info.stillPicture && (frame.frameType != 0 || !frame.showFrame))
        return Result::malformed;
    if (frame.showFrame && sequence.decoderModelPresent && !sequence.equalPictureInterval)
        frame.presentationTime = bits.get(sequence.presentationTimeBits);
    frame.showableFrame = frame.showFrame ? frame.frameType != 0 : bits.flag();
    frame.errorResilient = frame.frameType == 3 || (frame.frameType == 0 && frame.showFrame) || bits.flag();
    if (frame.frameType == 0 && frame.showFrame)
        for (uint8_t i = 0; i < 8; ++i) refs[i] = {};
    picture.disableCdfUpdate = bits.flag();
    picture.allowScreenContentTools = sequence.forceScreenContentTools == 2 ?
                                     bits.flag() : sequence.forceScreenContentTools != 0;
    if (picture.allowScreenContentTools)
        frame.forceIntegerMv = sequence.forceIntegerMv == 2 ? bits.flag() : sequence.forceIntegerMv != 0;
    if (intra) frame.forceIntegerMv = true;
    if (sequence.frameIdsPresent) {
        frame.currentFrameId = bits.get(sequence.frameIdBits);
        if (!bits.good()) return Result::truncated;
        const uint32_t modulus = 1U << sequence.frameIdBits;
        if (havePreviousFrameId && !(frame.frameType == 0 && frame.showFrame)) {
            const uint32_t difference = (frame.currentFrameId + modulus - previousFrameId) % modulus;
            if (difference == 0 || difference >= modulus / 2) return Result::malformed;
        }
        const uint32_t window = 1U << sequence.deltaFrameIdBits;
        for (uint8_t i = 0; i < 8; ++i) {
            const uint32_t age = (frame.currentFrameId + modulus - refs[i].frameId) % modulus;
            if (age > window) refs[i].valid = false;
        }
    }
    const bool overrideSize = frame.frameType == 3 || bits.flag();
    frame.orderHint = bits.get(sequence.info.orderHintBits);
    if (!intra && !frame.errorResilient) frame.primaryReference = bits.byte(3);
    if (sequence.decoderModelPresent && bits.flag() && sequence.decoderModelForOperatingPoint)
        frame.bufferRemovalTime = bits.get(sequence.bufferRemovalTimeBits);
    frame.refreshFrameFlags = frame.frameType == 3 || (frame.frameType == 0 && frame.showFrame) ?
                              0xff : bits.byte(8);
    if (frame.frameType == 2 && frame.refreshFrameFlags == 0xff) return Result::malformed;
    if ((!intra || frame.refreshFrameFlags != 0xff) && frame.errorResilient && sequence.enableOrderHint) {
        for (uint8_t i = 0; i < 8; ++i)
            if (bits.get(sequence.info.orderHintBits) != refs[i].orderHint) refs[i].valid = false;
    }
    if (!bits.good()) return Result::truncated;
    if (intra) {
        explicitSize(bits, sequence, overrideSize, picture);
        if (picture.allowScreenContentTools && picture.upscaledWidth == picture.width)
            picture.allowIntraBlockCopy = bits.flag();
    } else {
        const bool shortSignaling = sequence.enableOrderHint && bits.flag();
        if (shortSignaling) {
            status = shortReferences(bits, refs, frame);
            if (status != Result::ok) return status;
        }
        for (uint8_t i = 0; i < 7; ++i) {
            if (!shortSignaling) frame.referenceIndices[i] = bits.byte(3);
            const auto& reference = refs[frame.referenceIndices[i]];
            if (sequence.frameIdsPresent) {
                const uint32_t delta = bits.get(sequence.deltaFrameIdBits) + 1;
                const uint32_t modulus = 1U << sequence.frameIdBits;
                if (!bits.good()) return Result::truncated;
                if (reference.frameId != (frame.currentFrameId + modulus - delta) % modulus)
                    return Result::missing_reference;
            }
            if (!bits.good()) return Result::truncated;
            if (!reference.valid) return Result::missing_reference;
            frame.referenceSerials[i] = reference.serial;
        }
        bool inheritedSize = false;
        if (overrideSize && !frame.errorResilient) {
            for (uint8_t i = 0; i < 7; ++i) {
                if (!bits.flag()) continue;
                const auto& prior = refs[frame.referenceIndices[i]].picture;
                picture.upscaledWidth = prior.upscaledWidth;
                picture.height = prior.height;
                picture.renderWidth = prior.renderWidth;
                picture.renderHeight = prior.renderHeight;
                inheritedSize = true;
                superresSize(bits, sequence, picture);
                break;
            }
        }
        if (!inheritedSize) explicitSize(bits, sequence, overrideSize, picture);
        if (!frame.forceIntegerMv) frame.allowHighPrecisionMv = bits.flag();
        frame.interpolationFilter = bits.flag() ? 4 : bits.byte(2);
        frame.motionModeSwitchable = bits.flag();
        if (!frame.errorResilient && sequence.enableReferenceFrameMvs)
            frame.useReferenceFrameMvs = bits.flag();
    }
    if (!bits.good()) return Result::truncated;
    if (picture.upscaledWidth > sequence.info.maxWidth || picture.height > sequence.info.maxHeight)
        return Result::malformed;
    if (picture.renderWidth > 8192 || picture.renderHeight > 8192) return Result::unsupported;
    if (!intra) {
        for (const auto index : frame.referenceIndices) {
            const auto& prior = refs[index].picture;
            if (picture.width * 2 < prior.upscaledWidth || picture.height * 2 < prior.height ||
                picture.width > prior.upscaledWidth * 16 || picture.height > prior.height * 16)
                return Result::malformed;
        }
    }
    frame.disableFrameEndUpdateCdf = picture.disableCdfUpdate || bits.flag();
    const Av1StillPicture* previous = nullptr;
    if (frame.primaryReference != 7) {
        const uint8_t index = frame.referenceIndices[frame.primaryReference];
        previous = &refs[index].picture;
        frame.cdf.source = Av1CdfSource::reference;
        frame.cdf.referenceSlot = index;
        frame.cdf.referenceSerial = refs[index].serial;
        for (uint8_t i = 0; i < 8; ++i)
            picture.loopFilterReferenceDeltas[i] = previous->loopFilterReferenceDeltas[i];
        for (uint8_t i = 0; i < 2; ++i)
            picture.loopFilterModeDeltas[i] = previous->loopFilterModeDeltas[i];
    }
    status = readTileInfo(bits, sequence, picture);
    if (status != Result::ok) return status;
    readQuantization(bits, sequence, picture);
    readSegmentation(bits, picture, previous, &frame);
    if (!bits.good()) return Result::truncated;
    if (picture.codedLossless && picture.deltaQPresent) return Result::malformed;
    if (picture.codedLossless || picture.allowIntraBlockCopy) {
        constexpr int8_t defaults[8]{1, 0, 0, 0, -1, 0, -1, -1};
        for (uint8_t i = 0; i < 8; ++i) picture.loopFilterReferenceDeltas[i] = defaults[i];
        picture.loopFilterModeDeltas[0] = picture.loopFilterModeDeltas[1] = 0;
    }
    readFilters(bits, sequence, picture, false);
    if (!intra) {
        frame.referenceSelect = bits.flag();
        readSkipMode(bits, refs, frame);
        if (!frame.errorResilient && sequence.enableWarpedMotion) frame.allowWarpedMotion = bits.flag();
    }
    picture.reducedTxSet = bits.flag();
    if (!intra) {
        // Explicitly bounded first video subset: no guessed motion parameters.
        // Nonidentity global transforms require the subexponential predictor
        // parser and retained transform history before they can be admitted.
        for (uint8_t i = 0; i < 7; ++i)
            if (bits.flag()) return Result::unsupported;
    }
    if (!bits.good()) return Result::truncated;
    status = videoGrain(bits, refs, frame);
    if (status != Result::ok) return status;
    frame.cdf.adaptDuringTiles = !picture.disableCdfUpdate;
    frame.cdf.updateAtFrameEnd = !frame.disableFrameEndUpdateCdf;
    frame.cdf.contextUpdateTile = picture.tiles.contextUpdateTile;
    picture.headerBits = bits.position();
    if (!(frameObu ? bits.zeroAlign() : bits.trailing())) return bits.malformed();
    headerBytes = bits.position() / 8;
    return Result::ok;
}
} // namespace

Result Av1Frontend::prepare(ByteView packet, Av1Picture& output) noexcept {
    if (pending() || eos_) return Result::invalid_argument;
    if (nextSerial_ == UINT64_MAX || state_.parsedFrames == UINT64_MAX ||
        state_.codedFrames == UINT64_MAX || state_.displayFrames == UINT64_MAX)
        return Result::limit_exceeded;
    if (packet.size > 32U * 1024U * 1024U) return Result::limit_exceeded;
    Av1ObuList list{};
    Result status = inspectAv1Obus(packet, list);
    if (status != Result::ok) return status;
    State next = state_;
    Av1Picture frame{};
    frame.sequence = next.sequence;
    bool haveSequenceInPacket = false, haveHeader = false, complete = false;
    for (uint32_t i = 0; i < list.count; ++i) {
        const auto& obu = list.obus[i];
        if (obu.type == 1) {
            if (haveSequenceInPacket || haveHeader) return Result::malformed;
            Av1DecodeSequence sequence{};
            status = parseAv1DecodeSequence(obu.payload, sequence);
            if (status != Result::ok) return status;
            frame.sequenceChanged = !next.sequenceValid || !sameSequence(sequence, next.sequence);
            if (frame.sequenceChanged) {
                for (auto& reference : next.references) reference = {};
                next.havePreviousFrameId = false;
            }
            next.sequence = frame.sequence = sequence;
            next.sequenceValid = haveSequenceInPacket = true;
        } else if (obu.type == 2) {
            if (haveHeader) return Result::malformed;
        } else if (obu.type == 3 || obu.type == 6) {
            if (!next.sequenceValid) return Result::missing_reference;
            if (haveHeader || complete) return Result::malformed;
            size_t headerBytes = 0;
            status = videoHeader(obu.payload, obu.type == 6, next.references,
                                 next.previousFrameId, next.havePreviousFrameId, frame, headerBytes);
            if (status != Result::ok) return status;
            if (frame.sequenceChanged && (frame.showExisting || frame.frameType != 0 || !frame.showFrame))
                return Result::unsupported;
            haveHeader = true;
            if (frame.showExisting) complete = true;
            else if (obu.type == 6) {
                Av1TileGroup group{};
                status = parseAv1TileGroup({obu.payload.data + headerBytes, obu.payload.size - headerBytes},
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
            status = parseAv1TileGroup(obu.payload, frame.picture.tiles, frame.tileCount, false, group);
            if (status != Result::ok) return status;
            for (uint16_t j = 0; j < group.count; ++j) frame.tiles[frame.tileCount++] = group.tiles[j];
            ++frame.tileGroupCount;
            complete = frame.tileCount == frame.picture.tiles.columns * frame.picture.tiles.rows;
        } else if (obu.type != 5 && obu.type != 15) return Result::unsupported;
    }
    if (!complete) return Result::truncated;
    frame.serial = nextSerial_;
    frame.epoch = epoch_;
    frame.codedFrameIndex = next.codedFrames;
    frame.displayIndex = next.displayFrames;
    frame.packetBytes = static_cast<uint32_t>(packet.size);
    frame.resolutionChanged = next.previousWidth != 0 &&
        (next.previousWidth != frame.picture.width || next.previousHeight != frame.picture.height);
    ++next.parsedFrames;
    if (frame.showFrame) ++next.displayFrames;
    if (!frame.showExisting) {
        ++next.codedFrames;
        next.previousFrameId = frame.currentFrameId;
        next.havePreviousFrameId = true;
        next.previousWidth = frame.picture.width;
        next.previousHeight = frame.picture.height;
    }
    Av1Reference reference{};
    if (frame.showExisting) {
        reference = next.references[frame.showExistingIndex];
        // A showable key can be displayed through show-existing only once,
        // including aliases in other slots. Refreshing all slots preserves this.
        if (reference.frameType == 0) {
            reference.showable = false;
            next.previousFrameId = reference.frameId;
            next.havePreviousFrameId = true;
            next.previousWidth = reference.picture.width;
            next.previousHeight = reference.picture.height;
        }
    } else {
        reference.picture = frame.picture;
        reference.serial = frame.serial;
        reference.frameId = frame.currentFrameId;
        reference.orderHint = frame.orderHint;
        reference.frameType = frame.frameType;
        reference.showable = frame.showableFrame;
        reference.valid = true;
    }
    for (uint8_t i = 0; i < 8; ++i)
        if ((frame.refreshFrameFlags & (1U << i)) != 0) next.references[i] = reference;
    candidate_ = next;
    pendingSerial_ = nextSerial_++;
    output = frame;
    return Result::ok;
}

Result Av1Frontend::commitSyntax(uint64_t serial) noexcept {
    if (serial == 0 || serial != pendingSerial_) return Result::invalid_argument;
    state_ = candidate_;
    candidate_ = {};
    pendingSerial_ = 0;
    return Result::ok;
}

Result Av1Frontend::cancel(uint64_t serial) noexcept {
    if (serial == 0 || serial != pendingSerial_) return Result::invalid_argument;
    candidate_ = {};
    pendingSerial_ = 0;
    return Result::ok;
}

Result Av1Frontend::flush() noexcept {
    if (epoch_ == UINT64_MAX) return Result::limit_exceeded;
    state_ = {};
    candidate_ = {};
    pendingSerial_ = 0;
    eos_ = false;
    ++epoch_;
    return Result::ok;
}

Result Av1Frontend::endOfStream() noexcept {
    if (pending()) return Result::invalid_argument;
    eos_ = true;
    return Result::ok;
}

} // namespace imb::core
