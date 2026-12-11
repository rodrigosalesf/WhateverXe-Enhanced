// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaHAL/DarwinClient.hpp>
#include <IntelMediaHAL/Service.hpp>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <string_view>
#include "ClientPipeline.hpp"

namespace {
template <class T> T request(uint64_t id) {
    T value{};
    value.header = {IMB_ABI_VERSION, static_cast<uint32_t>(sizeof(T)), id};
    return value;
}

template <class Input, class Output>
int32_t call(imb::hal::DarwinClient& client, uint32_t selector,
             const Input& input, Output& output) {
    size_t size = sizeof(output);
    return client.call(selector, &input, sizeof(input), &output, size);
}

bool number(const char* text, uint32_t& value) {
    const char* end = text + std::strlen(text);
    const auto result = std::from_chars(text, end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

uint32_t codec(const char* text) {
    if (std::strcmp(text, "vp9") == 0) return IMB_CODEC_VP9;
    if (std::strcmp(text, "av1") == 0) return IMB_CODEC_AV1;
    return 0;
}

int transportFailure(const char* operation, int32_t status) {
    std::printf("{\"operation\":\"%s\",\"transport_status\":%d,"
        "\"backend\":\"unavailable_or_unreachable\",\"hardware_decode_observed\":false}\n",
        operation, static_cast<int>(status));
    return 5;
}

int statusExit(uint32_t status) {
    if (status == IMB_STATUS_OK) return 0;
    if (status == IMB_STATUS_BACKEND_UNAVAILABLE) return 3;
    return 4;
}

class SessionScope final {
public:
    SessionScope(imb::hal::DarwinClient& client, uint64_t session)
        : client_(client), session_(session) {}
    ~SessionScope() {
        if (session_ != 0 && client_.connected()) {
            auto close = request<IMBSessionRequest>(100);
            close.session = session_;
            IMBSessionResponse response{};
            (void)call(client_, IMB_SELECTOR_CLOSE_SESSION, close, response);
        }
    }
    SessionScope(const SessionScope&) = delete;
    SessionScope& operator=(const SessionScope&) = delete;
private:
    imb::hal::DarwinClient& client_;
    uint64_t session_;
};

void usage() {
    std::fputs(
        "intelmediabridgectl kpi-status\n"
        "intelmediabridgectl prepare-av1 <8|10> <max-width> <max-height> <frame.obu>...\n"
        "intelmediabridgectl probe [--require-hardware]\n"
        "intelmediabridgectl hardware-open <vp9|av1> <8|10> <width> <height>\n"
        "intelmediabridgectl inspect <vp9|av1> <8|10> <width> <height> <packet-file>\n"
        "intelmediabridgectl vp9-probabilities <key|inter> <output-file>\n"
        "intelmediabridgectl prepare-vp9 <8|10> <max-width> <max-height> <frame.vp9>...\n"
        "intelmediabridgectl decode-vp9 <width> <height> <visible-key-frame.vp9> <new-output.nv12>\n"
        "Exit: 0 completed query/inspection, 2 usage, 3 no GPU backend, 4 ABI error, 5 transport error.\n"
        "Inspection is CPU header parsing; it never produces decoded frames.\n", stderr);
}
}

int main(int argc, const char* argv[]) {
    if (argc < 2) { usage(); return 2; }
    const std::string_view operation(argv[1]);
    if (operation == "prepare-vp9" || operation == "prepare-av1" || operation == "decode-vp9") return runMediaPipeline(argc, argv);
    if (operation != "probe" && operation != "hardware-open" &&
        operation != "inspect" && operation != "vp9-probabilities" && operation != "kpi-status") {
        usage(); return 2;
    }
    const bool requireHardware = argc == 3 && std::strcmp(argv[2], "--require-hardware") == 0;
    if ((operation == "probe" && argc != 2 && !requireHardware) ||
        (operation == "hardware-open" && argc != 6) ||
        (operation == "inspect" && argc != 7) ||
        (operation == "vp9-probabilities" && argc != 4) ||
        (operation == "kpi-status" && argc != 2)) {
        usage(); return 2;
    }

    IMBOpenRequest open = request<IMBOpenRequest>(2);
    if (operation == "hardware-open" || operation == "inspect") {
        open.codec = codec(argv[2]);
        if (!open.codec || !number(argv[3], open.bit_depth) ||
            !number(argv[4], open.width) || !number(argv[5], open.height) ||
            (open.bit_depth != 8 && open.bit_depth != 10)) {
            usage(); return 2;
        }
        open.profile = open.codec == IMB_CODEC_VP9 && open.bit_depth == 10 ? 2 : 0;
        open.mode = operation == "hardware-open" ? IMB_MODE_HARDWARE_REQUIRED : IMB_MODE_INSPECT_ONLY;
    }
    if (operation == "vp9-probabilities" && std::strcmp(argv[2], "key") != 0 &&
        std::strcmp(argv[2], "inter") != 0) { usage(); return 2; }

    imb::hal::DarwinClient client;
    const int32_t opened = client.connect();
    if (opened != 0) return transportFailure("connect", opened);

    if (operation == "kpi-status") {
        const auto input = request<IMBQueryRequest>(1);
        IMBKpiStatusResponse output{};
        const auto status = call(client, IMB_SELECTOR_KPI_STATUS, input, output);
        if (status) return transportFailure("kpi-status", status);
        std::printf("{\"status\":\"%s\",\"contract_version\":%u,\"execution_domain\":%u,"
            "\"available_owner_capabilities\":%u,\"missing_owner_capabilities\":%u,"
            "\"frame_memory_kind\":%u,\"owner_error\":%u,\"ihd_execution\":false}\n",
            imb::hal::statusName(output.reply.status), output.contract_version, output.execution_domain,
            output.available_owner_capabilities, output.missing_owner_capabilities, output.frame_memory_kind, output.owner_error);
        return statusExit(output.reply.status);
    }
    if (operation == "probe") {
        const auto input = request<IMBQueryRequest>(1);
        IMBQueryResponse output{};
        const int32_t status = call(client, IMB_SELECTOR_QUERY, input, output);
        if (status != 0) return transportFailure("query", status);
        std::printf("{\"operation\":\"query\",\"abi_version\":%u,\"status\":\"%s\","
            "\"backend_state\":%u,\"blocker\":%u,\"hardware_codec_mask\":%u,"
            "\"inspection_codec_mask\":%u,\"target_vendor_id\":%u,\"target_device_id\":%u,"
            "\"identity_source\":\"configured_target\",\"decoded_frames\":%llu,"
            "\"hardware_decode_observed\":false}\n",
            output.reply.header.abi_version, imb::hal::statusName(output.reply.status),
            output.backend_state, output.blocker, output.hardware_codec_mask,
            output.inspection_codec_mask, output.target_vendor_id, output.target_device_id,
            static_cast<unsigned long long>(output.decoded_frames));
        if (output.reply.status != IMB_STATUS_OK) return statusExit(output.reply.status);
        if (requireHardware && output.backend_state != IMB_BACKEND_PHYSICALLY_QUALIFIED) return 3;
        return 0;
    }

    if (operation == "vp9-probabilities") {
        auto input = request<IMBProbabilityRequest>(3);
        input.key_frame = std::strcmp(argv[2], "key") == 0 ? 1u : 0u;
        // Unspecified VP9 segmentation probabilities use the codec's 255
        // sentinel; they are explicit input because iHD preserves this range.
        std::memset(input.segmentation_probabilities, 255, sizeof(input.segmentation_probabilities));
        IMBProbabilityResponse output{};
        const int32_t status = call(client, IMB_SELECTOR_VP9_PROBABILITIES, input, output);
        if (status != 0) return transportFailure("vp9-probabilities", status);
        if (output.reply.status != IMB_STATUS_OK) {
            std::printf("{\"operation\":\"vp9-probabilities\",\"status\":\"%s\"}\n",
                        imb::hal::statusName(output.reply.status));
            return statusExit(output.reply.status);
        }
        std::ofstream file(argv[3], std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(output.bytes), sizeof(output.bytes));
        file.close();
        if (!file) { std::fputs("Unable to write complete probability context.\n", stderr); return 4; }
        std::printf("{\"operation\":\"vp9-probabilities\",\"status\":\"ok\","
            "\"bytes\":%u,\"key_frame\":%s,\"hardware_decode_observed\":false}\n",
            IMB_PROBABILITY_BYTES, input.key_frame ? "true" : "false");
        return 0;
    }

    IMBPacketRequest packet = request<IMBPacketRequest>(4);
    if (operation == "inspect") {
        std::ifstream file(argv[6], std::ios::binary);
        if (!file) { std::fputs("Unable to read packet file.\n", stderr); return 2; }
        file.read(reinterpret_cast<char*>(packet.bytes), sizeof(packet.bytes));
        const auto read = file.gcount();
        if (read <= 0 || file.bad() || file.peek() != std::char_traits<char>::eof()) {
            std::fputs("Inspection accepts one packet/header of 1–2048 bytes. No truncation is performed.\n", stderr);
            return 2;
        }
        packet.byte_count = static_cast<uint32_t>(read);
    }
    IMBOpenResponse session{};
    const int32_t status = call(client, IMB_SELECTOR_OPEN_SESSION, open, session);
    if (status != 0) return transportFailure("open-session", status);
    SessionScope scope(client, session.session);
    if (operation == "hardware-open" || session.reply.status != IMB_STATUS_OK) {
        std::printf("{\"operation\":\"open-session\",\"mode\":\"%s\",\"status\":\"%s\","
            "\"session\":%llu,\"hardware_decode_observed\":false}\n",
            operation == "hardware-open" ? "hardware-required" : "inspect-only",
            imb::hal::statusName(session.reply.status), static_cast<unsigned long long>(session.session));
        return statusExit(session.reply.status);
    }
    packet.session = session.session;
    packet.epoch = session.epoch;
    IMBInspectResponse output{};
    const int32_t inspected = call(client, IMB_SELECTOR_INSPECT, packet, output);
    if (inspected != 0) return transportFailure("inspect", inspected);
    std::printf("{\"operation\":\"inspect\",\"execution\":\"cpu_header_inspection\",\"status\":\"%s\","
        "\"codec\":%u,\"profile\":%u,\"bit_depth\":%u,\"width\":%u,\"height\":%u,"
        "\"units\":%u,\"hardware_decode_observed\":false}\n",
        imb::hal::statusName(output.reply.status), output.codec, output.profile,
        output.bit_depth, output.width, output.height, output.units);
    return statusExit(output.reply.status);
}
