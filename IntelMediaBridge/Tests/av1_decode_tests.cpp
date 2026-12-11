// SPDX-License-Identifier: MIT
// Production AV1 preparation contracts. Encoded fixtures: FFmpeg 7.1.6,
// libaom 3.12.1, -still-picture 1 -threads 1; trace_headers supplies independent
// header/offset expectations and libdav1d 1.5.1 decoded each original fixture.
// Tests parse parameters and spans; they do NOT decode entropy, synthesize grain,
// create GPU references, submit work, or establish a hardware completion.
#include "IntelMediaCore/Av1Decode.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace imb::core;
#define CHECK(expression) do { if (!(expression)) { \
    std::fprintf(stderr, "%s:%d failed: %s\n", __FILE__, __LINE__, #expression); \
    std::exit(1); } } while (false)

namespace {
std::vector<uint8_t> unhex(const char* value) {
    std::vector<uint8_t> result;
    while (*value != '\0') {
        const auto digit = [](char c) -> unsigned {
            return c >= 'a' ? static_cast<unsigned>(c - 'a' + 10) : static_cast<unsigned>(c - '0');
        };
        result.push_back(static_cast<uint8_t>((digit(value[0]) << 4) | digit(value[1])));
        value += 2;
    }
    return result;
}
ByteView view(const std::vector<uint8_t>& bytes) { return {bytes.data(), bytes.size()}; }

const auto black8 = unhex(
    "12000a0618157ffdb008320d18000000500000000a05776480"
);
const auto black10 = unhex(
    "12000a061819bfff6e0232211c200000014000000000040a05776480040a05776480040a057764800a05776480"
);
const auto lossless = unhex(
    "12000a0618157ffdb008320c100000004b17c63dfcbfffa0"
);
const auto grain = unhex(
    "12000a0618157ffdb018327c180000005000001b0afe10001988219029a030a83888438052906198719080b08fa89eb0"
    "b2b8408000a200e2c1e342d4434d043545468488000e301c282130283436303d3844b854d874040234040401a722ac02"
    "6e9404027c040402e4b31402d43d3c04028c0404030cfb3c030468e47be004b97006c80a05776480"
);
const auto sixTiles = unhex(
    "12000a071821eff7ed804032391d0200000014000010000701c578506584dda00701c578506584dda00701c578506584"
    "dda00501c5785065880501c57850658801c578506588"
);
const auto pattern = unhex(
    "12000a061819bfff6c0232fe074480177071cd4850144040dda82aa7527539435957308746c415898ad3c7c9400ea3e8"
    "d7a7231e81122df9af344066ac1201f87031519f9fcc397261eb8572b4886ef4a1cb718cb32085c5ab6f69706c06c0dd"
    "2e57e4a41f165929ee6c5c06349ffe05d91dbbd654560119091168d0e23e811a36ec7ac4be36e26d404aacc43a7e6133"
    "bd06ab7778be7a03cd2d3ba23b79da8b981d579f084e5211a563ae037f35e79f9d3957d847eab239998a29b998b3e807"
    "b94bd33182a15e8df3e50e67be23f3c645738be74d0828248ec91c83a6cad738fda2890456df6f451c9be119fd1d8b38"
    "aa35931a74788bde363248ad4cda46b6632d0c29fcdafb1cb48bb3e664c85775375695aaefe1796c941686cf218c125c"
    "5ed093bd8861ff986b484d6fd5b332121394fd2b78c73574e1806613ba154fd0fe084bcb25a9508842937d1e597a975d"
    "632c1b25dc037f63473e545c67ad79f83031d36f7bbc906084909d2e3c2a399b343128df77c19641ba05e946586c2c8d"
    "dcecc583316384c86b778e7ea084f9af6fdf83c73a0c891e05d7d9365ecd963a9a780cc46d57fb7fc5fccd615f49a14c"
    "8325f9c1ca3b7b5ecb12e4928ff05c16ddb546e0899387b7beb467f073079da08c56f819d426ee41e6c1ce1929bece03"
    "41c3a312e0e44cde832dd0df5102320487d0e6b60853d94e9c4623aba1db760ec0e84ca8df9330429db4bb9c107c59ef"
    "5085d8632dfc4228d3c3aa3063a3e97a8b535068ccb665186765013ac637dbb447f9df82a645d4e280642fb603d440de"
    "4bb827119527beba3af3f4709a4a92a710658ba7a321217ec5e7b543ee0711ef1ed77c59dc01bf5b68c180d8c6bf5ee8"
    "fc09f1c466a8828baa7013605b4ed7c3b0dd1d5087f1aa150c683897d3bcc392d5ebfc483e56d6f8fb75b9e6045ea684"
    "28ce56553610a792c09e1948f1ec9e5f4f3778ae2ba45933e7b2a3b70acb837867c6603011916dd17a51eb930dbfedcd"
    "0dd3629ef92ebb3714abd41dcce8ae5924072b6e48a736cd58ef5fabf425f704eb4a073f8c36e915a62db66e65626a4e"
    "8e2f58a3ccbf87bca47708fc3153d8a3e64da549a8cd20fe5f298f9000e8455fe27c79205fd196bdaa9f8c0a982a76d1"
    "6eb900cb9ba4f7b88cef63d2b24c9b060181e76bc265899d520b05dc6fd8804036397e4493c37f2024f95ef7bd3788f9"
    "02a1ec39d816006038b9e85318f0836cd3ae65c109cb1076abdf2321d7d695d858c102a95f234798932f48662f48a83f"
    "15b708308040fa72b51a2f7d574739596c594d3cfc99d142d7d6bcc43517487cf8dccdf6cfa9af946ac31f13f365fbed"
    "c843ed6e9eb2c2ae74ff7fc6f5b4b06036fb46ea3e3bc26d83e33c69e2fc4e56ec8dd0f174b8e7921d1ffadb782d691f"
    "8706410e9f6ddec31b176d13005cfdc9323039d868257b4b614a18"
);

void realFrames() {
    Av1StillFrame frame{};
    CHECK(prepareAv1StillFrame(view(black8), frame) == Result::ok);
    CHECK(frame.sequence.info.bitDepth == 8 && frame.sequence.info.reducedStillPictureHeader);
    CHECK(frame.sequence.widthBits == 6 && frame.sequence.heightBits == 6);
    CHECK(frame.sequence.enableFilterIntra && frame.sequence.enableIntraEdgeFilter);
    CHECK(frame.sequence.enableCdef && frame.sequence.enableRestoration);
    CHECK(frame.picture.width == 64 && frame.picture.height == 64);
    CHECK(frame.picture.renderWidth == 64 && frame.picture.renderHeight == 64);
    CHECK(frame.picture.headerBits == 59 && frame.picture.baseQIndex == 128);
    CHECK(frame.picture.cdefDamping == 5 && frame.picture.txMode == 1);
    CHECK(frame.tileCount == 1 && frame.tileGroupCount == 1);
    CHECK(frame.tiles[0].bytes.data == black8.data() + 20 && frame.tiles[0].bytes.size == 5);
    CHECK(!frame.picture.grain.apply);

    CHECK(prepareAv1StillFrame(view(black10), frame) == Result::ok);
    CHECK(frame.sequence.info.bitDepth == 10);
    CHECK(frame.picture.width == 128 && frame.picture.height == 128);
    CHECK(frame.picture.headerBits == 65);
    CHECK(frame.picture.tiles.columns == 2 && frame.picture.tiles.rows == 2);
    CHECK(frame.picture.tiles.sizeBytes == 1 && frame.tileCount == 4);
    const size_t expectedOffsets[] = {23, 29, 35, 40};
    const uint16_t expectedRows[] = {0, 0, 1, 1};
    const uint16_t expectedColumns[] = {0, 1, 0, 1};
    for (uint16_t i = 0; i < 4; ++i) {
        CHECK(frame.tiles[i].bytes.data == black10.data() + expectedOffsets[i]);
        CHECK(frame.tiles[i].bytes.size == 5);
        CHECK(frame.tiles[i].index == i && frame.tiles[i].row == expectedRows[i]);
        CHECK(frame.tiles[i].column == expectedColumns[i]);
        CHECK(frame.tiles[i].miColumnEnd - frame.tiles[i].miColumnStart == 16);
        CHECK(frame.tiles[i].miRowEnd - frame.tiles[i].miRowStart == 16);
    }

    CHECK(prepareAv1StillFrame(view(lossless), frame) == Result::ok);
    CHECK(frame.picture.codedLossless && frame.picture.allLossless);
    CHECK(frame.picture.baseQIndex == 0 && frame.picture.txMode == 0);
    CHECK(frame.picture.headerBits == 18);
    CHECK(frame.tiles[0].bytes.data == lossless.data() + 15 && frame.tiles[0].bytes.size == 9);

    CHECK(prepareAv1StillFrame(view(sixTiles), frame) == Result::ok);
    CHECK(frame.picture.width == 384 && frame.picture.height == 192);
    CHECK(frame.picture.tiles.columns == 3 && frame.picture.tiles.rows == 2);
    CHECK(frame.picture.tiles.columnBits == 2 && frame.picture.tiles.rowBits == 1);
    CHECK(frame.tileCount == 6 && frame.picture.headerBits == 69);
    const size_t sixOffsets[] = {24, 33, 42, 51, 58, 64};
    for (uint16_t i = 0; i < 6; ++i) {
        CHECK(frame.tiles[i].bytes.data == sixTiles.data() + sixOffsets[i]);
        CHECK(frame.tiles[i].bytes.size == (i < 3 ? 8 : 6));
    }

    CHECK(prepareAv1StillFrame(view(pattern), frame) == Result::ok);
    CHECK(frame.picture.headerBits == 83 && frame.picture.useQMatrix);
    CHECK(frame.picture.qMatrix[0] == 7 && frame.picture.qMatrix[1] == 7 && frame.picture.qMatrix[2] == 7);
    CHECK(frame.picture.cdefYSec[0] == 2 && frame.picture.cdefUvPri[0] == 8 && frame.picture.cdefUvSec[0] == 2);
    CHECK(frame.tiles[0].bytes.data == pattern.data() + 24 && frame.tiles[0].bytes.size == 1011);

    CHECK(prepareAv1StillFrame(view(grain), frame) == Result::ok);
    const auto& g = frame.picture.grain;
    CHECK(frame.picture.headerBits == 949 && frame.sequence.info.filmGrainPresent);
    CHECK(g.apply && g.seed == 45231 && g.yCount == 14 && g.cbCount == 8 && g.crCount == 9);
    CHECK(g.yValue[0] == 16 && g.yValue[13] == 178);
    CHECK(g.scalingShift == 11 && g.arLag == 2 && g.arShift == 8 && g.grainScaleShift == 0);
    CHECK(g.cbMultiplier == 247 && g.crMultiplier == 229 && g.cbOffset == 18 && g.crOffset == 54);
    CHECK(!g.overlap && g.clipToRestrictedRange);
    CHECK(frame.tiles[0].bytes.data == grain.data() + 131 && frame.tiles[0].bytes.size == 5);
}

void setBits(std::vector<uint8_t>& bytes, size_t bit, unsigned count, uint32_t value) {
    CHECK(bit + count <= bytes.size() * 8);
    for (unsigned i = 0; i < count; ++i) {
        const auto mask = static_cast<uint8_t>(1U << (7 - (bit + i) % 8));
        auto& byte = bytes[(bit + i) / 8];
        byte = static_cast<uint8_t>((byte & ~mask) | (((value >> (count - 1 - i)) & 1U) != 0 ? mask : 0U));
    }
}

void rejectionAndAtomicity() {
    Av1StillFrame frame{};
    frame.picture.width = 12345;
    frame.tileCount = 411;
    for (const auto* input : {&black8, &black10, &lossless, &grain, &sixTiles, &pattern}) {
        for (size_t length = 0; length < input->size(); ++length) {
            CHECK(prepareAv1StillFrame({input->data(), length}, frame) != Result::ok);
            CHECK(frame.picture.width == 12345 && frame.tileCount == 411);
        }
    }
    CHECK(prepareAv1StillFrame({nullptr, 0}, frame) == Result::invalid_argument);
    CHECK(prepareAv1StillFrame({black8.data(), 64U * 1024U * 1024U + 1}, frame) == Result::limit_exceeded);
    auto malformed = grain;
    // Positions below are from FFmpeg trace_headers, measured from OBU_FRAME
    // start at byte 10, including its two header bytes. No parser-derived offset.
    setBits(malformed, 10 * 8 + 92, 4, 15); // num_y_points exceeds normative 14.
    CHECK(prepareAv1StillFrame(view(malformed), frame) == Result::malformed);
    malformed = grain;
    setBits(malformed, 10 * 8 + 112, 8, 16); // point 1 repeats point 0.
    CHECK(prepareAv1StillFrame(view(malformed), frame) == Result::malformed);
    malformed = grain;
    setBits(malformed, 10 * 8 + 321, 4, 11); // num_cb_points exceeds normative 10.
    CHECK(prepareAv1StillFrame(view(malformed), frame) == Result::malformed);
    malformed = black8;
    setBits(malformed, 10 * 8 + 75, 1, 1); // frame byte_alignment requires zero.
    CHECK(prepareAv1StillFrame(view(malformed), frame) == Result::malformed);
    malformed = black10;
    malformed[22] = 255; // first little-endian tile size extends beyond group.
    CHECK(prepareAv1StillFrame(view(malformed), frame) == Result::truncated);
    CHECK(frame.picture.width == 12345 && frame.tileCount == 411);

    auto extra = black8;
    extra.insert(extra.end(), {0x7a, 3, 0, 0, 0}); // opaque padding, legal after frame.
    CHECK(prepareAv1StillFrame(view(extra), frame) == Result::ok);
    extra = black8;
    extra.insert(extra.end(), black8.begin() + 10, black8.end()); // duplicate frame.
    CHECK(prepareAv1StillFrame(view(extra), frame) == Result::malformed);
    extra.assign(black8.begin() + 10, black8.end()); // frame without sequence.
    CHECK(prepareAv1StillFrame(view(extra), frame) == Result::missing_reference);
    extra = black8;
    extra.back() ^= 0xff; // Framing deliberately does not certify entropy/pixels.
    CHECK(prepareAv1StillFrame(view(extra), frame) == Result::ok);
}

class Writer {
public:
    std::vector<uint8_t> data;
    size_t length{};
    void put(uint32_t value, unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            if (length % 8 == 0) data.push_back(0);
            data[length / 8] |= static_cast<uint8_t>(((value >> (count - 1 - i)) & 1U) << (7 - length % 8));
            ++length;
        }
    }
    void align() { while (length % 8 != 0) put(0, 1); }
    void trailing() { put(1, 1); align(); }
};

