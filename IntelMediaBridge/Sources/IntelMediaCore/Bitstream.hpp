// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>

namespace imb::core {

enum class Result : uint32_t {
    ok = 0,
    invalid_argument,
    truncated,
    malformed,
    unsupported,
    missing_reference,
    limit_exceeded,
};

struct ByteView {
    const uint8_t* data{};
    size_t size{};
};

struct Vp9Reference {
    uint32_t width{};
    uint32_t height{};
    uint32_t renderWidth{};
    uint32_t renderHeight{};
    uint8_t profile{};
    uint8_t bitDepth{};
    bool fullRange{};
    bool valid{};
};

struct Vp9ReferenceState {
    Vp9Reference slots[8]{};
    uint8_t profile{};
    uint8_t bitDepth{};
    bool fullRange{};
    bool sequenceValid{};
};

struct Vp9FrameInfo {
    uint32_t width{};
    uint32_t height{};
    uint32_t renderWidth{};
    uint32_t renderHeight{};
    uint8_t profile{};
    uint8_t bitDepth{};
    uint8_t refreshFrameFlags{};
    uint8_t referenceIndices[3]{};
    uint8_t showExistingIndex{};
    bool keyFrame{};
    bool intraOnly{};
    bool showFrame{};
    bool showExisting{};
    bool errorResilient{};
    bool fullRange{};
    // Bit offset immediately after frame dimensions/render dimensions. The
    // remaining uncompressed/compressed headers and tile data are NOT parsed.
    size_t inspectedBits{};
};

// Profile, format, dimensions and reference-prefix inspection; this does NOT
// produce complete codec picture parameters or establish decode validity.
// Output is unchanged on failure. Reference state is never committed by parsing.
Result inspectVp9(ByteView frame, const Vp9ReferenceState& references,
                  Vp9FrameInfo& output) noexcept;

// Call ONLY after a real backend successfully completes and validates a frame.
// The Core stores dimensions/format only; the HAL owns surface handles/fences.
Result commitVp9References(const Vp9FrameInfo& completedFrame,
                           Vp9ReferenceState& references) noexcept;

struct Vp9Superframe {
    ByteView frames[8]{};
    uint8_t count{};
    bool indexed{};
};
Result splitVp9Superframe(ByteView packet, Vp9Superframe& output) noexcept;

struct Av1Obu {
    ByteView payload{};
    uint8_t type{};
    uint8_t temporalId{};
    uint8_t spatialId{};
};

struct Av1ObuList {
    Av1Obu obus[64]{};
    uint32_t count{};
};

// Low-overhead format only; every OBU must carry obu_size. Annex B, frame/tile
// semantics and entropy decoding are outside this inspector's contract.
Result inspectAv1Obus(ByteView packet, Av1ObuList& output) noexcept;

struct Av1SequenceInfo {
    uint32_t maxWidth{};
    uint32_t maxHeight{};
    uint8_t profile{};
    uint8_t bitDepth{};
    uint8_t orderHintBits{};
    bool reducedStillPictureHeader{};
    bool stillPicture{};
    bool filmGrainPresent{};
    bool fullRange{};
};

// Complete sequence_header_obu syntax for Main 4:2:0 8/10-bit admission;
// other profiles, monochrome and spatial/temporal operating points reject.
// This does not parse AV1 frame headers, references, tiles, or film-grain data.
Result inspectAv1Sequence(ByteView payload, Av1SequenceInfo& output) noexcept;

const char* resultName(Result result) noexcept;

} // namespace imb::core
