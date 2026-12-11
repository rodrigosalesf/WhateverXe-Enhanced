// SPDX-License-Identifier: MIT
// Production syntax-to-picture path. Real fixtures are FFmpeg 7.1.6/libvpx
// output; header expectations were checked with FFmpeg trace_headers, not with
// the parser under test. Synthetic headers below exercise the VP9 specification
// fields; their dummy entropy bytes are deliberately NOT decoded or called valid
// pictures. iHD plan goldens come from the separately compiled original method.
#include "IntelMediaCore/Vp9Decode.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace imb::core;

namespace {
std::vector<uint8_t> unhex(const char* text) {
    std::vector<uint8_t> result;
    while (*text) {
        auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
        result.push_back(static_cast<uint8_t>((digit(text[0]) << 4) | digit(text[1])));
        text += 2;
    }
    return result;
}

const auto realKey = unhex(
    "824983420003f003f60638241c184a00002040006b43ffffe55dbdb7fd2b24857afbc"
    "dd3f2a0247212336e3f29a4349420113051e36e010affffad70872ca76995da8e5c565d"
    "6969359d589b8ec980777a467a3ce53b4f9d972801382480");
const auto realInter = unhex("860040929c48500000037000005470");
const auto realInter2 = unhex("860040929c404ee000037000005470");
const auto realTenBit = unhex(
    "924983420001f801fb031c120e0c2c00001040006c5bffffc50b9bbb9454af0573ddadfe"
    "ce4a3b7d187d04a90716a0ea242fc826921fe9264df203fffa3bdff9be47f17b7bcaa757f"
    "43425c06244fe6dc09c5c12e5c404331e924ba2af082c99554778fc00");

ByteView view(const std::vector<uint8_t>& bytes) { return {bytes.data(), bytes.size()}; }

class Writer {
public:
    void bits(uint32_t value, unsigned count) {
        for (unsigned i = 0; i < count; ++i, ++position_) {
            if (position_ % 8 == 0) bytes.push_back(0);
            bytes.back() |= static_cast<uint8_t>(((value >> (count - i - 1)) & 1U) << (7 - position_ % 8));
        }
    }
    void flag(bool value) { bits(value ? 1U : 0U, 1); }
    void signedBits(int value, unsigned count) {
        bits(static_cast<uint32_t>(value < 0 ? -value : value), count);
        flag(value < 0);
    }
    void align() { while (position_ % 8 != 0) flag(false); }
    std::vector<uint8_t> bytes;
private:
    unsigned position_{};
};

struct SpecFrame {
    bool key{true};
    bool intraOnly{};
    bool show{true};
    bool errorResilient{};
    uint8_t context{};
    uint8_t reset{};
    uint8_t refresh{1};
    bool segmentation{};
    bool updateMap{};
    bool updateData{};
    bool absoluteSegmentation{};
    bool alternateFeatures{};
    bool twoColumns{};
    bool twoRows{};
    bool deltaEnabled{true};
    bool updateDeltas{};
    uint8_t filterLevel{32};
    uint8_t quantizer{100};
    uint16_t width{64};
    uint16_t height{64};
    uint8_t colorSpace{1};
    bool explicitInterDimensions{};
};

// This is a small bitstream writer for chosen specification cases. It does not
// encode VP9 entropy and is never given to a decoder as a valid video fixture.
std::vector<uint8_t> syntaxFrame(const SpecFrame& f) {
    Writer w;
    w.bits(2, 2); w.bits(0, 2); w.flag(false); w.flag(!f.key);
    w.flag(f.show); w.flag(f.errorResilient);
    auto size = [&]() { w.bits(f.width - 1U, 16); w.bits(f.height - 1U, 16); w.flag(false); };
    if (f.key) {
        w.bits(0x498342, 24); w.bits(f.colorSpace, 3); w.flag(false); size();
    } else {
        if (!f.show) w.flag(f.intraOnly);
        if (!f.errorResilient) w.bits(f.reset, 2);
        if (f.intraOnly) {
            w.bits(0x498342, 24); w.bits(f.refresh, 8); size();
        } else {
            w.bits(f.refresh, 8);
            w.bits(0, 3); w.flag(false);
            w.bits(1, 3); w.flag(true);
            w.bits(2, 3); w.flag(false);
            if (f.explicitInterDimensions) {
                w.flag(false); w.flag(false); w.flag(false); size();
            } else {
                w.flag(true); w.flag(false); // inherit ref0 size, no render size override.
            }
            w.flag(true); w.flag(true); // high precision MV; switchable filter.
        }
    }
    if (!f.errorResilient) { w.flag(true); w.flag(true); }
    w.bits(f.context, 2);
    w.bits(f.filterLevel, 6); w.bits(3, 3); w.flag(f.deltaEnabled);
    if (f.deltaEnabled) {
        w.flag(f.updateDeltas);
        if (f.updateDeltas) {
            w.flag(true); w.signedBits(-3, 6);
            w.flag(false); w.flag(false); w.flag(false);
            w.flag(true); w.signedBits(2, 6); w.flag(false);
        }
    }
    w.bits(f.quantizer, 8); w.flag(false); w.flag(false); w.flag(false);
    w.flag(f.segmentation);
    if (f.segmentation) {
        w.flag(f.updateMap);
        if (f.updateMap) {
            w.flag(true); w.bits(100, 8);
            for (int i = 0; i < 6; ++i) w.flag(false);
            w.flag(true); w.flag(true); w.bits(200, 8); w.flag(false); w.flag(false);
        }
        w.flag(f.updateData);
        if (f.updateData) {
            w.flag(f.absoluteSegmentation);
            for (int i = 0; i < 8; ++i) {
                const bool active = i == 0 && f.alternateFeatures;
                w.flag(active); if (active) w.signedBits(f.absoluteSegmentation ? 40 : -60, 8);
                w.flag(active); if (active) w.signedBits(10, 6);
                w.flag(active); if (active) w.bits(3, 2);
                w.flag(active);
            }
        }
    }
    // Chosen widths: 64 => no column selection bit; 512 => one selection bit.
    if (f.width == 512) w.flag(f.twoColumns);
    if (f.width == 1024) { w.flag(false); } // 1 column, max log2=2.
    w.flag(f.twoRows); if (f.twoRows) w.flag(false);
    w.bits(2, 16); w.align();
    w.bytes.push_back(0); w.bytes.push_back(0); // Opaque compressed partition.
    const int tiles = (f.twoRows ? 2 : 1) * (f.twoColumns ? 2 : 1);
    for (int i = 0; i < tiles; ++i) {
        if (i + 1 < tiles) {
            w.bytes.push_back(0); w.bytes.push_back(0); w.bytes.push_back(0); w.bytes.push_back(2);
        }
        w.bytes.push_back(0); w.bytes.push_back(static_cast<uint8_t>(i + 1));
    }
    return w.bytes;
}

void commit(Vp9Frontend& frontend, const Vp9Picture& picture) {
    assert(frontend.commitSyntax(picture.serial) == Result::ok);
}

void realInputsAndTransaction() {
    Vp9Frontend frontend;
    Vp9Picture picture{};
    assert(frontend.prepare(view(realInter), picture) == Result::missing_reference);
    assert(frontend.prepare(view(realKey), picture) == Result::ok);
    assert(picture.frame.profile == 0 && picture.frame.bitDepth == 8);
    assert(picture.frame.width == 64 && picture.frame.height == 64);
    assert(picture.uncompressedHeaderBytes == 18 && picture.firstPartitionBytes == 2);
    assert(picture.tileCount == 1 && picture.tiles[0].offset == 20 && picture.tiles[0].data.size == 74);
    assert(picture.quantization.baseIndex == 37 && picture.loopFilter.level == 3);
    assert(picture.segments[0].lumaDcQuantScale == 38 && picture.segments[0].lumaAcQuantScale == 44);
    assert(picture.segments[0].filterLevels[0][0] == 4 && picture.segments[0].filterLevels[2][0] == 2);
    assert(picture.probabilityPlan.resetFull && picture.probabilityPlan.keyDefaults);
    assert(!picture.usePreviousFrameMvs && !picture.resolutionChanged);
    const auto serial = picture.serial;
    const auto saved = picture;
    assert(frontend.prepare(view(realInter), picture) == Result::invalid_argument);
    assert(picture.serial == saved.serial && picture.frame.width == saved.frame.width);
    assert(frontend.parsedFrames() == 0 && frontend.displayFrames() == 0);
    assert(frontend.endOfStream() == Result::invalid_argument);
    assert(frontend.cancel(serial + 1) == Result::invalid_argument);
    assert(frontend.cancel(serial) == Result::ok);
    assert(frontend.commitSyntax(serial) == Result::invalid_argument);
    assert(frontend.prepare(view(realInter), picture) == Result::missing_reference);
    assert(frontend.prepare(view(realKey), picture) == Result::ok);
    assert(picture.serial != serial);
    commit(frontend, picture);
    assert(frontend.parsedFrames() == 1 && frontend.displayFrames() == 1);
    assert(frontend.prepare(view(realInter), picture) == Result::ok);
    assert(!picture.frame.keyFrame && picture.frame.refreshFrameFlags == 1);
    assert(picture.uncompressedHeaderBytes == 10 && picture.firstPartitionBytes == 3);
    assert(picture.tiles[0].offset == 13 && picture.tiles[0].data.size == 2);
    assert(picture.quantization.baseIndex == 128 && picture.loopFilter.level == 18);
    assert(picture.allowHighPrecisionMv && picture.interpolationFilter == 0);
    assert(picture.probabilityPlan.resetPartial && !picture.usePreviousFrameMvs);
    commit(frontend, picture);
    assert(frontend.prepare(view(realInter2), picture) == Result::ok);
    assert(picture.quantization.baseIndex == 119 && picture.loopFilter.level == 16);
    assert(picture.usePreviousFrameMvs && picture.codedFrameIndex == 2 && picture.displayIndex == 2);
    commit(frontend, picture);
    const uint8_t show[] = {0x88};
    assert(frontend.prepare({show, sizeof(show)}, picture) == Result::ok);
    assert(picture.frame.showExisting && picture.tileCount == 0 && picture.frame.width == 64);
    assert(picture.codedFrameIndex == 3 && picture.displayIndex == 3);
    commit(frontend, picture);
    assert(frontend.displayFrames() == 4 && frontend.parsedFrames() == 4);
    assert(frontend.endOfStream() == Result::ok && frontend.eos());
    assert(frontend.prepare(view(realKey), picture) == Result::invalid_argument);
    assert(frontend.flush() == Result::ok && !frontend.eos());
    assert(frontend.epoch() == 2 && frontend.parsedFrames() == 0);
    assert(frontend.prepare({show, sizeof(show)}, picture) == Result::missing_reference);
    assert(frontend.prepare(view(realKey), picture) == Result::ok);
    const auto stale = picture.serial;
    assert(frontend.seek() == Result::ok);
    assert(frontend.commitSyntax(stale) == Result::invalid_argument);
    assert(frontend.prepare(view(realTenBit), picture) == Result::ok);
    assert(picture.frame.profile == 2 && picture.frame.bitDepth == 10);
    assert(picture.quantization.baseIndex == 44 && picture.uncompressedHeaderBytes == 18);
    assert(picture.firstPartitionBytes == 2 && picture.tileCount == 1);
    assert(picture.segments[0].lumaDcQuantScale == 155 && picture.segments[0].lumaAcQuantScale == 177);
}

void invalidAndOpaqueEntropy() {
    for (size_t n = 0; n <= 20; ++n) {
        Vp9Frontend frontend;
        Vp9Picture output{}; output.serial = 99; output.frame.width = 777;
        assert(frontend.prepare({realKey.data(), n}, output) != Result::ok);
        assert(!frontend.pending() && frontend.parsedFrames() == 0);
        assert(output.serial == 99 && output.frame.width == 777);
    }
    Vp9Frontend frontend;
    Vp9Picture output{};
    assert(frontend.prepare({nullptr, 1}, output) == Result::invalid_argument);
    assert(frontend.prepare({realKey.data(), 32U * 1024U * 1024U + 1U}, output) == Result::limit_exceeded);
    auto changed = realKey;
    changed[17] |= 1; // Required byte_alignment zero_bit, FFmpeg trace bit143.
    assert(frontend.prepare(view(changed), output) == Result::malformed);
    changed = realKey; changed[18] = 0x80; // Arithmetic partition marker must be zero.
    assert(frontend.prepare(view(changed), output) == Result::malformed);
    changed = realKey; changed[20] = 0x80; // Tile marker.
    assert(frontend.prepare(view(changed), output) == Result::malformed);
    // The final tile is delimited by packet end. A parser cannot prove its
    // entropy is complete: explicitly retain this limitation in the test.
    assert(frontend.prepare({realKey.data(), 21}, output) == Result::ok);
    assert(output.tiles[0].data.size == 1);
    assert(frontend.cancel(output.serial) == Result::ok);
    const uint8_t extendedShow[] = {0x88, 0};
    assert(frontend.prepare(view(realKey), output) == Result::ok);
    commit(frontend, output);
    assert(frontend.prepare({extendedShow, sizeof(extendedShow)}, output) == Result::malformed);
}

void persistentSegmentationAndReset() {
    Vp9Frontend frontend;
    Vp9Picture picture{};
    SpecFrame config{};
    config.segmentation = true; config.updateMap = true; config.updateData = true;
    config.alternateFeatures = true;
    auto bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.segmentation.treeProbabilities[0] == 100 && picture.segmentation.treeProbabilities[1] == 255);
    assert(picture.segmentation.predictionProbabilities[0] == 200);
    assert(picture.segments[0].quantizerIndex == 40 && picture.segments[1].quantizerIndex == 100);
    assert(picture.segments[0].filterLevels[0][0] == 44 && picture.segments[0].filterLevels[2][0] == 40);
    assert(picture.segments[0].skip && picture.segments[0].referenceEnabled && picture.segments[0].reference == 0);
    assert(picture.probabilityPlan.copySegmentProbabilities && picture.probabilityPlan.fullBufferUpdate);
    commit(frontend, picture);
    config.key = false; config.updateMap = false; config.updateData = false;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.segments[0].quantizerIndex == 40 && picture.segments[0].reference == 3);
    assert(picture.referenceSignBias[1] && picture.interpolationFilter == 4);
    assert(!picture.probabilityPlan.copySegmentProbabilities);
    commit(frontend, picture);
    config.segmentation = false;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.segments[0].quantizerIndex == 100 && !picture.segments[0].skip);
    commit(frontend, picture);
    config.segmentation = true; config.context = 1;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.segments[0].quantizerIndex == 40);
    assert(picture.probabilityPlan.copySegmentProbabilities && picture.probabilityPlan.treeProbabilities[0] == 100);
    assert(picture.probabilityPlan.resetFull);
    commit(frontend, picture);
    config.errorResilient = true;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.segments[0].quantizerIndex == 100 && !picture.segments[0].skip);
    assert(!picture.referenceSignBias[1] && !picture.refreshFrameContext && picture.frameParallelDecoding);
    assert(picture.probabilityPlan.contextIndex == 0 && picture.probabilityPlan.resetFull);
    commit(frontend, picture);
    config.errorResilient = false; config.key = true; config.updateMap = true; config.updateData = true;
    config.absoluteSegmentation = true; config.updateDeltas = true;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.segments[0].quantizerIndex == 40);
    assert(picture.segments[0].filterLevels[0][0] == 4); // Absolute10 + (-3)*2.
    assert(picture.segments[0].filterLevels[1][0] == 14); // Absolute10 + mode2*2.
    commit(frontend, picture);
    config.key = false; config.updateData = false; config.updateMap = false; config.updateDeltas = false;
    config.filterLevel = 0;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    for (const auto& segment : picture.segments)
        for (const auto& reference : segment.filterLevels)
            for (auto level : reference) assert(level == 0);
}

