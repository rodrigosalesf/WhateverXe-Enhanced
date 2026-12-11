// SPDX-License-Identifier: MIT
#pragma once

#include "Bitstream.hpp"

namespace imb::core {

// Parameters retained from sequence_header_obu for frame-header consumers.
// The admitted format matches inspectAv1Sequence: Main 4:2:0, 8/10 bits,
// one operating point with idc zero. No encoder/kernel payload is linked.
struct Av1DecodeSequence {
    Av1SequenceInfo info{};
    uint32_t displayTick{};
    uint32_t timeScale{};
    uint32_t ticksPerPictureMinus1{};
    uint32_t decodingTick{};
    uint32_t decoderBufferDelay{};
    uint32_t encoderBufferDelay{};
    uint8_t widthBits{};
    uint8_t heightBits{};
    uint8_t level{};
    uint8_t tier{};
    uint8_t bufferDelayBits{};
    uint8_t bufferRemovalTimeBits{};
    uint8_t presentationTimeBits{};
    uint8_t initialDisplayDelay{};
    uint8_t deltaFrameIdBits{};
    uint8_t frameIdBits{};
    uint8_t forceScreenContentTools{2};
    uint8_t forceIntegerMv{2};
    uint8_t colorPrimaries{2};
    uint8_t transferCharacteristics{2};
    uint8_t matrixCoefficients{2};
    uint8_t chromaSamplePosition{};
    bool timingPresent{};
    bool equalPictureInterval{};
    bool decoderModelPresent{};
    bool decoderModelForOperatingPoint{};
    bool lowDelayMode{};
    bool frameIdsPresent{};
    bool use128x128Superblock{};
    bool enableFilterIntra{};
    bool enableIntraEdgeFilter{};
    bool enableInterIntraCompound{};
    bool enableMaskedCompound{};
    bool enableWarpedMotion{};
    bool enableDualFilter{};
    bool enableOrderHint{};
    bool enableJointCompound{};
    bool enableReferenceFrameMvs{};
    bool enableSuperres{};
    bool enableCdef{};
    bool enableRestoration{};
    bool separateUvDeltaQ{};
};

Result parseAv1DecodeSequence(ByteView payload, Av1DecodeSequence& output) noexcept;

constexpr uint16_t kAv1MaxTiles = 512;

struct Av1TileLayout {
    uint16_t columns{};
    uint16_t rows{};
    uint16_t contextUpdateTile{};
    uint8_t columnBits{};
    uint8_t rowBits{};
    uint8_t sizeBytes{};
    uint32_t miColumns{};
    uint32_t miRows{};
    uint32_t columnStarts[65]{};
    uint32_t rowStarts[65]{};
    bool uniform{};
};

struct Av1Tile {
    ByteView bytes{}; // Borrowed; caller retains the complete packet.
    uint16_t index{};
    uint16_t column{};
    uint16_t row{};
    uint32_t miColumnStart{};
    uint32_t miColumnEnd{};
    uint32_t miRowStart{};
    uint32_t miRowEnd{};
};

struct Av1TileGroup {
    Av1Tile tiles[kAv1MaxTiles]{};
    uint16_t first{};
    uint16_t last{};
    uint16_t count{};
    size_t headerBytes{};
};

// Splits complete tile_group_obu payloads. expectedFirst enforces the AV1
// contiguous tile-group order; frameObu disallows a partial group in OBU_FRAME.
// This validates framing and geometry, not entropy-coded tile symbols.
Result parseAv1TileGroup(ByteView payload, const Av1TileLayout& layout,
                         uint16_t expectedFirst, bool frameObu,
                         Av1TileGroup& output) noexcept;

struct Av1FilmGrain {
    uint16_t seed{};
    uint8_t yCount{};
    uint8_t cbCount{};
    uint8_t crCount{};
    uint8_t yValue[14]{};
    uint8_t yScaling[14]{};
    uint8_t cbValue[10]{};
    uint8_t cbScaling[10]{};
    uint8_t crValue[10]{};
    uint8_t crScaling[10]{};
    int8_t arY[24]{};
    int8_t arCb[25]{};
    int8_t arCr[25]{};
    uint8_t scalingShift{};
    uint8_t arLag{};
    uint8_t arShift{};
    uint8_t grainScaleShift{};
    uint8_t cbMultiplier{};
    uint8_t cbLumaMultiplier{};
    uint16_t cbOffset{};
    uint8_t crMultiplier{};
    uint8_t crLumaMultiplier{};
    uint16_t crOffset{};
    bool apply{};
    bool chromaScalingFromLuma{};
    bool overlap{};
    bool clipToRestrictedRange{};
};

// A complete uncompressed header for the explicitly admitted reduced-still
// KEY_FRAME subset. Inferred key-frame fields (refresh=0xff, intra, show=1,
// no references, no frame-end CDF adaptation) are fixed by this type's contract.
struct Av1StillPicture {
    uint32_t width{};
    uint32_t height{};
    uint32_t upscaledWidth{};
    uint32_t renderWidth{};
    uint32_t renderHeight{};
    Av1TileLayout tiles{};
    Av1FilmGrain grain{};
    size_t headerBits{};
    uint8_t superresDenominator{8};
    uint8_t baseQIndex{};
    int8_t deltaQ[5]{}; // Y DC, U DC, U AC, V DC, V AC.
    uint8_t qMatrix[3]{};
    uint8_t segmentFeatureMask[8]{};
    int16_t segmentFeature[8][8]{};
    uint8_t lastActiveSegment{};
    uint8_t deltaQResolution{};
    uint8_t deltaLfResolution{};
    uint8_t loopFilterLevel[4]{};
    uint8_t loopFilterSharpness{};
    int8_t loopFilterReferenceDeltas[8]{1, 0, 0, 0, -1, 0, -1, -1};
    int8_t loopFilterModeDeltas[2]{};
    uint8_t cdefDamping{3};
    uint8_t cdefBits{};
    uint8_t cdefYPri[8]{};
    uint8_t cdefYSec[8]{};
    uint8_t cdefUvPri[8]{};
    uint8_t cdefUvSec[8]{};
    uint8_t restorationType[3]{}; // Bitstream lr_type: none/switchable/Wiener/SGR.
    uint16_t restorationUnit[3]{};
    uint8_t txMode{}; // 0 only-4x4, 1 largest, 2 select.
    bool disableCdfUpdate{};
    bool allowScreenContentTools{};
    bool allowIntraBlockCopy{};
    bool useQMatrix{};
    bool segmentationEnabled{};
    bool segmentIdPreSkip{};
    bool deltaQPresent{};
    bool deltaLfPresent{};
    bool deltaLfMulti{};
    bool codedLossless{};
    bool allLossless{};
    bool loopFilterDeltaEnabled{true};
    bool reducedTxSet{};
};

struct Av1StillFrame {
    Av1DecodeSequence sequence{};
    Av1StillPicture picture{};
    Av1Tile tiles[kAv1MaxTiles]{};
    uint16_t tileCount{};
    uint16_t tileGroupCount{};
};

// Parses one self-contained low-overhead packet containing a reduced-still
// sequence and either OBU_FRAME or FRAME_HEADER followed by contiguous groups.
// Every admitted frame header field is parsed; inter/video sequences, redundant
// headers and tile lists explicitly reject. Metadata/padding remain opaque.
// Does not decode tile entropy, produce pixels, update references or submit GPU
// work. Film grain parameters are retained but synthesis is not implemented.
// All output objects remain unchanged on failure. Input lifetime is caller-owned.
Result prepareAv1StillFrame(ByteView packet, Av1StillFrame& output) noexcept;

} // namespace imb::core