void sequenceParameters() {
    // Spec-shaped input with independent literal field values exercises retained
    // timing, model, IDs and tools that the earlier sequence inspector discarded.
    Writer w;
    w.put(0, 5); // Main, not still, not reduced.
    w.put(1, 1); w.put(1001, 32); w.put(60000, 32);
    w.put(1, 1); w.put(2, 3); // equal interval; UVLC 010 -> ticks_minus_1=1.
    w.put(1, 1); w.put(4, 5); w.put(1000, 32); w.put(6, 5); w.put(7, 5);
    w.put(1, 1); w.put(0, 5); w.put(0, 12); w.put(8, 5); w.put(1, 1);
    w.put(1, 1); w.put(3, 5); w.put(7, 5); w.put(1, 1);
    w.put(1, 1); w.put(2, 4);
    w.put(6, 4); w.put(6, 4); w.put(127, 7); w.put(127, 7);
    w.put(1, 1); w.put(2, 4); w.put(3, 3);
    w.put(6, 3); // 128x128, filter intra, no intra-edge filter.
    w.put(10, 4); // interintra=1, masked=0, warped=1, dual=0.
    w.put(1, 1); w.put(3, 2); // order, joint compound, reference MVs.
    w.put(0, 1); w.put(1, 1); w.put(0, 1); w.put(1, 1); w.put(5, 3);
    w.put(7, 3); // superres/CDEF/restoration.
    w.put(1, 1); w.put(0, 1); w.put(1, 1);
    w.put(9, 8); w.put(16, 8); w.put(9, 8);
    w.put(1, 1); w.put(2, 2); w.put(1, 1); w.put(1, 1); w.trailing();
    Av1DecodeSequence sequence{};
    CHECK(parseAv1DecodeSequence(view(w.data), sequence) == Result::ok);
    CHECK(sequence.info.maxWidth == 128 && sequence.info.maxHeight == 128 && sequence.info.bitDepth == 10);
    CHECK(sequence.displayTick == 1001 && sequence.timeScale == 60000 && sequence.ticksPerPictureMinus1 == 1);
    CHECK(sequence.decodingTick == 1000 && sequence.decoderBufferDelay == 3 && sequence.encoderBufferDelay == 7);
    CHECK(sequence.bufferDelayBits == 5 && sequence.bufferRemovalTimeBits == 7 && sequence.presentationTimeBits == 8);
    CHECK(sequence.initialDisplayDelay == 3 && sequence.level == 8 && sequence.tier == 1);
    CHECK(sequence.frameIdsPresent && sequence.deltaFrameIdBits == 4 && sequence.frameIdBits == 8);
    CHECK(sequence.use128x128Superblock && sequence.enableFilterIntra && !sequence.enableIntraEdgeFilter);
    CHECK(sequence.enableInterIntraCompound && !sequence.enableMaskedCompound && sequence.enableWarpedMotion);
    CHECK(!sequence.enableDualFilter && sequence.enableJointCompound && sequence.enableReferenceFrameMvs);
    CHECK(sequence.forceScreenContentTools == 1 && sequence.forceIntegerMv == 1 && sequence.info.orderHintBits == 6);
    CHECK(sequence.colorPrimaries == 9 && sequence.transferCharacteristics == 16 && sequence.matrixCoefficients == 9);
    CHECK(sequence.info.fullRange && sequence.separateUvDeltaQ && sequence.chromaSamplePosition == 2);
    CHECK(sequence.info.filmGrainPresent && !sequence.info.reducedStillPictureHeader);
    Av1DecodeSequence unchanged{};
    unchanged.displayTick = 456;
    for (size_t length = 0; length < w.data.size(); ++length) {
        CHECK(parseAv1DecodeSequence({w.data.data(), length}, unchanged) != Result::ok);
        CHECK(unchanged.displayTick == 456);
    }
    std::vector<uint8_t> nonStill{0x0a, static_cast<uint8_t>(w.data.size())};
    nonStill.insert(nonStill.end(), w.data.begin(), w.data.end());
    Av1StillFrame frame{};
    CHECK(prepareAv1StillFrame(view(nonStill), frame) == Result::unsupported);
}