void tileBoundsAndResolution() {
    Vp9Frontend frontend;
    Vp9Picture picture{};
    SpecFrame config{}; config.width = 512; config.height = 128;
    config.twoColumns = true; config.twoRows = true;
    auto bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.tileCount == 4 && picture.log2TileColumns == 1 && picture.log2TileRows == 1);
    assert(picture.tiles[0].miRowStart == 0 && picture.tiles[0].miRowEnd == 8);
    assert(picture.tiles[0].miColumnStart == 0 && picture.tiles[0].miColumnEnd == 32);
    assert(picture.tiles[3].miRowStart == 8 && picture.tiles[3].miRowEnd == 16);
    assert(picture.tiles[3].miColumnStart == 32 && picture.tiles[3].miColumnEnd == 64);
    const auto firstSizeOffset = picture.tiles[0].offset - 4;
    const auto goodSerial = picture.serial;
    assert(frontend.cancel(goodSerial) == Result::ok);
    auto corrupted = bytes;
    corrupted[firstSizeOffset] = 0xff;
    assert(frontend.prepare(view(corrupted), picture) == Result::truncated);
    corrupted = bytes;
    corrupted[firstSizeOffset + 3] = 0;
    assert(frontend.prepare(view(corrupted), picture) == Result::malformed);
    for (size_t n = 0; n < bytes.size() - 1; ++n) {
        assert(frontend.prepare({bytes.data(), n}, picture) != Result::ok);
        assert(!frontend.pending());
    }
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    commit(frontend, picture);
    config.key = false; config.width = 64; config.height = 64;
    config.twoColumns = false; config.twoRows = false; config.explicitInterDimensions = true;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::malformed); // Ref512 > 2*current64.
    config.width = 512; config.height = 64;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.resolutionChanged && picture.probabilityPlan.resetSegmentMap && !picture.usePreviousFrameMvs);
    commit(frontend, picture);
    config.key = true; config.width = 64;
    bytes = syntaxFrame(config);
    assert(frontend.prepare(view(bytes), picture) == Result::ok);
    assert(picture.resolutionChanged);
}

