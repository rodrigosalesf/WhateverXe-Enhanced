// SPDX-License-Identifier: MIT
#pragma once

#include "Vp9Probability.hpp"

namespace imb::core {

struct Vp9Picture;

// CPU probability syntax, addressed in the existing 2048-byte iHD context
// layout. Zero means no update. Outside the MV region, a nonzero byte encodes
// the differential symbol plus one; MV entries contain the absolute odd-valued
// probability. These records need a known base context before application.
// They are not post-tile entropy feedback, GPU resources or decoded references.
struct Vp9CompressedHeader {
    uint8_t updates[kVp9ProbabilityBytes]{};
    uint32_t symbolsRead{};
    uint32_t bytesFetched{}; // Reader prefetch, not exact coded bit consumption.
    uint16_t updateCount{};
    uint8_t transformMode{}; // ONLY_4X4 .. TX_MODE_SELECT (0 .. 4).
    uint8_t referenceMode{}; // single=0, compound=1, select=2.
    bool parsed{};
    // When true, saving the header-updated context as a completed frame context
    // would be wrong: actual tile adaptation from the decoder is still needed.
    bool requiresEntropyFeedback{};
};

// Reads the complete boolean-coded compressed header only. The uncompressed
// picture must already have been prepared by Vp9Frontend. Tile entropy remains
// opaque. No output writes occur on failure. A show-existing frame has no
// compressed header and is rejected by this standalone operation.
Result parseVp9CompressedHeader(const Vp9Picture& picture,
                               Vp9CompressedHeader& output) noexcept;

// Applies the parsed updates to an explicitly supplied known context. Preserves
// iHD padding, UV and segmentation bytes; validates destinations and changed
// probability values before writing, including for in-place application.
// Result::missing_reference identifies a zero/unknown differential base value.
// The output is the context BEFORE tile decoding, never the adapted frame-end
// state. This function neither selects nor publishes a persistent context bank.
Result applyVp9ProbabilityUpdates(const Vp9CompressedHeader& header,
                                  ByteView knownContext,
                                  uint8_t* destination,
                                  size_t destinationBytes) noexcept;

} // namespace imb::core
