// SPDX-License-Identifier: BSD-3-Clause
// Actual HAL entry -> bounded full frame -> AV1 state -> resource-plan -> commit.
// Two packets are independent libaom output, traced by FFmpeg and decoded by
// libdav1d in AV1-VIDEO.md. No decoder or pixel reference is modeled here.
#include <IntelMediaHAL/Service.hpp>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

using imb::hal::Service;
template<class Input, class Output>
Output call(Service& service, uint32_t selector, Input input) {
    input.header = {IMB_ABI_VERSION, static_cast<uint32_t>(sizeof(Input)), 55};
    Output output{};
    size_t bytes = sizeof(output);
    assert(service.dispatch(selector, &input, sizeof(input), &output, &bytes));
    assert(bytes == sizeof(output) && output.reply.header.request_id == 55);
    return output;
}
std::vector<uint8_t> unhex(const char* text) {
    std::vector<uint8_t> bytes;
    const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    while (*text) { bytes.push_back(static_cast<uint8_t>(digit(text[0]) * 16 + digit(text[1]))); text += 2; }
    return bytes;
}
IMBFrameRequest transfer(Service& service, const IMBOpenResponse& session, const std::vector<uint8_t>& packet) {
    IMBBeginFrameRequest begin{};
    begin.session = session.session; begin.epoch = session.epoch;
    begin.frame_bytes = static_cast<uint32_t>(packet.size());
    const auto started = call<IMBBeginFrameRequest, IMBFrameResponse>(service, IMB_SELECTOR_BEGIN_FRAME, begin);
    assert(started.reply.status == IMB_STATUS_OK);
    IMBFrameChunkRequest chunk{};
    chunk.session = session.session; chunk.epoch = session.epoch;
    chunk.transaction = started.transaction;
    for (size_t offset = 0; offset < packet.size();) {
        chunk.offset = static_cast<uint32_t>(offset);
        chunk.byte_count = static_cast<uint32_t>(packet.size() - offset > 7 ? 7 : packet.size() - offset);
        std::memcpy(chunk.bytes, packet.data() + offset, chunk.byte_count);
        const auto result = call<IMBFrameChunkRequest, IMBFrameResponse>(service, IMB_SELECTOR_APPEND_FRAME, chunk);
        assert(result.reply.status == IMB_STATUS_OK);
        offset += chunk.byte_count;
    }
    return {{}, session.session, session.epoch, started.transaction};
}
int main() {
    const auto key = unhex("12000a0a00000002afff9b5f3008320e10009000000200000000ebc71150");
    const auto inter = unhex("1200321230038080000046a880000240000080009c50");
    Service service(909), stranger(910);
    IMBOpenRequest open{};
    open.codec = IMB_CODEC_AV1; open.profile = 0; open.bit_depth = 8;
    open.width = 64; open.height = 64; open.mode = IMB_MODE_PREPARE_ONLY;
    auto session = call<IMBOpenRequest, IMBOpenResponse>(service, IMB_SELECTOR_OPEN_SESSION, open);
    assert(session.reply.status == IMB_STATUS_OK);
    auto tx = transfer(service, session, key);
    assert((call<IMBFrameRequest, IMBAv1PreparedResponse>(stranger, IMB_SELECTOR_PREPARE_AV1, tx).reply.status == IMB_STATUS_SESSION_NOT_FOUND));
    assert((call<IMBFrameRequest, IMBVp9PreparedResponse>(service, IMB_SELECTOR_PREPARE_VP9, tx).reply.status == IMB_STATUS_WRONG_STATE));
    auto picture = call<IMBFrameRequest, IMBAv1PreparedResponse>(service, IMB_SELECTOR_PREPARE_AV1, tx);
    assert(picture.reply.status == IMB_STATUS_OK && picture.width == 64 && picture.height == 64);
    assert(picture.frame_type == 0 && picture.refresh_frame_flags == 255 && picture.tile_count == 1);
    assert(picture.cdf_source == 0 && (picture.flags & 5u) == 5u);
    const auto resources = call<IMBFrameRequest, IMBResourcePlanResponse>(service, IMB_SELECTOR_RESOURCE_PLAN, tx);
    assert(resources.reply.status == IMB_STATUS_OK && resources.codec == IMB_CODEC_AV1);
    assert(resources.scratch_bytes[8] == 128 && resources.scratch_bytes[6] == 256);
    assert(resources.selected_scratch_total == 384);
    assert((call<IMBFrameRequest, IMBFrameResponse>(service, IMB_SELECTOR_COMMIT_SYNTAX, tx).reply.status == IMB_STATUS_OK));
    tx = transfer(service, session, inter);
    picture = call<IMBFrameRequest, IMBAv1PreparedResponse>(service, IMB_SELECTOR_PREPARE_AV1, tx);
    assert(picture.reply.status == IMB_STATUS_OK && picture.frame_type == 1 && picture.order_hint == 1);
    assert((call<IMBFrameRequest, IMBFrameResponse>(service, IMB_SELECTOR_CANCEL_FRAME, tx).reply.status == IMB_STATUS_OK));
    tx = transfer(service, session, inter); // cancelled candidate did not change references
    picture = call<IMBFrameRequest, IMBAv1PreparedResponse>(service, IMB_SELECTOR_PREPARE_AV1, tx);
    assert(picture.reply.status == IMB_STATUS_OK);
    assert((call<IMBFrameRequest, IMBFrameResponse>(service, IMB_SELECTOR_COMMIT_SYNTAX, tx).reply.status == IMB_STATUS_OK));
    tx.transaction = 0;
    assert((call<IMBFrameRequest, IMBFrameResponse>(service, IMB_SELECTOR_END_STREAM, tx).reply.status == IMB_STATUS_OK));
    IMBSessionRequest flush{{}, session.session};
    const auto reset = call<IMBSessionRequest, IMBSessionResponse>(service, IMB_SELECTOR_FLUSH, flush);
    assert(reset.reply.status == IMB_STATUS_OK && reset.epoch != session.epoch);
    session.epoch = reset.epoch;
    tx = transfer(service, session, inter);
    assert((call<IMBFrameRequest, IMBAv1PreparedResponse>(service, IMB_SELECTOR_PREPARE_AV1, tx).reply.status != IMB_STATUS_OK));
    tx = transfer(service, session, key); // malformed/unsupported input released reservation
    assert((call<IMBFrameRequest, IMBAv1PreparedResponse>(service, IMB_SELECTOR_PREPARE_AV1, tx).reply.status == IMB_STATUS_OK));
    service.reset();
    const auto query = call<IMBQueryRequest, IMBQueryResponse>(service, IMB_SELECTOR_QUERY, {});
    assert(query.hardware_codec_mask == 0 && query.decoded_frames == 0);
    std::puts("HAL AV1 video transport, transaction, source-based resource planning and lifecycle passed; no pixels or GPU execution.");
}