void addObu(std::vector<uint8_t>& packet, uint8_t type, const std::vector<uint8_t>& payload) {
    packet.push_back(static_cast<uint8_t>((type << 3) | 2));
    size_t bytes = payload.size();
    do {
        const uint8_t low = static_cast<uint8_t>(bytes & 0x7fU);
        bytes >>= 7;
        packet.push_back(static_cast<uint8_t>(low | (bytes != 0 ? 0x80U : 0U)));
    } while (bytes != 0);
    packet.insert(packet.end(), payload.begin(), payload.end());
}

void separateHeaderAndGroups() {
    // Equivalent envelope of the real 128x128 10-bit fixture, with its frame
    // header trailing_one_bit and two explicit, contiguous tile groups.
    std::vector<uint8_t> packet(black10.begin(), black10.begin() + 10);
    std::vector<uint8_t> header(black10.begin() + 12, black10.begin() + 21);
    header[8] = 0x40; // header has 65 syntax bits, then trailing_one_bit.
    addObu(packet, 3, header);
    const std::vector<uint8_t> firstGroup{0x88, 4, 0x0a, 0x05, 0x77, 0x64, 0x80,
                                             0x0a, 0x05, 0x77, 0x64, 0x80};
    const std::vector<uint8_t> secondGroup{0xd8, 4, 0x0a, 0x05, 0x77, 0x64, 0x80,
                                              0x0a, 0x05, 0x77, 0x64, 0x80};
    addObu(packet, 4, firstGroup); // start=0, end=1.
    Av1StillFrame frame{};
    CHECK(prepareAv1StillFrame(view(packet), frame) == Result::truncated);
    addObu(packet, 4, secondGroup); // start=2, end=3.
    CHECK(prepareAv1StillFrame(view(packet), frame) == Result::ok);
    CHECK(frame.tileCount == 4 && frame.tileGroupCount == 2);
    CHECK(frame.sequence.info.bitDepth == 10 && frame.picture.headerBits == 65);
    for (uint16_t i = 0; i < frame.tileCount; ++i) {
        CHECK(frame.tiles[i].index == i && frame.tiles[i].bytes.size == 5);
        CHECK(std::memcmp(frame.tiles[i].bytes.data, black10.data() + 23, 5) == 0);
    }
    auto missing = std::vector<uint8_t>(packet.begin(), packet.begin() + 21);
    addObu(missing, 4, secondGroup);
    CHECK(prepareAv1StillFrame(view(missing), frame) == Result::malformed);
    addObu(packet, 4, secondGroup);
    CHECK(prepareAv1StillFrame(view(packet), frame) == Result::malformed);
}

