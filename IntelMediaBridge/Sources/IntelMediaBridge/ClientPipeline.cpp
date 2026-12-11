// SPDX-License-Identifier: BSD-3-Clause
// Signed client: real DriverKit preparation followed, only when explicitly
// requested, by a separately identified public NativeVideoToolbox backend.
#include "ClientPipeline.hpp"
#include <IntelMediaHAL/DarwinClient.hpp>
#include <IntelMediaHAL/NativeVp9Decoder.hpp>
#include <IntelMediaHAL/Service.hpp>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <new>
#include <fcntl.h>
#include <unistd.h>

namespace {
bool number(const char* text, uint32_t& value) {
    const char* end = text + std::strlen(text);
    const auto parsed = std::from_chars(text, end, value);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}
template<class Input, class Output>
uint32_t call(imb::hal::DarwinClient& client, uint32_t selector,
              Input& input, Output& output, uint64_t& requestID) {
    input.header = {IMB_ABI_VERSION, static_cast<uint32_t>(sizeof(Input)), requestID++};
    size_t size = sizeof(output);
    const auto transport = client.call(selector, &input, sizeof(input), &output, size);
    if (transport) {
        std::printf("{\"status\":\"driver_transport_failure\",\"transport_status\":%d,"
                    "\"hardware_execution_proven\":false}\n", static_cast<int>(transport));
        return UINT32_MAX;
    }
    return output.reply.status;
}
int failed(uint32_t status) {
    if (status == UINT32_MAX) return 5;
    std::printf("{\"status\":\"%s\",\"stage\":\"dext_picture_preparation\","
                "\"hardware_execution_proven\":false}\n", imb::hal::statusName(status));
    return status == IMB_STATUS_BACKEND_UNAVAILABLE ? 3 : 4;
}
class Session final {
public:
    imb::hal::DarwinClient client;
    uint64_t id{}, epoch{}, requestID{1};
    ~Session() {
        if (!id || !client.connected()) return;
        IMBSessionRequest request{}; request.session = id;
        IMBSessionResponse response{};
        (void)call(client, IMB_SELECTOR_CLOSE_SESSION, request, response, requestID);
    }
    uint32_t finish(uint32_t selector, uint64_t transaction) {
        IMBFrameRequest request{};
        request.session = id; request.epoch = epoch; request.transaction = transaction;
        IMBFrameResponse response{};
        return call(client, selector, request, response, requestID);
    }
};
bool packetFile(const char* path, std::unique_ptr<uint8_t[]>& bytes, uint32_t& size) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) return false;
    const auto length = input.tellg();
    if (length <= 0 || length > IMB_MAX_FRAME_BYTES) return false;
    size = static_cast<uint32_t>(length);
    bytes.reset(new (std::nothrow) uint8_t[size]);
    if (!bytes) return false;
    input.seekg(0);
    input.read(reinterpret_cast<char*>(bytes.get()), size);
    return input.gcount() == size && input.peek() == std::char_traits<char>::eof() && !input.bad();
}
template<class Output>
uint32_t prepare(Session& session, const uint8_t* bytes, uint32_t count,
                 uint32_t selector, Output& output) {
    IMBBeginFrameRequest begin{};
    begin.session = session.id; begin.epoch = session.epoch; begin.frame_bytes = count;
    IMBFrameResponse opened{};
    auto status = call(session.client, IMB_SELECTOR_BEGIN_FRAME, begin, opened, session.requestID);
    if (status != IMB_STATUS_OK) return status;
    if (!opened.transaction || opened.epoch != session.epoch || opened.accepted_bytes || opened.reserved)
        return IMB_STATUS_WRONG_STATE;
    for (uint32_t offset = 0; offset < count;) {
        IMBFrameChunkRequest chunk{};
        chunk.session = session.id; chunk.epoch = session.epoch;
        chunk.transaction = opened.transaction; chunk.offset = offset;
        chunk.byte_count = count - offset < IMB_INLINE_BYTES ? count - offset : IMB_INLINE_BYTES;
        std::memcpy(chunk.bytes, bytes + offset, chunk.byte_count);
        IMBFrameResponse copied{};
        status = call(session.client, IMB_SELECTOR_APPEND_FRAME, chunk, copied, session.requestID);
        if (status != IMB_STATUS_OK) return status; // Session teardown releases unfinished transfer.
        offset += chunk.byte_count;
        if (copied.transaction != opened.transaction || copied.epoch != session.epoch ||
            copied.accepted_bytes != offset || copied.reserved)
            return IMB_STATUS_WRONG_STATE;
    }
    IMBFrameRequest request{};
    request.session = session.id; request.epoch = session.epoch;
    request.transaction = opened.transaction;
    status = call(session.client, selector, request, output, session.requestID);
    if (status == IMB_STATUS_OK && (output.transaction != opened.transaction || output.epoch != session.epoch))
        return IMB_STATUS_WRONG_STATE;
    return status;
}
bool exportFrame(const char* path, const imb::hal::NativeVp9Frame& frame, uint32_t& crc) {
    imb::surface::ReadLock lock;
    if (lock.lock(frame.pixels()) != imb::surface::Error::None ||
        lock.checksum(crc) != imb::surface::Error::None) return false;
    // Never overwrite an existing reference, candidate or unrelated user file.
    const int descriptor = ::open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (descriptor < 0) return false;
    bool success = true;
    const auto& layout = frame.pixels().layout();
    for (size_t plane = 0; plane < 2 && success; ++plane) {
        const auto& view = lock.planes()[plane];
        for (uint32_t row = 0; row < view.height && success; ++row) {
            const auto* data = view.data + row * view.bytesPerRow;
            const size_t active = static_cast<size_t>(layout.planes[plane].rowBytes);
            size_t written = 0;
            while (written < active) {
                const auto count = ::write(descriptor, data + written, active - written);
                if (count <= 0) { success = false; break; }
                written += static_cast<size_t>(count);
            }
        }
    }
    if (::close(descriptor) != 0) success = false;
    // Keep an incomplete new file on write failure. Unlinking by its pathname
    // could remove another actor's replacement in a concurrently edited directory.
    return success;
}
int nativeFailure(const imb::hal::NativeVp9Result& result) {
    std::printf("{\"status\":\"%s\",\"os_status\":%d,\"syntax_status\":\"%s\","
                "\"backend\":\"NativeVideoToolbox\",\"ihd_submission\":false,"
                "\"software_fallback\":false,\"hardware_execution_proven\":false}\n",
                imb::hal::nativeVp9ErrorName(result.error), static_cast<int>(result.osStatus),
                imb::core::resultName(result.syntax));
    return 3;
}
}

