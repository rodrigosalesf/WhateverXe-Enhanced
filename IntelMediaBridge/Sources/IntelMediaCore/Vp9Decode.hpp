// SPDX-License-Identifier: MIT
#pragma once

#include "Bitstream.hpp"
#include "Vp9CompressedHeader.hpp"

namespace imb::core {

// Syntax state and iHD-compatible picture preparation. These structures contain
// no GPU addresses, resource handles, commands, fences, or decoded surfaces.
struct Vp9LoopFilter {
    uint8_t level{};
    uint8_t sharpness{};
    bool deltaEnabled{};
    bool deltaUpdate{};
    int8_t referenceDeltas[4]{1, 0, -1, -1};
    int8_t modeDeltas[2]{};
};

struct Vp9Segmentation {
    bool enabled{};
    bool updateMap{};
    bool temporalUpdate{};
    bool updateData{};
    bool absoluteValues{};
    uint8_t treeProbabilities[7]{255, 255, 255, 255, 255, 255, 255};
    uint8_t predictionProbabilities[3]{255, 255, 255};
    bool featureEnabled[8][4]{};
    int16_t featureData[8][4]{}; // ALT_Q, ALT_LF, REF_FRAME, SKIP.
};

struct Vp9Quantization {
    uint8_t baseIndex{};
    int8_t yDcDelta{};
    int8_t uvDcDelta{};
    int8_t uvAcDelta{};
    bool lossless{};
};

// CPU derivation of the fields consumed by CODEC_VP9_SEG_PARAMS. Values are
// metadata; this product does not emit an HCP command from this record.
struct Vp9SegmentParameters {
    uint8_t quantizerIndex{};
    uint8_t filterLevels[4][2]{};
    uint16_t lumaDcQuantScale{};
    uint16_t lumaAcQuantScale{};
    uint16_t chromaDcQuantScale{};
    uint16_t chromaAcQuantScale{};
    uint8_t reference{};
    bool referenceEnabled{};
    bool skip{};
};

struct Vp9Tile {
    ByteView data{};
    uint32_t offset{}; // Relative to the beginning of the complete frame.
    uint16_t miRowStart{};
    uint16_t miRowEnd{};
    uint16_t miColumnStart{};
    uint16_t miColumnEnd{};
    uint8_t row{};
    uint8_t column{};
};

// Port of the state decision in iHD DetermineInternalBufferUpdate. This only
// decides which updates an iHD owner backend must apply. No entropy feedback
// from a completed decode, GPU buffer reset, save, restore or copy occurs here.
struct Vp9ProbabilityPlan {
    uint8_t contextIndex{};
    bool resetSegmentMap{};
    bool copySegmentProbabilities{};
    bool resetFull{};
    bool resetPartial{};
    bool keyDefaults{};
    bool saveInterProbabilities{};
    bool restoreInterProbabilities{};
    bool fullBufferUpdate{};
    uint8_t treeProbabilities[7]{};
    uint8_t predictionProbabilities[3]{};
};

struct Vp9Picture {
    Vp9FrameInfo frame{};
    Vp9LoopFilter loopFilter{};
    Vp9Quantization quantization{};
    Vp9Segmentation segmentation{};
    Vp9SegmentParameters segments[8]{};
    Vp9ProbabilityPlan probabilityPlan{};
    Vp9CompressedHeader entropy{};
    Vp9Reference references[3]{};
    Vp9Tile tiles[256]{};
    ByteView compressedHeader{};
    uint64_t serial{}; // Transaction identity; never a GPU operation/fence ID.
    uint64_t epoch{};
    uint64_t codedFrameIndex{};
    uint64_t displayIndex{}; // Meaningful only when frame.showFrame is true.
    uint32_t packetBytes{};
    uint16_t tileCount{};
    uint16_t uncompressedHeaderBytes{};
    uint16_t firstPartitionBytes{};
    uint8_t log2TileColumns{};
    uint8_t log2TileRows{};
    uint8_t resetFrameContext{};
    uint8_t frameContextIndex{}; // Signaled index, before past-independence reset.
    uint8_t interpolationFilter{}; // VP9: 0=EIGHTTAP, 1=SMOOTH, 2=SHARP, 3=BILINEAR, 4=SWITCHABLE.
    uint8_t colorSpace{};
    bool referenceSignBias[3]{};
    bool allowHighPrecisionMv{};
    bool refreshFrameContext{};
    bool frameParallelDecoding{};
    bool usePreviousFrameMvs{};
    bool resolutionChanged{};
};

// One serial owner, no heap allocation. Complete uncompressed-header syntax,
// partition bounds, segment/picture derivation and tile envelopes are parsed.
// prepare() preserves the structural-only Phase II contract; prepareCompressed()
// additionally validates compressed probability syntax. Tile entropy remains
// for the decoder. Neither success establishes decoding or valid pixel content.
// ByteView fields borrow the packet, which the caller must retain while used.
class Vp9Frontend final {
public:
    Result prepare(ByteView packet, Vp9Picture& output) noexcept;
    // Same transaction semantics, additionally parses the complete compressed
    // probability header. Failures leave output and pending/committed state
    // unchanged. Show-existing has no compressed header (entropy.parsed=false).
    Result prepareCompressed(ByteView packet, Vp9Picture& output) noexcept;
    // Advances syntax references and persistent header state only. An analysis
    // client may do this after syntax preparation; a decoder client must wait
    // for its real backend's successful completion before advancing this state.
    Result commitSyntax(uint64_t serial) noexcept;
    Result cancel(uint64_t serial) noexcept;
    // Flush/seek discard syntax references, pending preparation and EOS. They
    // do not cancel GPU work: the owner must drain/cancel its own work first.
    Result flush() noexcept;
    Result seek() noexcept { return flush(); }
    Result endOfStream() noexcept;
    bool pending() const noexcept { return pendingSerial_ != 0; }
    bool eos() const noexcept { return eos_; }
    uint64_t epoch() const noexcept { return epoch_; }
    uint64_t parsedFrames() const noexcept { return state_.parsedFrames; }
    uint64_t displayFrames() const noexcept { return state_.displayFrames; }

private:
    Result prepareImpl(ByteView packet, Vp9Picture& output,
                       bool compressedHeader) noexcept;
    struct State {
        Vp9ReferenceState references{};
        Vp9LoopFilter loopFilter{};
        Vp9Segmentation segmentation{};
        bool pendingSegmentCopy[4]{};
        bool pendingFullReset[4]{};
        bool pendingPartialReset{};
        bool savedInterProbabilities{};
        uint8_t savedTreeProbabilities[7]{};
        uint8_t savedPredictionProbabilities[3]{};
        uint8_t referenceColorSpaces[8]{};
        uint8_t colorSpace{};
        uint32_t previousWidth{};
        uint32_t previousHeight{};
        bool previousKey{};
        bool previousIntraOnly{};
        bool previousShowFrame{};
        uint64_t parsedFrames{};
        uint64_t codedFrames{};
        uint64_t displayFrames{};
    };
    static void planProbabilityUpdates(Vp9Picture& picture, State& next) noexcept;
    State state_{};
    State candidate_{};
    uint64_t epoch_{1};
    uint64_t nextSerial_{1};
    uint64_t pendingSerial_{};
    bool eos_{};
};

} // namespace imb::core
