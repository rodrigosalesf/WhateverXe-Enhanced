// SPDX-License-Identifier: MIT
// Production video-header/state tests. Independent FFmpeg trace_headers values
// and libdav1d validation for the embedded encoder packets are documented in
// AV1-VIDEO.md. Synthetic segmentation/error cases check syntax only; neither
// this suite nor the frontend decodes tile entropy or owns pixel references.
#include "IntelMediaCore/Av1Decode.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace imb::core;
#define CHECK(e) do { if (!(e)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #e); std::exit(1); } } while (false)
namespace {
std::vector<uint8_t> unhex(const char* s) {
    std::vector<uint8_t> out;
    const auto digit = [](char c) { return c >= 'a' ? c - 'a' + 10 : c - '0'; };
    while (*s) { out.push_back(static_cast<uint8_t>(digit(s[0]) * 16 + digit(s[1]))); s += 2; }
    return out;
}
#include "av1_video_fixtures.inc"
ByteView view(const std::vector<uint8_t>& b) { return {b.data(), b.size()}; }
void commit(Av1Frontend& front, const std::vector<uint8_t>& packet, Av1Picture& p) {
    CHECK(front.prepare(view(packet), p) == Result::ok);
    CHECK(front.commitSyntax(p.serial) == Result::ok);
}
void changeBits(std::vector<uint8_t>& bytes, size_t start, unsigned count, uint32_t value) {
    CHECK(start + count <= bytes.size() * 8);
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t mask = static_cast<uint8_t>(1U << (7 - (start + i) % 8));
        auto& b = bytes[(start + i) / 8];
        b = static_cast<uint8_t>((b & ~mask) | (((value >> (count - 1 - i)) & 1U) ? mask : 0));
    }
}
class Writer {
public:
    std::vector<uint8_t> bytes;
    size_t length{};
    void put(uint32_t value, unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            if (length % 8 == 0) bytes.push_back(0);
            bytes[length / 8] |= static_cast<uint8_t>(((value >> (count - 1 - i)) & 1U) << (7 - length % 8));
            ++length;
        }
    }
    void copy(const uint8_t* data, size_t first, size_t end) {
        for (size_t i = first; i < end; ++i) put((data[i / 8] >> (7 - i % 8)) & 1U, 1);
    }
    void align() { while (length % 8) put(0, 1); }
    void trailing() { put(1, 1); align(); }
};
void addObu(std::vector<uint8_t>& packet, uint8_t type, const std::vector<uint8_t>& payload) {
    packet.push_back(static_cast<uint8_t>((type << 3) | 2));
    size_t n = payload.size();
    do { const uint8_t v = static_cast<uint8_t>(n & 127); n >>= 7;
        packet.push_back(static_cast<uint8_t>(v | (n ? 128 : 0))); } while (n);
    packet.insert(packet.end(), payload.begin(), payload.end());
}

void realVideo() {
    for (unsigned depth : {8U, 10U}) {
        const auto& stream = depth == 8 ? video8 : video10;
        Av1Frontend front;
        Av1Picture p{};
        const uint8_t q8[]{32, 81, 80, 80}, q10[]{39, 84, 82, 82};
        const uint8_t refresh[]{255, 2, 4, 8};
        for (unsigned i = 0; i < 4; ++i) {
            CHECK(front.prepare(view(stream[i]), p) == Result::ok);
            CHECK(front.parsedFrames() == i && front.displayFrames() == i);
            CHECK(p.serial == i + 1 && p.epoch == 1 && p.codedFrameIndex == i && p.displayIndex == i);
            CHECK(p.sequence.info.bitDepth == depth && !p.sequence.info.reducedStillPictureHeader);
            CHECK(p.picture.width == (depth == 8 ? 64 : 128));
            CHECK(p.picture.height == p.picture.width && p.showFrame && !p.showExisting);
            CHECK(p.frameType == (i == 0 ? 0 : 1) && p.orderHint == i);
            CHECK(p.refreshFrameFlags == refresh[i]);
            CHECK(p.picture.baseQIndex == (depth == 8 ? q8[i] : q10[i]));
            CHECK(p.picture.headerBits == (depth == 8 ? (i == 0 ? 72 : 121) : (i == 0 ? 78 : 127)));
            CHECK(p.tileCount == (depth == 8 ? 1 : 4) && p.tileGroupCount == 1);
            CHECK(p.cdf.source == (i == 0 ? Av1CdfSource::defaults : Av1CdfSource::reference));
            CHECK(p.cdf.referenceSerial == i && p.cdf.adaptDuringTiles && p.cdf.updateAtFrameEnd);
            CHECK(!p.cdf.entropyStateAvailable); // CPU parsing cannot manufacture CDF feedback.
            CHECK(front.commitSyntax(p.serial) == Result::ok);
        }
        CHECK(front.parsedFrames() == 4 && front.displayFrames() == 4);
    }
    Av1Frontend front;
    Av1Picture p{};
    commit(front, patternvideo[0], p);
    CHECK(p.picture.useQMatrix && p.picture.qMatrix[0] == 5 && p.picture.headerBits == 96);
    CHECK(p.tiles[0].bytes.size == 1997);
    commit(front, patternvideo[1], p);
    CHECK(p.picture.qMatrix[0] == 6 && p.picture.headerBits == 144);
    CHECK(p.picture.loopFilterLevel[0] == 4 && p.picture.loopFilterLevel[2] == 3);
    CHECK(p.tiles[0].bytes.size == 684);
}