void groupBounds() {
    Av1StillFrame frame{};
    CHECK(prepareAv1StillFrame(view(black10), frame) == Result::ok);
    const auto& layout = frame.picture.tiles;
    Av1TileGroup out{};
    out.count = 42;
    const std::vector<uint8_t> group{0x88, 4, 0x0a, 0x05, 0x77, 0x64, 0x80,
                                         0x0a, 0x05, 0x77, 0x64, 0x80};
    CHECK(parseAv1TileGroup(view(group), layout, 1, false, out) == Result::malformed);
    CHECK(parseAv1TileGroup(view(group), layout, 0, true, out) == Result::malformed);
    CHECK(parseAv1TileGroup(view(group), layout, 4, false, out) == Result::invalid_argument);
    CHECK(out.count == 42);
    auto bad = group;
    bad[0] = 0x89; // zero byte alignment bit set.
    CHECK(parseAv1TileGroup(view(bad), layout, 0, false, out) == Result::malformed);
    bad = group;
    bad[1] = 250;
    CHECK(parseAv1TileGroup(view(bad), layout, 0, false, out) == Result::truncated);
    bad.assign(group.begin(), group.begin() + 7); // entire first tile, no last tile.
    CHECK(parseAv1TileGroup(view(bad), layout, 0, false, out) == Result::truncated);
    auto invalidLayout = layout;
    invalidLayout.columnStarts[1] = 0;
    CHECK(parseAv1TileGroup(view(group), invalidLayout, 0, false, out) == Result::invalid_argument);
    invalidLayout = layout;
    invalidLayout.sizeBytes = 5;
    CHECK(parseAv1TileGroup(view(group), invalidLayout, 0, false, out) == Result::invalid_argument);
    CHECK(out.count == 42);
    CHECK(parseAv1TileGroup(view(group), layout, 0, false, out) == Result::ok);
    CHECK(out.first == 0 && out.last == 1 && out.count == 2);
}

