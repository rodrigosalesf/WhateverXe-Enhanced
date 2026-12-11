// SPDX-License-Identifier: MIT
#pragma once

#include "Bitstream.hpp"

namespace imb::core {

inline constexpr size_t kVp9ProbabilityBytes = 2048;
inline constexpr size_t kVp9InterProbabilityOffset = 1667;
inline constexpr size_t kVp9SegmentationProbabilityOffset = 2010;

// Intel iHD Gen12 probability-buffer layout. As in upstream ContextBufferInit,
// bytes [2010,2020) (7 segmentation tree + 3 prediction probabilities) remain
// caller-owned and unchanged. All other bytes are initialized deterministically.
// No hardware resource is allocated or submitted by these functions.
Result initializeVp9Probabilities(uint8_t* destination, size_t length,
                                  bool keyFrame) noexcept;

// Same update semantics as iHD CtxBufDiffInit. For key frames the inter-only
// fields remain untouched because hardware uses its default buffer for them.
// This updates only bytes [1667,2010), and does not reset entropy history.
Result resetVp9InterProbabilities(uint8_t* destination, size_t length,
                                  bool keyFrame) noexcept;

} // namespace imb::core