void lifecycleAndRollback() {
    Av1Frontend front;
    Av1Picture p{};
    CHECK(front.prepare(view(video8[1]), p) == Result::missing_reference);
    CHECK(front.prepare(view(video8[0]), p) == Result::ok);
    const uint64_t cancelled = p.serial;
    CHECK(front.prepare(view(video8[1]), p) == Result::invalid_argument);
    CHECK(front.endOfStream() == Result::invalid_argument);
    CHECK(front.commitSyntax(cancelled + 1) == Result::invalid_argument);
    CHECK(front.cancel(cancelled) == Result::ok);
    CHECK(front.commitSyntax(cancelled) == Result::invalid_argument);
    CHECK(front.prepare(view(video8[1]), p) == Result::missing_reference);
    commit(front, video8[0], p);
    const uint64_t keySerial = p.serial;
    CHECK(front.prepare(view(video8[1]), p) == Result::ok);
    CHECK(front.cancel(p.serial) == Result::ok);
    CHECK(front.prepare(view(video8[1]), p) == Result::ok);
    CHECK(p.cdf.referenceSerial == keySerial && p.codedFrameIndex == 1);
    CHECK(front.commitSyntax(p.serial) == Result::ok);
    CHECK(front.endOfStream() == Result::ok && front.eos());
    CHECK(front.prepare(view(video8[2]), p) == Result::invalid_argument);
    CHECK(front.flush() == Result::ok && front.epoch() == 2 && !front.eos());
    CHECK(front.prepare(view(video8[2]), p) == Result::missing_reference);
    commit(front, video8[0], p);
    const uint64_t beforeSeek = p.serial;
    CHECK(front.prepare(view(video8[1]), p) == Result::ok);
    const uint64_t stale = p.serial;
    CHECK(front.seek() == Result::ok && front.epoch() == 3);
    CHECK(front.commitSyntax(stale) == Result::invalid_argument);
    commit(front, video8[0], p);
    CHECK(p.serial > beforeSeek && p.serial > stale && p.epoch == 3);
    CHECK(front.prepare({video8[0].data(), 32U * 1024U * 1024U + 1}, p) == Result::limit_exceeded);
}