void originalIhdDecisionGoldens() {
    // Original DetermineInternalBufferUpdate at 1b5e6626, separately compiled
    // with inert MOS wrappers, produced these nine fields in this order:
    // context, resetSeg, fullBuffer, copySeg, resetAny, resetFull, key, save, restore.
    constexpr unsigned golden[][9] = {
        {0,1,0,0,1,1,1,0,0}, {1,0,0,0,1,1,0,0,0}, {0,0,0,0,1,0,0,0,0},
        {0,1,0,0,1,0,1,1,0}, {0,0,0,0,0,0,0,0,1}, {2,0,0,0,1,1,0,0,0},
        {0,1,0,0,1,1,0,0,0}, {0,1,1,1,1,1,1,0,0}, {3,0,1,1,1,1,0,0,0},
        {3,0,0,0,0,0,0,0,0},
    };
    constexpr unsigned cases[][7] = {
        {0,0,0,0,0,0,0}, {1,0,1,0,0,0,0}, {1,0,0,0,0,0,0},
        {1,1,2,0,2,0,0}, {1,0,0,0,0,0,0}, {1,0,2,0,0,0,0},
        {1,0,1,1,0,0,0}, {1,1,0,0,3,1,1}, {1,0,3,0,0,1,0},
        {1,0,3,0,0,1,0},
    };
    Vp9Frontend frontend;
    for (size_t i = 0; i < 10; ++i) {
        SpecFrame c{};
        c.key = cases[i][0] == 0; c.intraOnly = cases[i][1] != 0;
        c.show = !c.intraOnly; c.context = static_cast<uint8_t>(cases[i][2]);
        c.errorResilient = cases[i][3] != 0; c.reset = static_cast<uint8_t>(cases[i][4]);
        c.segmentation = cases[i][5] != 0; c.updateMap = cases[i][6] != 0;
        const auto bytes = syntaxFrame(c);
        Vp9Picture picture{};
        assert(frontend.prepare(view(bytes), picture) == Result::ok);
        if (picture.frame.keyFrame || picture.frame.intraOnly) assert(!picture.usePreviousFrameMvs);
        const auto& p = picture.probabilityPlan;
        const unsigned actual[9]{p.contextIndex, p.resetSegmentMap, p.fullBufferUpdate,
            p.copySegmentProbabilities, p.resetFull || p.resetPartial, p.resetFull,
            p.keyDefaults, p.saveInterProbabilities, p.restoreInterProbabilities};
        for (unsigned j = 0; j < 9; ++j) assert(actual[j] == golden[i][j]);
        commit(frontend, picture);
    }
    assert(frontend.parsedFrames() == 10 && frontend.displayFrames() == 8);
}
} // namespace

int main() {
    realInputsAndTransaction();
    invalidAndOpaqueEntropy();
    persistentSegmentationAndReset();
    tileBoundsAndResolution();
    originalIhdDecisionGoldens();
    std::puts("VP9 uncompressed syntax, state, iHD plans, quantization and tile contracts passed; no decode performed");
}
