/*
 * Copyright (c) 2012-2020, Intel Corporation
 * Copyright (c) 2026 IntelMediaBridge contributors
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR
 * OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 */
// Adapted from Intel media-driver 26.3.5 (1b5e6626308a50878b2cd593f7fddc63902597bd),
// CodechalDecodeVp9::ContextBufferInit and CtxBufDiffInit. See
// Documentation/INTEL-SOURCE-MAP.md for exact provenance and modifications.
#include "Vp9Probability.hpp"

namespace imb::core {
namespace {
#include "Vp9ProbabilityTables.inc"

struct Writer {
    uint8_t* bytes;
    size_t offset;
    void byte(uint8_t value) noexcept { bytes[offset++] = value; }
    void skip(size_t length) noexcept { offset += length; }
};

template<size_t N>
void append(Writer& writer, const uint8_t (&values)[N]) noexcept {
    for (const auto value : values) writer.byte(value);
}

template<size_t N, size_t M>
void append(Writer& writer, const uint8_t (&values)[N][M]) noexcept {
    for (const auto& row : values) append(writer, row);
}

void appendCoefficients(Writer& writer,
                        const CODEC_VP9_COEFF_PROBS_MODEL (&values)[2]) noexcept {
    for (size_t block = 0; block < 2; ++block) {
        for (size_t reference = 0; reference < 2; ++reference) {
            for (size_t band = 0; band < 6; ++band) {
                const size_t contexts = band == 0 ? 3 : 6;
                for (size_t context = 0; context < contexts; ++context)
                    append(writer, values[block][reference][band][context]);
            }
        }
    }
}

void interDefaults(uint8_t* destination, bool keyFrame) noexcept {
    Writer writer{destination, kVp9InterProbabilityOffset};
    if (keyFrame) {
        // Preserve upstream's update semantics: hardware ignores these fields
        // for key frames. A full initialization has already zeroed them.
        writer.skip(21 + 8 + 4 + 5 + 10 + 5 + 36);
    } else {
        append(writer, DefaultInterModeProbs);
        append(writer, DefaultSwitchableInterpProb);
        append(writer, DefaultIntraInterProb);
        append(writer, DefaultCompInterProb);
        append(writer, DefaultSingleRefProb);
        append(writer, DefaultCompRefProb);
        append(writer, DefaultIFYProb);
    }
    if (keyFrame) append(writer, DefaultKFPartitionProb);
    else append(writer, DefaultPartitionProb);

    if (keyFrame) {
        writer.skip(3 + 44 + 18 + 4);
    } else {
        append(writer, DefaultNmvContext.joints);
        for (const auto& component : DefaultNmvContext.comps) {
            writer.byte(component.sign);
            append(writer, component.classes);
            append(writer, component.class0);
            append(writer, component.bits);
        }
        for (const auto& component : DefaultNmvContext.comps) {
            append(writer, component.class0_fp);
            append(writer, component.fp);
        }
        for (const auto& component : DefaultNmvContext.comps) {
            writer.byte(component.class0_hp);
            writer.byte(component.hp);
        }
    }
    writer.skip(47);
    if (keyFrame) append(writer, DefaultKFUVModeProb);
    else append(writer, DefaultIFUVProbs);
}

static_assert(12 + 52 + 4 * 396 + 16 + 3 == kVp9InterProbabilityOffset);
static_assert(kVp9InterProbabilityOffset + 21 + 8 + 4 + 5 + 10 + 5 + 36 + 48 +
              3 + 44 + 18 + 4 + 47 + 90 == kVp9SegmentationProbabilityOffset);
static_assert(kVp9SegmentationProbabilityOffset + 7 + 3 + 28 == kVp9ProbabilityBytes);
} // namespace

Result initializeVp9Probabilities(uint8_t* destination, size_t length,
                                  bool keyFrame) noexcept {
    if (destination == nullptr) return Result::invalid_argument;
    if (length < kVp9ProbabilityBytes) return Result::truncated;
    for (size_t i = 0; i < kVp9SegmentationProbabilityOffset; ++i) destination[i] = 0;
    Writer writer{destination, 0};
    append(writer, DefaultTxProbs.p8x8);
    append(writer, DefaultTxProbs.p16x16);
    append(writer, DefaultTxProbs.p32x32);
    writer.skip(52);
    appendCoefficients(writer, DefaultCoefProbs4x4);
    appendCoefficients(writer, DefaultCoefPprobs8x8);
    appendCoefficients(writer, DefaultCoefProbs16x16);
    appendCoefficients(writer, DefaultCoefProbs32x32);
    writer.skip(16);
    append(writer, DefaultMbskipProbs);
    interDefaults(destination, keyFrame);
    for (size_t i = kVp9SegmentationProbabilityOffset + 10; i < kVp9ProbabilityBytes; ++i)
        destination[i] = 0;
    return Result::ok;
}

Result resetVp9InterProbabilities(uint8_t* destination, size_t length,
                                  bool keyFrame) noexcept {
    if (destination == nullptr) return Result::invalid_argument;
    if (length < kVp9ProbabilityBytes) return Result::truncated;
    interDefaults(destination, keyFrame);
    return Result::ok;
}
} // namespace imb::core