void idsReferencesAndGrain() {
    Av1Frontend front;
    Av1Picture p{};
    commit(front, frameids[0], p);
    CHECK(p.sequence.frameIdBits == 4 && p.sequence.deltaFrameIdBits == 2 && p.currentFrameId == 1);
    auto wrong = frameids[1];
    changeBits(wrong, 4 * 8 + 7, 4, 1); // repeated current_frame_id from independent header trace.
    CHECK(front.prepare(view(wrong), p) == Result::malformed);
    wrong = frameids[1];
    changeBits(wrong, 4 * 8 + 34, 2, 1); // delta=2 expects ID 0, but slot contains ID 1.
    CHECK(front.prepare(view(wrong), p) == Result::missing_reference);
    commit(front, frameids[1], p);
    CHECK(p.currentFrameId == 2 && p.picture.headerBits == 139);
    std::vector<uint8_t> show{0x1a, 2, 0x92, 0x80}; // map=1, display ID=2, trailing_one.
    commit(front, show, p);
    CHECK(p.showExisting && p.currentFrameId == 2 && p.tileCount == 0);
    show[1] = 1; show.resize(3); // missing trailing bit after the 8-bit header.
    CHECK(front.prepare(view(show), p) == Result::truncated);
    show = {0x1a, 2, 0x93, 0x80};
    CHECK(front.prepare(view(show), p) == Result::malformed);

    CHECK(front.flush() == Result::ok);
    commit(front, video8[0], p);
    CHECK(front.prepare(view(showexisting[2]), p) == Result::malformed); // shown key not showable.
    commit(front, shortrefs[1], p);
    CHECK(p.picture.headerBits == 106 && p.referenceIndices[0] == 0 && p.referenceIndices[3] == 0);
    const uint8_t shortExpected[]{0, 7, 6, 0, 5, 4, 3};
    for (unsigned i = 0; i < 7; ++i) CHECK(p.referenceIndices[i] == shortExpected[i]);
    commit(front, showexisting[2], p);
    CHECK(p.showExisting && p.frameType == 1 && p.tileCount == 0 && p.codedFrameIndex == 2);
    CHECK(p.cdf.referenceSlot == 1 && !p.cdf.entropyStateAvailable);
    CHECK(front.flush() == Result::ok);
    commit(front, orderwrap[0], p);
    CHECK(p.orderHint == 127);
    commit(front, orderwrap[1], p);
    CHECK(p.orderHint == 0);
    CHECK(front.flush() == Result::ok);
    commit(front, grainreuse[0], p);
    const Av1FilmGrain first = p.picture.grain;
    commit(front, grainreuse[1], p);
    CHECK(p.grainReused && p.grainReference == 0 && p.picture.headerBits == 142);
    CHECK(p.picture.grain.seed == 48612 && first.seed == 45231);
    CHECK(p.picture.grain.yCount == first.yCount && p.picture.grain.arY[3] == first.arY[3]);
    CHECK(p.picture.grain.cbOffset == first.cbOffset && p.picture.grain.crOffset == first.crOffset);

    // Legal zero-grain reference with apply_grain=1/update_grain=0 in the
    // current frame. Libdav1d independently accepts both frames. The current
    // apply flag and seed survive loading the reference's zeroed grain data.
    const auto noGrainKey = unhex("12000a0a00000002afff9b5f3018320f1000900000020000000000ebc71150");
    CHECK(front.flush() == Result::ok);
    commit(front, noGrainKey, p);
    CHECK(!p.picture.grain.apply);
    commit(front, grainreuse[1], p);
    CHECK(p.grainReused && p.picture.grain.apply && p.picture.grain.seed == 48612);
    CHECK(p.picture.grain.yCount == 0 && p.picture.grain.cbCount == 0 && p.picture.grain.crCount == 0);
}

void reconfigurationAndSplitGroups() {
    Av1Frontend front;
    Av1Picture p{};
    commit(front, video8[0], p);
    CHECK(p.sequenceChanged && !p.resolutionChanged);
    CHECK(front.prepare(view(video10[0]), p) == Result::ok);
    CHECK(p.sequenceChanged && p.resolutionChanged && p.sequence.info.bitDepth == 10);
    CHECK(front.cancel(p.serial) == Result::ok);
    commit(front, video8[1], p); // failed/cancelled reconfiguration kept the old sequence.
    CHECK(p.sequence.info.bitDepth == 8 && !p.sequenceChanged);
    commit(front, video10[0], p);
    CHECK(p.sequenceChanged && p.resolutionChanged);
    commit(front, video10[0], p); // identical repeated sequence preserves equality semantics.
    CHECK(!p.sequenceChanged && !p.resolutionChanged);
    CHECK(front.flush() == Result::ok);

    // Same independently encoded key frame, standalone header plus all tiles.
    Av1ObuList list{};
    CHECK(inspectAv1Obus(view(video10[0]), list) == Result::ok);
    std::vector<uint8_t> split;
    addObu(split, 1, std::vector<uint8_t>(list.obus[1].payload.data,
                                        list.obus[1].payload.data + list.obus[1].payload.size));
    Writer header;
    header.copy(list.obus[2].payload.data, 0, 78); header.trailing();
    addObu(split, 3, header.bytes);
    CHECK(front.prepare(view(split), p) == Result::truncated);
    addObu(split, 4, std::vector<uint8_t>(list.obus[2].payload.data + 10,
                                        list.obus[2].payload.data + list.obus[2].payload.size));
    commit(front, split, p);
    CHECK(p.tileCount == 4 && p.tileGroupCount == 1 && p.picture.headerBits == 78);
    for (const auto& packet : {video8[0], video10[0]}) {
        for (size_t n = 0; n < packet.size(); ++n) {
            Av1Frontend blank;
            Av1Picture unchanged{};
            unchanged.serial = 9876; unchanged.picture.width = 9876;
            CHECK(blank.prepare({packet.data(), n}, unchanged) != Result::ok);
            CHECK(!blank.pending() && blank.parsedFrames() == 0);
            CHECK(unchanged.serial == 9876 && unchanged.picture.width == 9876);
        }
    }
}

