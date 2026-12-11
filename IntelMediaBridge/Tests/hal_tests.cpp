// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaHAL/Service.hpp>
#include <IntelMediaCore/Vp9Probability.hpp>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); std::abort(); } } while (0)
using imb::hal::Service;
template<class Request, class Response>
Response call(Service& service, uint32_t selector, Request request) {
    request.header = {IMB_ABI_VERSION, static_cast<uint32_t>(sizeof(Request)), 42};
    Response response{};
    size_t bytes = sizeof(response);
    CHECK(service.dispatch(selector, &request, sizeof(request), &response, &bytes));
    CHECK(bytes == sizeof(response));
    CHECK(response.reply.header.request_id == 42);
    CHECK(response.reply.header.abi_version == IMB_ABI_VERSION);
    CHECK(response.reply.header.struct_size == bytes);
    CHECK(response.reply.reserved == 0);
    return response;
}
IMBOpenRequest config(uint32_t mode = IMB_MODE_INSPECT_ONLY) {
    IMBOpenRequest request{};
    request.codec = IMB_CODEC_VP9; request.profile = 0; request.bit_depth = 8;
    request.width = 1920; request.height = 1080; request.mode = mode;
    return request;
}
int main() {
    Service client_a(31), client_b(32);
    const auto query = call<IMBQueryRequest, IMBQueryResponse>(client_a, IMB_SELECTOR_QUERY, {});
    CHECK(query.backend_state == IMB_BACKEND_UNAVAILABLE);
    CHECK(query.blocker == IMB_BLOCKER_NO_COOPERATIVE_GPU_OWNER);
    CHECK(query.hardware_codec_mask == 0 && query.decoded_frames == 0);
    // Negative control reaches the same production entrypoint as a real client.
    const auto denied = call<IMBOpenRequest, IMBOpenResponse>(client_a,
        IMB_SELECTOR_OPEN_SESSION, config(IMB_MODE_HARDWARE_REQUIRED));
    CHECK(denied.reply.status == IMB_STATUS_BACKEND_UNAVAILABLE && denied.session == 0);
    auto unsupported = config(); unsupported.codec = IMB_CODEC_VP8;
    CHECK((call<IMBOpenRequest, IMBOpenResponse>(client_a, IMB_SELECTOR_OPEN_SESSION, unsupported).reply.status == IMB_STATUS_UNSUPPORTED_CODEC));
    auto p010 = config(); p010.profile = 2; p010.bit_depth = 10; p010.width = 3840; p010.height = 2160;
    auto opened = call<IMBOpenRequest, IMBOpenResponse>(client_a, IMB_SELECTOR_OPEN_SESSION, p010);
    CHECK(opened.reply.status == IMB_STATUS_OK && opened.session && opened.epoch == 1);
    IMBSessionRequest session{}; session.session = opened.session;
    auto other = call<IMBOpenRequest, IMBOpenResponse>(client_b, IMB_SELECTOR_OPEN_SESSION, p010);
    CHECK(other.session != opened.session);
    CHECK((call<IMBSessionRequest, IMBSessionResponse>(client_b, IMB_SELECTOR_CLOSE_SESSION, session).reply.status == IMB_STATUS_SESSION_NOT_FOUND));
    IMBPacketRequest packet{}; packet.session = opened.session; packet.epoch = opened.epoch;
    packet.byte_count = 1; packet.bytes[0] = 0;
    CHECK((call<IMBPacketRequest, IMBSessionResponse>(client_a, IMB_SELECTOR_DECODE, packet).reply.status == IMB_STATUS_BACKEND_UNAVAILABLE));
    const auto flushed = call<IMBSessionRequest, IMBSessionResponse>(client_a, IMB_SELECTOR_FLUSH, session);
    CHECK(flushed.reply.status == IMB_STATUS_OK && flushed.epoch == 2);
    CHECK((call<IMBPacketRequest, IMBInspectResponse>(client_a, IMB_SELECTOR_INSPECT, packet).reply.status == IMB_STATUS_WRONG_STATE));
    packet.epoch = flushed.epoch; packet.byte_count = IMB_INLINE_BYTES + 1;
    CHECK((call<IMBPacketRequest, IMBInspectResponse>(client_a, IMB_SELECTOR_INSPECT, packet).reply.status == IMB_STATUS_INVALID_ARGUMENT));
    CHECK((call<IMBSessionRequest, IMBSessionResponse>(client_a, IMB_SELECTOR_CLOSE_SESSION, session).reply.status == IMB_STATUS_OK));
    CHECK((call<IMBSessionRequest, IMBSessionResponse>(client_a, IMB_SELECTOR_CLOSE_SESSION, session).reply.status == IMB_STATUS_SESSION_NOT_FOUND));
    auto replacement = call<IMBOpenRequest, IMBOpenResponse>(client_a, IMB_SELECTOR_OPEN_SESSION, p010);
    CHECK(replacement.session != opened.session);
    client_a.reset();
    CHECK((call<IMBSessionRequest, IMBSessionResponse>(client_a, IMB_SELECTOR_CLOSE_SESSION, session).reply.status == IMB_STATUS_SESSION_NOT_FOUND));
    for (unsigned i = 0; i < IMB_MAX_SESSIONS; ++i)
        CHECK((call<IMBOpenRequest, IMBOpenResponse>(client_a, IMB_SELECTOR_OPEN_SESSION, config()).reply.status == IMB_STATUS_OK));
    CHECK((call<IMBOpenRequest, IMBOpenResponse>(client_a, IMB_SELECTOR_OPEN_SESSION, config()).reply.status == IMB_STATUS_RESOURCE_LIMIT));
    // ABI failures must be explicit, initialized, and cannot consume sessions.
    IMBQueryRequest bad{{IMB_ABI_VERSION + 1, sizeof(IMBQueryRequest), 91}};
    IMBQueryResponse reply{}; size_t bytes = sizeof(reply);
    CHECK(client_b.dispatch(IMB_SELECTOR_QUERY, &bad, sizeof(bad), &reply, &bytes));
    CHECK(reply.reply.status == IMB_STATUS_UNSUPPORTED_VERSION && reply.reply.header.request_id == 91);
    CHECK(reply.decoded_frames == 0 && reply.hardware_codec_mask == 0);
    bytes = sizeof(reply) - 1;
    CHECK(!client_b.dispatch(IMB_SELECTOR_QUERY, &bad, sizeof(bad), &reply, &bytes));
    bytes = sizeof(reply);
    CHECK(!client_b.dispatch(IMB_SELECTOR_QUERY, &bad, sizeof(bad) - 1, &reply, &bytes));
    CHECK(!client_b.dispatch(UINT32_MAX, &bad, sizeof(bad), &reply, &bytes));
    // User input may be unaligned: dispatch copies records before examining them.
    std::array<uint8_t, sizeof(IMBQueryRequest) + 1> unaligned{};
    bad.header = {IMB_ABI_VERSION, sizeof(IMBQueryRequest), 92};
    std::memcpy(unaligned.data() + 1, &bad, sizeof(bad));
    CHECK(client_b.dispatch(IMB_SELECTOR_QUERY, unaligned.data() + 1, sizeof(bad), &reply, &bytes));
    CHECK(reply.reply.status == IMB_STATUS_OK);
    IMBProbabilityRequest probability{};
    for (uint8_t i = 0; i < 10; ++i) probability.segmentation_probabilities[i] = static_cast<uint8_t>(17 + i);
    auto context = call<IMBProbabilityRequest, IMBProbabilityResponse>(client_b, IMB_SELECTOR_VP9_PROBABILITIES, probability);
    CHECK(context.reply.status == IMB_STATUS_OK);
    CHECK(std::memcmp(context.bytes + imb::core::kVp9SegmentationProbabilityOffset,
                      probability.segmentation_probabilities, 10) == 0);
    probability.key_frame = 2;
    CHECK((call<IMBProbabilityRequest, IMBProbabilityResponse>(client_b, IMB_SELECTOR_VP9_PROBABILITIES, probability).reply.status == IMB_STATUS_INVALID_ARGUMENT));
    std::puts("HAL production dispatch: ABI, quotas, isolation, stale handles, flush and no-backend controls passed. No GPU execution.");
}