void nonuniformSegmentation() {
    // Grammar-only header, with synthetic opaque tile payloads. Expectations
    // come from AV1 sections 5.9.14/5.9.15, not decoded-image claims.
    Writer w;
    w.put(0, 3); // disable_cdf, allow_screen, render-size-different.
    w.put(0, 1); // nonuniform tiles.
    w.put(0, 1); // first width=1 SB out of remaining 2; next width inferred 1.
    w.put(0, 1); // first height=1 SB out of remaining 2; next height inferred 1.
    w.put(0, 2); w.put(0, 2); // context tile zero, one-byte sizes.
    w.put(0, 8); w.put(0, 4); // Q=0; no deltas, no matrix.
    w.put(1, 1); // segmentation; key frame implies update_map/data.
    for (unsigned segment = 0; segment < 8; ++segment) {
        for (unsigned feature = 0; feature < 8; ++feature) {
            const bool enabled = segment == 2 && (feature == 0 || feature == 6);
            w.put(enabled ? 1 : 0, 1);
            if (enabled && feature == 0) w.put(256, 9); // su(9)=-256 clipped to -255.
        }
    }
    w.put(0, 1); // reduced_tx_set; coded lossless skips filters/tx selector.
    w.align();
    // Full tile group: range flag zero, then three size-minus-one bytes and data.
    w.put(0, 8);
    w.put(0, 8); w.put(0xaa, 8);
    w.put(0, 8); w.put(0xbb, 8);
    w.put(0, 8); w.put(0xcc, 8); w.put(0xdd, 8);
    std::vector<uint8_t> packet(black10.begin(), black10.begin() + 10);
    addObu(packet, 6, w.data);
    Av1StillFrame frame{};
    CHECK(prepareAv1StillFrame(view(packet), frame) == Result::ok);
    CHECK(!frame.picture.tiles.uniform && frame.tileCount == 4);
    CHECK(frame.picture.tiles.columns == 2 && frame.picture.tiles.rows == 2);
    CHECK(frame.picture.segmentationEnabled && frame.picture.segmentIdPreSkip);
    CHECK(frame.picture.lastActiveSegment == 2 && frame.picture.segmentFeatureMask[2] == 0x41);
    CHECK(frame.picture.segmentFeature[2][0] == -255 && frame.picture.codedLossless);
    for (uint16_t i = 0; i < frame.tileCount; ++i) CHECK(frame.tiles[i].bytes.size == 1);
}
} // namespace

int main() {
    realFrames();
    rejectionAndAtomicity();
    sequenceParameters();
    separateHeaderAndGroups();
    groupBounds();
    nonuniformSegmentation();
    std::puts("AV1 sequence, reduced-still frame headers, tile groups and grain parameters passed; no entropy/GPU decode tested");
}