void syntaxOnlyPersistenceAndRefusal() {
    // Grammar-only change to real packet: segment 0 ALT_Q=-12. Tile entropy is
    // intentionally opaque and is not a valid decoded-output fixture here.
    Writer key;
    key.copy(video8[0].data() + 16, 0, 29); key.put(1, 1);
    for (unsigned s = 0; s < 8; ++s) for (unsigned f = 0; f < 8; ++f) {
        key.put(s == 0 && f == 0, 1);
        if (s == 0 && f == 0) key.put(500, 9); // signed 9-bit -12.
    }
    key.copy(video8[0].data() + 16, 30, 72); key.align(); key.put(0x80, 8);
    std::vector<uint8_t> keyPacket(video8[0].begin(), video8[0].begin() + 14);
    addObu(keyPacket, 6, key.bytes);
    Av1Frontend front; Av1Picture p{};
    commit(front, keyPacket, p);
    CHECK(p.picture.segmentFeature[0][0] == -12 && p.segmentationUpdateMap && p.segmentationUpdateData);
    Writer inter;
    inter.copy(video8[1].data() + 4, 0, 69); inter.put(1, 1); inter.put(0, 2); // no map/data update.
    inter.copy(video8[1].data() + 4, 70, 121); inter.align(); inter.put(0x80, 8);
    std::vector<uint8_t> interPacket;
    addObu(interPacket, 6, inter.bytes);
    commit(front, interPacket, p);
    CHECK(p.picture.segmentationEnabled && p.picture.segmentFeature[0][0] == -12);
    CHECK(!p.segmentationUpdateMap && !p.segmentationUpdateData);
    CHECK(!p.cdf.entropyStateAvailable);
    auto unknown = video8[1];
    changeBits(unknown, 2 * 8 + 130, 1, 1); // nonidentity global motion, not implemented.
    CHECK(front.prepare(view(unknown), p) == Result::unsupported);
    auto badAlignment = video8[1];
    changeBits(badAlignment, 2 * 8 + 137, 1, 1);
    CHECK(front.prepare(view(badAlignment), p) == Result::malformed);
    auto duplicate = video8[1]; duplicate.insert(duplicate.end(), video8[1].begin() + 2, video8[1].end());
    CHECK(front.prepare(view(duplicate), p) == Result::malformed);
    auto damagedEntropy = video8[1]; damagedEntropy.back() ^= 0xff;
    CHECK(front.prepare(view(damagedEntropy), p) == Result::ok); // Explicit preparation boundary.
    CHECK(front.cancel(p.serial) == Result::ok);

    // All eight segments force Q=0, so CodedLossless=1. Signaling delta_q is
    // forbidden even though the nonzero base Q makes that flag present.
    Writer lossless;
    lossless.copy(video8[0].data() + 16, 0, 29); lossless.put(1, 1);
    for (unsigned s = 0; s < 8; ++s) {
        lossless.put(1, 1); lossless.put(480, 9); // ALT_Q=-32, base Q=32.
        lossless.put(0, 7); // Remaining segment features disabled.
    }
    lossless.put(1, 1); lossless.put(0, 2); lossless.put(0, 1); // delta_q=1, delta_lf=0.
    lossless.align(); lossless.put(0x80, 8);
    std::vector<uint8_t> badLossless(video8[0].begin(), video8[0].begin() + 14);
    addObu(badLossless, 6, lossless.bytes);
    CHECK(front.prepare(view(badLossless), p) == Result::malformed);
    CHECK(!front.pending());
}
} // namespace
int main() {
    realVideo(); lifecycleAndRollback(); idsReferencesAndGrain();
    reconfigurationAndSplitGroups(); syntaxOnlyPersistenceAndRefusal();
    std::puts("AV1 video preparation/reference/CDF-plan lifecycle passed; no entropy or physical decode performed");
}
