// SPDX-License-Identifier: MIT
// Original bounded inspectors based on VP9 Bitstream Specification sections 6.2
// and AV1 Bitstream Specification sections 5.3/5.5. No entropy decoder is included.
#include "Bitstream.hpp"

namespace imb::core {
namespace {
constexpr size_t kMaxPacketBytes = 64U * 1024U * 1024U;
constexpr uint32_t kMaxDimension = 8192;

Result inputStatus(ByteView input) noexcept {
    if (input.data == nullptr) return Result::invalid_argument;
    if (input.size == 0) return Result::truncated;
    if (input.size > kMaxPacketBytes) return Result::limit_exceeded;
    return Result::ok;
}

class Bits {
public:
    explicit Bits(ByteView input) noexcept : input_(input) {}
    uint32_t read(uint32_t count) noexcept {
        if (count > 32 || count > input_.size * 8 - position_) {
            error_ = true;
            return 0;
        }
        uint32_t value = 0;
        for (uint32_t i = 0; i < count; ++i, ++position_)
            value = (value << 1) | ((input_.data[position_ / 8] >> (7 - position_ % 8)) & 1U);
        return value;
    }
    bool flag() noexcept { return read(1) != 0; }
    bool good() const noexcept { return !error_; }
    size_t position() const noexcept { return position_; }
    bool trailingBits() noexcept {
        if (!flag()) return false;
        while (position_ % 8 != 0 && good()) {
            if (flag()) return false;
        }
        if (!good()) return false;
        // AV1 trailing_bits(nbBits) consumes the entire declared OBU payload,
        // including optional whole zero padding bytes, not only byte alignment.
        while (position_ / 8 < input_.size) {
            if (input_.data[position_ / 8] != 0) return false;
            position_ += 8;
        }
        return true;
    }
    bool uvlc() noexcept {
        unsigned leading = 0;
        while (good() && !flag()) {
            if (++leading == 32) return false;
        }
        read(leading);
        return good();
    }
private:
    ByteView input_;
    size_t position_{};
    bool error_{};
};

bool supportedVp9Format(uint8_t profile, uint8_t depth) noexcept {
    return (profile == 0 && depth == 8) || (profile == 2 && depth == 10);
}

Result vp9Color(Bits& bits, Vp9FrameInfo& frame) noexcept {
    frame.bitDepth = frame.profile >= 2 ? (bits.flag() ? 12 : 10) : 8;
    const uint32_t colorSpace = bits.read(3);
    if (!bits.good()) return Result::truncated;
    if (frame.bitDepth == 12) return Result::unsupported;
    // RGB requires profile 1/3; target profiles 0/2 have fixed 4:2:0 sampling.
    if (colorSpace >= 6) return Result::malformed; // reserved / RGB
    frame.fullRange = bits.flag();
    return bits.good() ? Result::ok : Result::truncated;
}

void vp9Dimensions(Bits& bits, Vp9FrameInfo& frame) noexcept {
    frame.width = bits.read(16) + 1;
    frame.height = bits.read(16) + 1;
}

void vp9RenderDimensions(Bits& bits, Vp9FrameInfo& frame) noexcept {
    if (bits.flag()) {
        frame.renderWidth = bits.read(16) + 1;
        frame.renderHeight = bits.read(16) + 1;
    } else {
        frame.renderWidth = frame.width;
        frame.renderHeight = frame.height;
    }
}

bool validReference(const Vp9Reference& reference, uint8_t profile, uint8_t depth) noexcept {
    return reference.valid && reference.profile == profile && reference.bitDepth == depth &&
           reference.width > 0 && reference.height > 0 &&
           reference.width <= kMaxDimension && reference.height <= kMaxDimension &&
           reference.renderWidth > 0 && reference.renderHeight > 0 &&
           reference.renderWidth <= kMaxDimension && reference.renderHeight <= kMaxDimension;
}

bool legalAv1Level(uint32_t level) noexcept { return level <= 23 || level == 31; }
} // namespace

Result inspectVp9(ByteView input, const Vp9ReferenceState& references,
                  Vp9FrameInfo& output) noexcept {
    const Result status = inputStatus(input);
    if (status != Result::ok) return status;
    Bits bits(input);
    Vp9FrameInfo frame{};
    if (bits.read(2) != 2) return Result::malformed;
    const uint32_t lowProfile = bits.read(1);
    frame.profile = static_cast<uint8_t>(lowProfile | (bits.read(1) << 1));
    if (frame.profile == 3 && bits.flag()) return Result::malformed;
    if (frame.profile != 0 && frame.profile != 2) return Result::unsupported;
    frame.showExisting = bits.flag();
    if (frame.showExisting) {
        frame.showExistingIndex = static_cast<uint8_t>(bits.read(3));
        if (!bits.good()) return Result::truncated;
        const auto& reference = references.slots[frame.showExistingIndex];
        const uint8_t expectedDepth = frame.profile == 0 ? 8 : 10;
        if (!validReference(reference, frame.profile, expectedDepth)) return Result::missing_reference;
        frame.width = reference.width;
        frame.height = reference.height;
        frame.renderWidth = reference.renderWidth;
        frame.renderHeight = reference.renderHeight;
        frame.bitDepth = reference.bitDepth;
        frame.fullRange = reference.fullRange;
        frame.showFrame = true;
        frame.inspectedBits = bits.position();
        output = frame;
        return Result::ok;
    }
    frame.keyFrame = !bits.flag();
    frame.showFrame = bits.flag();
    frame.errorResilient = bits.flag();
    if (!bits.good()) return Result::truncated;

    if (frame.keyFrame) {
        if (bits.read(24) != 0x498342U)
            return bits.good() ? Result::malformed : Result::truncated;
        const auto color = vp9Color(bits, frame);
        if (color != Result::ok) return color;
        vp9Dimensions(bits, frame);
        vp9RenderDimensions(bits, frame);
        frame.refreshFrameFlags = 0xff;
    } else {
        frame.intraOnly = !frame.showFrame && bits.flag();
        if (!frame.errorResilient) bits.read(2); // reset_frame_context
        if (!bits.good()) return Result::truncated;
        if (frame.intraOnly) {
            if (bits.read(24) != 0x498342U)
                return bits.good() ? Result::malformed : Result::truncated;
            if (frame.profile > 0) {
                const auto color = vp9Color(bits, frame);
                if (color != Result::ok) return color;
            } else {
                frame.bitDepth = 8; // VP9 implicit profile-0 intra-only color config
                frame.fullRange = false;
            }
            frame.refreshFrameFlags = static_cast<uint8_t>(bits.read(8));
            vp9Dimensions(bits, frame);
            vp9RenderDimensions(bits, frame);
        } else {
            if (!references.sequenceValid || references.profile != frame.profile ||
                !supportedVp9Format(references.profile, references.bitDepth))
                return Result::missing_reference;
            frame.bitDepth = references.bitDepth;
            frame.fullRange = references.fullRange;
            frame.refreshFrameFlags = static_cast<uint8_t>(bits.read(8));
            for (auto& index : frame.referenceIndices) {
                index = static_cast<uint8_t>(bits.read(3));
                bits.read(1); // ref_frame_sign_bias
                if (!bits.good()) return Result::truncated;
                if (!validReference(references.slots[index], frame.profile, frame.bitDepth))
                    return Result::missing_reference;
            }
            bool inherited = false;
            for (const auto index : frame.referenceIndices) {
                if (bits.flag()) {
                    frame.width = references.slots[index].width;
                    frame.height = references.slots[index].height;
                    inherited = true;
                    break;
                }
            }
            if (!inherited) vp9Dimensions(bits, frame);
            vp9RenderDimensions(bits, frame);
        }
    }
    if (!bits.good()) return Result::truncated;
    if (frame.width > kMaxDimension || frame.height > kMaxDimension ||
        frame.renderWidth > kMaxDimension || frame.renderHeight > kMaxDimension)
        return Result::unsupported;
    frame.inspectedBits = bits.position();
    output = frame;
    return Result::ok;
}

Result commitVp9References(const Vp9FrameInfo& frame, Vp9ReferenceState& references) noexcept {
    if (!supportedVp9Format(frame.profile, frame.bitDepth) || frame.width == 0 ||
        frame.height == 0 || frame.width > kMaxDimension || frame.height > kMaxDimension ||
        frame.renderWidth == 0 || frame.renderHeight == 0 || frame.renderWidth > kMaxDimension ||
        frame.renderHeight > kMaxDimension)
        return Result::invalid_argument;
    if (frame.showExisting) return Result::ok;
    if (frame.keyFrame && frame.refreshFrameFlags != 0xff) return Result::invalid_argument;
    const Vp9Reference reference{frame.width, frame.height, frame.renderWidth, frame.renderHeight,
                                 frame.profile, frame.bitDepth, frame.fullRange, true};
    for (uint32_t i = 0; i < 8; ++i)
        if ((frame.refreshFrameFlags & (1U << i)) != 0) references.slots[i] = reference;
    references.profile = frame.profile;
    references.bitDepth = frame.bitDepth;
    references.fullRange = frame.fullRange;
    references.sequenceValid = true;
    return Result::ok;
}

Result splitVp9Superframe(ByteView packet, Vp9Superframe& output) noexcept {
    const Result status = inputStatus(packet);
    if (status != Result::ok) return status;
    Vp9Superframe parsed{};
    const uint8_t marker = packet.data[packet.size - 1];
    if ((marker & 0xe0U) != 0xc0U) {
        parsed.frames[0] = packet;
        parsed.count = 1;
        output = parsed;
        return Result::ok;
    }
    const size_t count = (marker & 7U) + 1;
    const size_t magnitude = ((marker >> 3) & 3U) + 1;
    const size_t indexBytes = 2 + count * magnitude;
    if (indexBytes > packet.size) return Result::truncated;
    const size_t dataEnd = packet.size - indexBytes;
    if (packet.data[dataEnd] != marker) return Result::malformed;
    size_t position = 0;
    size_t index = dataEnd + 1;
    for (size_t i = 0; i < count; ++i) {
        uint32_t frameBytes = 0;
        for (size_t j = 0; j < magnitude; ++j)
            frameBytes |= static_cast<uint32_t>(packet.data[index++]) << (8 * j);
        if (frameBytes == 0 || frameBytes > dataEnd - position) return Result::malformed;
        parsed.frames[i] = {packet.data + position, frameBytes};
        position += frameBytes;
    }
    if (position != dataEnd) return Result::malformed;
    parsed.count = static_cast<uint8_t>(count);
    parsed.indexed = true;
    output = parsed;
    return Result::ok;
}

Result inspectAv1Obus(ByteView packet, Av1ObuList& output) noexcept {
    const Result status = inputStatus(packet);
    if (status != Result::ok) return status;
    Av1ObuList parsed{};
    size_t offset = 0;
    while (offset < packet.size) {
        if (parsed.count == 64) return Result::limit_exceeded;
        const uint8_t header = packet.data[offset++];
        if ((header & 0x81U) != 0) return Result::malformed;
        const uint8_t type = (header >> 3) & 0x0fU;
        if (type == 0 || (type > 8 && type < 15)) return Result::unsupported;
        if ((header & 2U) == 0) return Result::unsupported; // low-overhead size-delimited OBUs only
        Av1Obu obu{};
        obu.type = type;
        if ((header & 4U) != 0) {
            if (offset == packet.size) return Result::truncated;
            const uint8_t extension = packet.data[offset++];
            if ((extension & 7U) != 0) return Result::malformed;
            obu.temporalId = extension >> 5;
            obu.spatialId = (extension >> 3) & 3U;
            if (obu.temporalId != 0 || obu.spatialId != 0) return Result::unsupported;
        }
        uint64_t payloadBytes = 0;
        bool terminated = false;
        for (size_t i = 0; i < 8; ++i) {
            if (offset == packet.size) return Result::truncated;
            const uint8_t byte = packet.data[offset++];
            payloadBytes |= static_cast<uint64_t>(byte & 0x7fU) << (i * 7);
            if ((byte & 0x80U) == 0) { terminated = true; break; }
        }
        if (!terminated || payloadBytes > UINT32_MAX) return Result::malformed;
        if (payloadBytes > packet.size - offset) return Result::truncated;
        if (type == 2 && payloadBytes != 0) return Result::malformed;
        if (type != 2 && type != 15 && payloadBytes == 0) return Result::malformed;
        obu.payload = {packet.data + offset, static_cast<size_t>(payloadBytes)};
        parsed.obus[parsed.count++] = obu;
        offset += static_cast<size_t>(payloadBytes);
    }
    output = parsed;
    return Result::ok;
}

Result inspectAv1Sequence(ByteView payload, Av1SequenceInfo& output) noexcept {
    const Result status = inputStatus(payload);
    if (status != Result::ok) return status;
    Bits bits(payload);
    Av1SequenceInfo sequence{};
    sequence.profile = static_cast<uint8_t>(bits.read(3));
    sequence.stillPicture = bits.flag();
    sequence.reducedStillPictureHeader = bits.flag();
    if (sequence.profile != 0) return Result::unsupported;
    if (sequence.reducedStillPictureHeader && !sequence.stillPicture) return Result::malformed;
    if (sequence.reducedStillPictureHeader) {
        if (!legalAv1Level(bits.read(5))) return Result::malformed;
    } else {
        bool decoderModel = false;
        uint32_t delayBits = 0;
        if (bits.flag()) { // timing_info_present_flag
            const uint32_t displayTick = bits.read(32);
            const uint32_t timeScale = bits.read(32);
            if (!bits.good()) return Result::truncated;
            if (displayTick == 0 || timeScale == 0) return Result::malformed;
            if (bits.flag() && !bits.uvlc()) return bits.good() ? Result::malformed : Result::truncated;
            decoderModel = bits.flag();
            if (decoderModel) {
                delayBits = bits.read(5) + 1;
                const uint32_t decodingTick = bits.read(32);
                bits.read(5); // buffer_removal_time_length_minus_1
                bits.read(5); // frame_presentation_time_length_minus_1
                if (!bits.good()) return Result::truncated;
                if (decodingTick == 0) return Result::malformed;
            }
        }
        const bool initialDisplayDelay = bits.flag();
        const uint32_t operatingPointsMinus1 = bits.read(5);
        if (!bits.good()) return Result::truncated;
        if (operatingPointsMinus1 != 0) return Result::unsupported;
        if (bits.read(12) != 0) return Result::unsupported;
        const uint32_t level = bits.read(5);
        if (!legalAv1Level(level)) return Result::malformed;
        if (level > 7) bits.read(1); // seq_tier
        if (decoderModel && bits.flag()) {
            bits.read(delayBits);
            bits.read(delayBits);
            bits.read(1); // low_delay_mode_flag
        }
        if (initialDisplayDelay && bits.flag()) bits.read(4);
    }
    const uint32_t widthBits = bits.read(4) + 1;
    const uint32_t heightBits = bits.read(4) + 1;
    sequence.maxWidth = bits.read(widthBits) + 1;
    sequence.maxHeight = bits.read(heightBits) + 1;
    if (!sequence.reducedStillPictureHeader && bits.flag()) {
        const uint32_t deltaLength = bits.read(4) + 2;
        const uint32_t additionalLength = bits.read(3) + 1;
        if (deltaLength + additionalLength > 16) return Result::malformed;
    }
    bits.read(3); // superblock size, filter intra, intra edge filter
    if (!sequence.reducedStillPictureHeader) {
        bits.read(4); // interintra, masked compound, warped motion, dual filter
        const bool orderHint = bits.flag();
        if (orderHint) bits.read(2); // joint compound and reference-frame MVs
        const bool chooseScreenContent = bits.flag();
        const uint32_t forceScreenContent = chooseScreenContent ? 2 : bits.read(1);
        if (forceScreenContent != 0) {
            if (!bits.flag()) bits.read(1); // seq_force_integer_mv
        }
        if (orderHint) sequence.orderHintBits = static_cast<uint8_t>(bits.read(3) + 1);
    }
    bits.read(3); // superres, CDEF, restoration
    sequence.bitDepth = bits.flag() ? 10 : 8; // Main cannot signal twelve_bit
    const bool monochrome = bits.flag();
    if (!bits.good()) return Result::truncated;
    if (monochrome) return Result::unsupported;
    uint32_t primaries = 2, transfer = 2, matrix = 2;
    if (bits.flag()) {
        primaries = bits.read(8);
        transfer = bits.read(8);
        matrix = bits.read(8);
    }
    if (!bits.good()) return Result::truncated;
    // Identity RGB signals 4:4:4, which is invalid for the Main profile.
    if (primaries == 1 && transfer == 13 && matrix == 0) return Result::malformed;
    sequence.fullRange = bits.flag();
    const uint32_t chromaSamplePosition = bits.read(2);
    if (chromaSamplePosition == 3) return Result::malformed;
    if (matrix == 0) return Result::malformed; // identity matrix requires 4:4:4
    bits.read(1); // separate_uv_delta_q
    sequence.filmGrainPresent = bits.flag();
    if (!bits.good()) return Result::truncated;
    if (!bits.trailingBits()) return bits.good() ? Result::malformed : Result::truncated;
    if (sequence.maxWidth > kMaxDimension || sequence.maxHeight > kMaxDimension)
        return Result::unsupported;
    output = sequence;
    return Result::ok;
}

const char* resultName(Result result) noexcept {
    switch (result) {
        case Result::ok: return "ok";
        case Result::invalid_argument: return "invalid_argument";
        case Result::truncated: return "truncated";
        case Result::malformed: return "malformed";
        case Result::unsupported: return "unsupported";
        case Result::missing_reference: return "missing_reference";
        case Result::limit_exceeded: return "limit_exceeded";
    }
    return "unknown";
}
} // namespace imb::core
