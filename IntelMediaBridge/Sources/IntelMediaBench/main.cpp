// SPDX-License-Identifier: BSD-3-Clause
// Product validation client. This executable contains no software video decoder.
#include <IntelMediaCore/Bitstream.hpp>
#include <IntelMediaCore/Vp9Decode.hpp>
#include <IntelMediaCore/Av1Decode.hpp>
#include <IntelMediaHAL/Service.hpp>
#include <IntelMediaSurface/Surface.hpp>
#if defined(__APPLE__)
#include <IntelMediaHAL/DarwinClient.hpp>
#endif
#include <array>
#include <charconv>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <new>
#include <string>
#include <vector>

namespace {
constexpr uint32_t maximumPacket = 32u * 1024u * 1024u;
uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (uint16_t(p[1]) << 8)); }
uint32_t le32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
bool number(const char* text, uint32_t& value) {
    const auto end = text + std::strlen(text);
    const auto result = std::from_chars(text, end, value);
    return result.ec == std::errc{} && result.ptr == end;
}
int failure(const char* status, uint64_t frame = 0) {
    std::cout << "{\"status\":\"" << status << "\",\"frame_index\":" << frame
              << ",\"hardware_validated\":false}\n";
    return 2;
}
bool read(std::ifstream& stream, void* target, size_t count) {
    stream.read(static_cast<char*>(target), static_cast<std::streamsize>(count));
    return static_cast<size_t>(stream.gcount()) == count;
}
int inspect(const char* path, bool prepare = false) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return failure("file_open_failed");
    std::array<uint8_t, 32> header{};
    if (!read(stream, header.data(), header.size())) return failure("truncated_ivf_header");
    if (std::memcmp(header.data(), "DKIF", 4) || le16(header.data() + 4) != 0 ||
        le16(header.data() + 6) != 32) return failure("unsupported_ivf_header");
    const bool vp9 = std::memcmp(header.data() + 8, "VP90", 4) == 0;
    const bool av1 = std::memcmp(header.data() + 8, "AV01", 4) == 0;
    if (!vp9 && !av1) return failure("unsupported_ivf_codec");
    const auto width = le16(header.data() + 12), height = le16(header.data() + 14);
    const auto rate = le32(header.data() + 16), scale = le32(header.data() + 20);
    if (!width || !height || width > 3840 || height > 2160 || !rate || !scale)
        return failure("invalid_ivf_dimensions_or_timebase");
    uint64_t packets = 0, inspected = 0, missing_references = 0, payload_bytes = 0;
    uint32_t observed_depth = 0, observed_profile = 0;
    uint64_t tiles = 0;
    imb::core::Vp9Frontend frontend;
    imb::core::Av1Frontend av1Frontend;
    std::vector<uint8_t> storage;
    for (;;) {
        std::array<uint8_t, 12> frame_header{};
        stream.read(reinterpret_cast<char*>(frame_header.data()), frame_header.size());
        if (stream.gcount() == 0 && stream.eof()) break;
        if (stream.gcount() != static_cast<std::streamsize>(frame_header.size())) return failure("truncated_ivf_frame_header", packets);
        const uint32_t size = le32(frame_header.data());
        if (!size || size > maximumPacket) return failure("packet_size_limit", packets);
        storage.resize(size);
        if (!read(stream, storage.data(), storage.size())) return failure("truncated_ivf_packet", packets);
        if (payload_bytes > UINT64_MAX - size || packets == UINT64_MAX) return failure("counter_overflow", packets);
        payload_bytes += size;
        const imb::core::ByteView packet{storage.data(), storage.size()};
        if (vp9) {
            imb::core::Vp9Superframe frames{};
            auto result = imb::core::splitVp9Superframe(packet, frames);
            if (result != imb::core::Result::ok) return failure(imb::core::resultName(result), packets);
            for (uint8_t i = 0; i < frames.count; ++i) {
                if (prepare) {
                    imb::core::Vp9Picture picture{};
                    result = frontend.prepareCompressed(frames.frames[i], picture);
                    if (result != imb::core::Result::ok) return failure(imb::core::resultName(result), packets);
                    if (picture.frame.width > 3840 || picture.frame.height > 2160)
                        return failure("target_dimensions_exceeded", packets);
                    observed_depth = picture.frame.bitDepth;
                    observed_profile = picture.frame.profile;
                    tiles += picture.tileCount;
                    ++inspected;
                    result = frontend.commitSyntax(picture.serial);
                    if (result != imb::core::Result::ok) return failure(imb::core::resultName(result), packets);
                    continue; // Syntax references are explicitly distinct from decoded references.
                }
                imb::core::Vp9FrameInfo info{};
                const imb::core::Vp9ReferenceState references{};
                result = imb::core::inspectVp9(frames.frames[i], references, info);
                if (result == imb::core::Result::missing_reference) { ++missing_references; continue; }
                if (result != imb::core::Result::ok) return failure(imb::core::resultName(result), packets);
                observed_depth = info.bitDepth; observed_profile = info.profile; ++inspected;
                // No decoded surface exists. Never commit reference state here.
            }
        } else {
            if (prepare) {
                imb::core::Av1Picture frame{};
                auto result = av1Frontend.prepare(packet, frame);
                if (result != imb::core::Result::ok) return failure(imb::core::resultName(result), packets);
                if (frame.picture.width > 3840 || frame.picture.height > 2160)
                    return failure("target_dimensions_exceeded", packets);
                observed_depth = frame.sequence.info.bitDepth;
                observed_profile = frame.sequence.info.profile;
                tiles += frame.tileCount;
                ++inspected;
                result = av1Frontend.commitSyntax(frame.serial);
                if (result != imb::core::Result::ok) return failure(imb::core::resultName(result), packets);
            } else {
            imb::core::Av1ObuList list{};
            auto result = imb::core::inspectAv1Obus(packet, list);
            if (result != imb::core::Result::ok) return failure(imb::core::resultName(result), packets);
            for (uint32_t i = 0; i < list.count; ++i) if (list.obus[i].type == 1) {
                imb::core::Av1SequenceInfo sequence{};
                result = imb::core::inspectAv1Sequence(list.obus[i].payload, sequence);
                if (result != imb::core::Result::ok) return failure(imb::core::resultName(result), packets);
                observed_depth = sequence.bitDepth; observed_profile = sequence.profile; ++inspected;
            }
            }
        }
        ++packets;
    }
    if (!packets) return failure("empty_ivf");
    const auto declared = le32(header.data() + 24);
    if (declared && declared != packets) return failure("ivf_frame_count_mismatch", packets);
    if (prepare && (vp9 ? frontend.endOfStream() : av1Frontend.endOfStream()) != imb::core::Result::ok)
        return failure("frontend_eos_failed");
    std::cout << "{\"status\":\"" << (prepare ? "prepared_syntax" : "inspected")
              << "\",\"scope\":\"" << (prepare ? "picture_state_probability_syntax_and_tile_envelopes" : "framing_and_header_inspection_only")
              << "\",\"codec\":\""
              << (vp9 ? "vp9" : "av1") << "\",\"container_width\":" << width
              << ",\"container_height\":" << height << ",\"packets\":" << packets
              << ",\"payload_bytes\":" << payload_bytes << ",\"inspected_headers\":" << inspected
              << ",\"unresolved_reference_headers\":" << missing_references
              << ",\"observed_profile\":" << observed_profile << ",\"observed_bit_depth\":" << observed_depth
              << ",\"prepared_tiles\":" << tiles
              << ",\"full_bitstream_validated\":false,\"decoded_frames\":0,\"hardware_validated\":false}\n";
    return 0;
}
int compare(const char* format, uint32_t width, uint32_t height, const char* reference, const char* candidate) {
    using namespace imb::surface;
    const bool nv12 = std::strcmp(format, "nv12") == 0;
    if (!nv12 && std::strcmp(format, "p010") != 0) return failure("unsupported_pixel_format");
    // Input files use tightly packed, even-dimension 4:2:0 frames, no headers.
    if ((width & 1u) || (height & 1u)) return failure("raw_comparison_requires_even_dimensions");
    Layout layout{};
    if (makeLinearLayout(nv12 ? PixelFormat::NV12 : PixelFormat::P010, width, height, 1, 1, layout) != Error::None)
        return failure("invalid_surface_layout");
    const auto bytes = static_cast<size_t>(layout.allocationBytes);
    std::ifstream left(reference, std::ios::binary), right(candidate, std::ios::binary);
    if (!left || !right) return failure("file_open_failed");
    std::vector<uint8_t> a(bytes), b(bytes);
    uint64_t frames = 0, mismatches = 0;
    for (;;) {
        left.read(reinterpret_cast<char*>(a.data()), static_cast<std::streamsize>(bytes));
        right.read(reinterpret_cast<char*>(b.data()), static_cast<std::streamsize>(bytes));
        if (!left.gcount() && !right.gcount() && left.eof() && right.eof()) break;
        if (left.gcount() != static_cast<std::streamsize>(bytes) || right.gcount() != static_cast<std::streamsize>(bytes))
            return failure("raw_size_or_frame_count_mismatch", frames);
        if (!nv12) for (size_t i = 0; i < bytes; i += 2)
            if ((a[i] & 63u) || (b[i] & 63u)) return failure("invalid_p010_low_bits", frames);
        uint32_t crc_a = 0, crc_b = 0;
        std::array<ConstPlaneView, 2> views_a{}, views_b{};
        for (size_t i = 0; i < 2; ++i) {
            const auto& plane = layout.planes[i];
            views_a[i] = {a.data() + plane.offset, plane.width, plane.height, plane.bytesPerRow, plane.storageBytes};
            views_b[i] = {b.data() + plane.offset, plane.width, plane.height, plane.bytesPerRow, plane.storageBytes};
        }
        if (activeRowCRC32C(layout, views_a, crc_a) != Error::None ||
            activeRowCRC32C(layout, views_b, crc_b) != Error::None) return failure("invalid_output", frames);
        const bool equal = std::memcmp(a.data(), b.data(), bytes) == 0;
        if (!equal) ++mismatches;
        std::cout << "{\"event\":\"frame_comparison\",\"index\":" << frames << ",\"exact_match\":"
                  << (equal ? "true" : "false") << ",\"reference_crc32c\":" << crc_a
                  << ",\"candidate_crc32c\":" << crc_b << "}\n";
        ++frames;
    }
    if (!frames) return failure("no_output_frames");
    std::cout << "{\"status\":\"" << (mismatches ? "output_mismatch" : "exact_match")
              << "\",\"frames\":" << frames << ",\"mismatches\":" << mismatches
              << ",\"hardware_execution_proven\":false}\n";
    return mismatches ? 4 : 0;
}
int capabilities() {
    imb::hal::Service compiled_contract;
    IMBQueryRequest request{{IMB_ABI_VERSION, sizeof(IMBQueryRequest), 1}};
    IMBQueryResponse response{}; size_t bytes = sizeof(response);
    if (!compiled_contract.dispatch(IMB_SELECTOR_QUERY, &request, sizeof(request), &response, &bytes)) return 2;
    std::cout << "{\"status\":\"backend_unavailable\",\"scope\":\"compiled_software_contract\","
                 "\"device_observed\":false,\"dext_connection_attempted\":false,\"target_vendor\":32902,"
                 "\"target_device\":18083,\"hardware_codec_mask\":" << response.hardware_codec_mask
              << ",\"decoded_frames\":0,\"blocker\":\"no_cooperative_gpu_owner\"}\n";
    return 0;
}
int requireHardware(const char* codec, uint32_t depth, uint32_t width, uint32_t height) {
    const bool vp9 = std::strcmp(codec, "vp9") == 0;
    if ((!vp9 && std::strcmp(codec, "av1")) || (depth != 8 && depth != 10) ||
        !width || !height || width > 3840 || height > 2160) return failure("invalid_hardware_request");
#if defined(__APPLE__)
    imb::hal::DarwinClient client;
    const auto transport = client.connect();
    if (transport) {
        std::cout << "{\"status\":\"backend_unavailable\",\"reason\":\"dext_connection_failed\",\"transport_status\":"
                  << transport << ",\"decoded_frames\":0,\"software_fallback\":false}\n";
        return 3;
    }
    IMBOpenRequest request{};
    request.header = {IMB_ABI_VERSION, sizeof(request), 1};
    request.codec = vp9 ? IMB_CODEC_VP9 : IMB_CODEC_AV1;
    request.profile = vp9 && depth == 10 ? 2 : 0;
    request.bit_depth = depth; request.mode = IMB_MODE_HARDWARE_REQUIRED;
    request.width = width; request.height = height;
    IMBOpenResponse response{}; size_t bytes = sizeof(response);
    const auto result = client.call(IMB_SELECTOR_OPEN_SESSION, &request, sizeof(request), &response, bytes);
    if (result) return failure("driver_transport_failure");
    // Session admission alone is never decode proof. This release has no owner
    // submit/fence transport; unexpected admission still cannot qualify hardware.
    const auto status = response.reply.status == IMB_STATUS_OK ? IMB_STATUS_BACKEND_PARTIAL : response.reply.status;
    std::cout << "{\"status\":\"" << imb::hal::statusName(status)
              << "\",\"decoded_frames\":0,\"software_fallback\":false,\"hardware_validated\":false}\n";
#else
    std::cout << "{\"status\":\"backend_unavailable\",\"reason\":\"darwin_driverkit_required\","
                 "\"decoded_frames\":0,\"software_fallback\":false,\"hardware_validated\":false}\n";
#endif
    return 3;
}
}
int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::strcmp(argv[1], "capabilities") == 0) return capabilities();
        if (argc == 3 && std::strcmp(argv[1], "inspect") == 0) return inspect(argv[2]);
        if (argc == 3 && std::strcmp(argv[1], "prepare") == 0) return inspect(argv[2], true);
        uint32_t width = 0, height = 0, depth = 0;
        if (argc == 7 && std::strcmp(argv[1], "compare") == 0 && number(argv[3], width) && number(argv[4], height))
            return compare(argv[2], width, height, argv[5], argv[6]);
        if (argc == 6 && std::strcmp(argv[1], "require-hardware") == 0 && number(argv[3], depth) &&
            number(argv[4], width) && number(argv[5], height)) return requireHardware(argv[2], depth, width, height);
        std::cerr << "Usage:\n  intelmedia-bench capabilities\n  intelmedia-bench inspect input.ivf\n"
                     "  intelmedia-bench prepare input.ivf (VP9 compressed header or AV1 video syntax; no decoding)\n"
                     "  intelmedia-bench compare nv12|p010 width height reference.raw candidate.raw\n"
                     "  intelmedia-bench require-hardware vp9|av1 8|10 width height\n";
        return 2;
    } catch (const std::bad_alloc&) { return failure("allocation_failed"); }
      catch (const std::exception&) { return failure("validation_io_error"); }
}
