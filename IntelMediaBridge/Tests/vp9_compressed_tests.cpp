// SPDX-License-Identifier: MIT
// Executes production compressed-header preparation and applies its updates to
// before-header contexts independently captured from pinned libvpx. Compares
// every byte with libvpx's after-header contexts. The oracle is software decode;
// no GPU, post-tile adaptation or decoded-pixel ownership is supplied by Core.
#include "IntelMediaCore/Vp9Decode.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

using namespace imb::core;

namespace {
std::vector<uint8_t> load(const char* filename) {
    std::ifstream input(std::string(IMB_FIXTURE_DIR) + "/" + filename, std::ios::binary);
    assert(input.good());
    return {(std::istreambuf_iterator<char>(input)), {}};
}

uint32_t le32(const uint8_t* value) {
    return uint32_t{value[0]} | (uint32_t{value[1]} << 8) |
           (uint32_t{value[2]} << 16) | (uint32_t{value[3]} << 24);
}

uint64_t fnv(ByteView bytes) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < bytes.size; ++i) {
        hash ^= bytes.data[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

void verifyContext(const Vp9CompressedHeader& header, const uint8_t* oracle) {
    uint8_t result[kVp9ProbabilityBytes + 1]{};
    result[kVp9ProbabilityBytes] = 0xa5;
    assert(applyVp9ProbabilityUpdates(header, {oracle, kVp9ProbabilityBytes},
                                    result, kVp9ProbabilityBytes) == Result::ok);
    assert(std::memcmp(result, oracle + kVp9ProbabilityBytes, kVp9ProbabilityBytes) == 0);
    assert(result[kVp9ProbabilityBytes] == 0xa5);
    // Both in-place and separate output must implement the same transaction.
    std::memcpy(result, oracle, kVp9ProbabilityBytes);
    assert(applyVp9ProbabilityUpdates(header, {result, kVp9ProbabilityBytes},
                                    result, kVp9ProbabilityBytes) == Result::ok);
    assert(std::memcmp(result, oracle + kVp9ProbabilityBytes, kVp9ProbabilityBytes) == 0);
}

void realKeyAndFailureTransactions() {
    const auto frame = load("vp9-key-p0.vp9");
    const auto oracle = load("vp9-key-probability-oracle.bin");
    assert(oracle.size() == 4096);
    Vp9Frontend frontend;
    Vp9Picture picture{};
    assert(frontend.prepareCompressed({frame.data(), frame.size()}, picture) == Result::ok);
    assert(picture.entropy.parsed && picture.entropy.transformMode == 2);
    assert(picture.entropy.referenceMode == 0 && picture.entropy.updateCount == 237);
    assert(picture.entropy.bytesFetched <= picture.compressedHeader.size);
    verifyContext(picture.entropy, oracle.data());
    const auto serial = picture.serial;
    assert(frontend.cancel(serial) == Result::ok);
    assert(!frontend.pending() && frontend.parsedFrames() == 0);

    // A damaged compressed partition can pass the old structural contract but
    // cannot publish a compressed-header candidate or advance syntax references.
    auto damaged = frame;
    std::fill(damaged.begin() + picture.uncompressedHeaderBytes,
              damaged.begin() + picture.uncompressedHeaderBytes + picture.firstPartitionBytes, 0xff);
    damaged[picture.uncompressedHeaderBytes] = 0x7f;
    Vp9Picture structural{};
    assert(frontend.prepare({damaged.data(), damaged.size()}, structural) == Result::ok);
    assert(!structural.entropy.parsed);
    assert(frontend.cancel(structural.serial) == Result::ok);
    const auto saved = picture;
    assert(frontend.prepareCompressed({damaged.data(), damaged.size()}, picture) != Result::ok);
    assert(!frontend.pending() && frontend.parsedFrames() == 0);
    assert(std::memcmp(&picture, &saved, sizeof(picture)) == 0);

    // Prefix truncations are checked in the actual Boolean reader, with no
    // output publication on error. Coder padding need not consume the full span.
    unsigned rejected = 0;
    for (size_t length = 0; length < saved.compressedHeader.size; ++length) {
        // Exact-size backing storage lets ASan check refill loads at the real
        // allocation boundary, including the 0..8-byte initial reservoir cases.
        auto bounded = std::make_unique<uint8_t[]>(length);
        if (length != 0) std::memcpy(bounded.get(), saved.compressedHeader.data, length);
        Vp9Picture prefix = saved;
        prefix.compressedHeader = {bounded.get(), length};
        Vp9CompressedHeader parsed = saved.entropy;
        const auto status = parseVp9CompressedHeader(prefix, parsed);
        if (status != Result::ok) {
            ++rejected;
            assert(std::memcmp(&parsed, &saved.entropy, sizeof(parsed)) == 0);
        }
    }
    assert(rejected > 390);
    assert(frontend.prepareCompressed({frame.data(), frame.size()}, picture) == Result::ok);
    assert(frontend.commitSyntax(picture.serial) == Result::ok);
    const uint8_t showExisting = 0x88;
    assert(frontend.prepareCompressed({&showExisting, 1}, picture) == Result::ok);
    assert(picture.frame.showExisting && !picture.entropy.parsed);
    assert(parseVp9CompressedHeader(picture, picture.entropy) == Result::invalid_argument);
    assert(frontend.commitSyntax(picture.serial) == Result::ok);
    assert(frontend.endOfStream() == Result::ok);
    assert(frontend.prepareCompressed({frame.data(), frame.size()}, picture) == Result::invalid_argument);
    assert(frontend.flush() == Result::ok && frontend.epoch() == 2);
    assert(frontend.prepareCompressed({&showExisting, 1}, picture) == Result::missing_reference);
}

void realVideo(const char* encodedName, const char* oracleName, uint8_t profile,
               bool feedbackRequired) {
    const auto encoded = load(encodedName);
    const auto oracle = load(oracleName);
    assert(encoded.size() > 32 && std::memcmp(encoded.data(), "DKIF", 4) == 0);
    assert(oracle.size() == 4 * 4096);
    Vp9Frontend frontend;
    size_t position = 32;
    unsigned frame = 0;
    unsigned mvChanges = 0;
    while (position < encoded.size()) {
        assert(encoded.size() - position >= 12);
        const size_t size = le32(encoded.data() + position);
        position += 12;
        assert(size <= encoded.size() - position && frame < 4);
        Vp9Picture picture{};
        assert(frontend.prepareCompressed({encoded.data() + position, size}, picture) == Result::ok);
        assert(picture.frame.profile == profile && picture.frame.width == 128 && picture.frame.height == 96);
        assert(picture.entropy.parsed && picture.entropy.transformMode == 3);
        assert(picture.entropy.referenceMode == 0);
        assert(picture.entropy.requiresEntropyFeedback == feedbackRequired);
        verifyContext(picture.entropy, oracle.data() + frame * 4096);
        for (unsigned i = 1804; i < 1873; ++i) if (picture.entropy.updates[i]) ++mvChanges;
        // Syntax commit here models analysis only; known probability bases for
        // the next frame come from actual libvpx decode, not from this commit.
        assert(frontend.commitSyntax(picture.serial) == Result::ok);
        position += size;
        ++frame;
    }
    assert(frame == 4 && mvChanges != 0 && frontend.parsedFrames() == 4);
}

void probabilityBoundaries() {
    Vp9CompressedHeader header{};
    header.parsed = true;
    header.updateCount = 1;
    uint8_t base[kVp9ProbabilityBytes]{};
    uint8_t output[kVp9ProbabilityBytes]{};
    // Independent digest of the original pinned inv_remap_prob for every
    // base in 1..255 and differential symbol in 0..254, in that order.
    uint64_t hash = UINT64_C(14695981039346656037);
    for (unsigned p = 1; p <= 255; ++p) {
        base[1664] = static_cast<uint8_t>(p);
        for (unsigned d = 0; d < 255; ++d) {
            header.updates[1664] = static_cast<uint8_t>(d + 1);
            assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, output, sizeof(output)) == Result::ok);
            assert(output[1664] != 0);
            hash ^= output[1664];
            hash *= UINT64_C(1099511628211);
        }
    }
    assert(hash == UINT64_C(0x5b4d447fd2f0faa6));
    std::memset(output, 0xa5, sizeof(output));
    const auto unchanged = [&]() { for (uint8_t byte : output) assert(byte == 0xa5); };
    base[1664] = 0;
    assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, output, sizeof(output)) == Result::missing_reference);
    unchanged();
    base[1664] = 128;
    assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, output, sizeof(output) - 1) == Result::truncated);
    unchanged();
    header.updates[1664] = 0; header.updates[12] = 1;
    assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, output, sizeof(output)) == Result::malformed);
    unchanged();
    header.updates[12] = 0; header.updates[2010] = 1;
    assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, output, sizeof(output)) == Result::malformed);
    unchanged();
    header.updates[2010] = 0; header.updates[1804] = 2;
    assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, output, sizeof(output)) == Result::malformed);
    unchanged();
    header.updates[1804] = 255; header.updateCount = 2;
    assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, output, sizeof(output)) == Result::malformed);
    unchanged();
    header.updateCount = 1;
    assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, output, sizeof(output)) == Result::ok);
    assert(output[1804] == 255);
}