int runMediaPipeline(int argc, const char* argv[]) {
    const bool decode = std::strcmp(argv[1], "decode-vp9") == 0;
    const bool av1 = std::strcmp(argv[1], "prepare-av1") == 0;
    uint32_t depth = 8, width = 0, height = 0;
    if ((decode && (argc != 6 || !number(argv[2], width) || !number(argv[3], height))) ||
        (!decode && (argc < 6 || !number(argv[2], depth) || !number(argv[3], width) || !number(argv[4], height))) ||
        (depth != 8 && depth != 10) || !width || !height || width > 3840 || height > 2160) {
        std::fputs("prepare-av1 <8|10> <max-width> <max-height> <frame.obu>...\n"
                   "prepare-vp9 <8|10> <max-width> <max-height> <frame.vp9>...\n"
                   "decode-vp9 <width> <height> <visible-key-frame.vp9> <new-output.nv12>\n", stderr);
        return 2;
    }
    Session session;
    const auto connected = session.client.connect();
    if (connected) {
        std::printf("{\"status\":\"dext_connection_failed\",\"transport_status\":%d,"
                    "\"software_fallback\":false,\"hardware_execution_proven\":false}\n", static_cast<int>(connected));
        return 5;
    }
    IMBOpenRequest open{};
    open.codec = av1 ? IMB_CODEC_AV1 : IMB_CODEC_VP9;
    open.profile = !av1 && depth == 10 ? 2u : 0u;
    open.bit_depth = depth; open.width = width; open.height = height; open.mode = IMB_MODE_PREPARE_ONLY;
    IMBOpenResponse opened{};
    auto status = call(session.client, IMB_SELECTOR_OPEN_SESSION, open, opened, session.requestID);
    if (status != IMB_STATUS_OK) return failed(status);
    session.id = opened.session; session.epoch = opened.epoch;
    const int first = decode ? 4 : 5, last = decode ? 5 : argc;
    for (int index = first; index < last; ++index) {
        std::unique_ptr<uint8_t[]> packet;
        uint32_t bytes = 0;
        if (!packetFile(argv[index], packet, bytes)) {
            std::fputs("Expected one complete VP9 frame or AV1 low-overhead frame packet of 1–33554432 bytes.\n", stderr);
            return 2;
        }
        if (av1) {
            IMBAv1PreparedResponse picture{};
            status = prepare(session, packet.get(), bytes, IMB_SELECTOR_PREPARE_AV1, picture);
            if (status != IMB_STATUS_OK) return failed(status);
            IMBFrameRequest request{};
            request.session = session.id; request.epoch = session.epoch; request.transaction = picture.transaction;
            IMBResourcePlanResponse resources{};
            status = call(session.client, IMB_SELECTOR_RESOURCE_PLAN, request, resources, session.requestID);
            if (status != IMB_STATUS_OK) return failed(status);
            if (resources.transaction != picture.transaction || resources.epoch != session.epoch ||
                resources.syntax_serial != picture.syntax_serial || resources.codec != IMB_CODEC_AV1)
                return failed(IMB_STATUS_WRONG_STATE);
            status = session.finish(IMB_SELECTOR_COMMIT_SYNTAX, picture.transaction);
            if (status != IMB_STATUS_OK) return failed(status);
            std::printf("{\"status\":\"prepared_syntax\",\"codec\":\"av1\",\"transaction\":%llu,"
                "\"width\":%u,\"height\":%u,\"tiles\":%u,\"frame_type\":%u,\"order_hint\":%u,"
                "\"cdf_source\":%u,\"entropy_state_available\":false,\"selected_scratch_bytes\":%llu,"
                "\"gpu_resources_allocated\":false,\"decoded_frames\":0,\"hardware_execution_proven\":false}\n",
                static_cast<unsigned long long>(picture.transaction), picture.width, picture.height,
                picture.tile_count, picture.frame_type, picture.order_hint, picture.cdf_source,
                static_cast<unsigned long long>(resources.selected_scratch_total));
            continue;
        }
        IMBVp9PreparedResponse picture{};
        status = prepare(session, packet.get(), bytes, IMB_SELECTOR_PREPARE_VP9, picture);
        if (status != IMB_STATUS_OK) return failed(status);
        if (decode) {
            if (!(picture.flags & IMB_PICTURE_KEY_FRAME) || !(picture.flags & IMB_PICTURE_SHOW_FRAME))
                return failed(IMB_STATUS_UNSUPPORTED_FEATURE);
            if (picture.width != width || picture.height != height)
                return failed(IMB_STATUS_INVALID_ARGUMENT);
            imb::hal::NativeVp9Decoder decoder;
            auto result = decoder.open(picture.width, picture.height,
                (picture.flags & IMB_PICTURE_FULL_RANGE) != 0, static_cast<uint8_t>(picture.color_space));
            if (!result) return nativeFailure(result);
            imb::hal::NativeVp9Frame frame;
            result = decoder.decode({packet.get(), bytes}, 1, 0, 1, frame);
            if (!result) return nativeFailure(result);
            result = decoder.endOfStream();
            if (!result) return nativeFailure(result);
            status = session.finish(IMB_SELECTOR_COMMIT_SYNTAX, picture.transaction);
            if (status != IMB_STATUS_OK) return failed(status);
            uint32_t crc = 0;
            if (!exportFrame(argv[5], frame, crc)) {
                std::fputs("Completed output could not be exported; destination must not exist. A newly created partial output may remain on write failure.\n", stderr);
                return 4;
            }
            const auto& done = frame.completion();
            const auto target = decoder.device();
            std::printf("{\"status\":\"native_frame_completed\",\"backend\":\"NativeVideoToolbox\","
                "\"dext_transaction\":%llu,\"operation_id\":%llu,\"frame_id\":%llu,\"gpu_registry_id\":%llu,"
                "\"pci_registry_id\":%llu,\"registry_device_id\":%u,\"whateverxe_reported_identity\":%u,"
                "\"identity_source\":\"%s\",\"hardware_identity_attested\":false,"
                "\"width\":%u,\"height\":%u,\"callback_status\":%d,\"callback_flags\":%u,\"crc32c\":%u,"
                "\"hardware_selected\":%s,\"software_fallback\":false,\"ihd_submission\":false,"
                "\"physical_engine_observed\":false,\"independent_output_compared\":false,"
                "\"hardware_execution_proven\":false}\n",
                static_cast<unsigned long long>(picture.transaction), static_cast<unsigned long long>(done.operationID),
                static_cast<unsigned long long>(done.frameID), static_cast<unsigned long long>(done.gpuRegistryID),
                static_cast<unsigned long long>(target.pciRegistryID), target.registryDeviceID, target.whateverXeIdentity,
                target.whateverXeIdentity ? "WhateverXe.N97PhysicalIdentity" : "IORegistry.device-id",
                picture.width, picture.height, static_cast<int>(done.callbackStatus), done.callbackFlags, crc,
                done.hardwareSelected ? "true" : "false");
        } else {
            status = session.finish(IMB_SELECTOR_COMMIT_SYNTAX, picture.transaction);
            if (status != IMB_STATUS_OK) return failed(status);
            std::printf("{\"status\":\"prepared_syntax\",\"transaction\":%llu,\"width\":%u,\"height\":%u,"
                "\"tiles\":%u,\"packet_bytes\":%u,\"decoded_frames\":0,\"hardware_execution_proven\":false}\n",
                static_cast<unsigned long long>(picture.transaction), picture.width, picture.height, picture.tile_count, bytes);
        }
    }
    status = session.finish(IMB_SELECTOR_END_STREAM, 0);
    return status == IMB_STATUS_OK ? 0 : failed(status);
}