void selectedModesFromOriginalWriter() {
    // Encoded by the original pinned libvpx vpx_writer/encode_term_subexp;
    // after-header goldens from its original read_compressed_header. These are
    // compressed-header-only fixtures, not synthetic complete decoded pictures.
    // They cover TX_MODE_SELECT, all transform sizes, all reference modes,
    // differential-code boundaries and both high-precision-MV branches.
    constexpr const char* encoded[3]{
        "7f81e3faffffe0002a0ffe8000f57fff000054685fffd003d7fffc75bfffd2db9ff9a1cf75c8cdad3f00e1ffefefa17a179f4000",
        "7f81e3faffffe0002a0ffe8000f57fff000054685fffd003d7fffc75bfffd2db9ff9a2087f9466d69f8070fff7f7d00000",
        "7f81e3faffffe0002a0ffe8000f57fff000054685fffd003d7fffc75bfffd2db9ff9a23651275dcff9466d69f8070fff7f7d0bd0bcfa00"
    };
    constexpr uint64_t expected[3]{UINT64_C(0x5d12966840b7426b),
                                    UINT64_C(0x0bd12c15527842f2),
                                    UINT64_C(0x07c6d96df7667ebf)};
    constexpr uint16_t expectedCount[3]{25, 23, 27};
    uint8_t base[kVp9ProbabilityBytes]{};
    assert(initializeVp9Probabilities(base, sizeof(base), false) == Result::ok);
    for (auto& value : base) if (value != 0) value = 128;
    assert(fnv({base, sizeof(base)}) == UINT64_C(0x67f3b62adbb192a5));
    for (unsigned mode = 0; mode < 3; ++mode) {
        std::vector<uint8_t> bytes;
        for (const char* s = encoded[mode]; *s != '\0'; s += 2) {
            const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
            bytes.push_back(static_cast<uint8_t>(digit(s[0]) * 16 + digit(s[1])));
        }
        Vp9Picture picture{};
        picture.frame.bitDepth = 8;
        picture.interpolationFilter = 4;
        picture.referenceSignBias[1] = true;
        picture.allowHighPrecisionMv = mode != 1;
        picture.compressedHeader = {bytes.data(), bytes.size()};
        Vp9CompressedHeader header{};
        assert(parseVp9CompressedHeader(picture, header) == Result::ok);
        assert(header.parsed && header.transformMode == 4 && header.referenceMode == mode);
        assert(header.updateCount == expectedCount[mode]);
        assert(header.updates[1] == 1 && header.updates[11] == 255);
        assert(header.updates[1869] == (mode == 1 ? 0 : 3));
        uint8_t updated[kVp9ProbabilityBytes]{};
        assert(applyVp9ProbabilityUpdates(header, {base, sizeof(base)}, updated, sizeof(updated)) == Result::ok);
        assert(fnv({updated, sizeof(updated)}) == expected[mode]);
    }
}
} // namespace

int main() {
    realKeyAndFailureTransactions();
    realVideo("vp9-video-p0.ivf", "vp9-video-p0-probability-oracle.bin", 0, false);
    realVideo("vp9-video-p2.ivf", "vp9-video-p2-probability-oracle.bin", 2, true);
    probabilityBoundaries();
    selectedModesFromOriginalWriter();
    std::puts("VP9 compressed headers: real P0/P2 update contexts match independent libvpx, transactional failures, MV and exhaustive inverse remap passed. No pixel/GPU decoding.");
}
