// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaHAL/Service.hpp>
#include <IntelMediaCore/Bitstream.hpp>
#include <IntelMediaCore/Vp9Probability.hpp>
#include <IntelMediaCore/Vp9Decode.hpp>
#include <IntelMediaCore/Av1Decode.hpp>
#include <DarwinMediaKPI/MediaResources.hpp>
#include <new>
#include <string.h>

namespace imb::hal {
namespace {
kpi::ByteBudget processFrameBudget{IMB_PROCESS_FRAME_BUDGET};
template<class T> T readRecord(const void* bytes) noexcept {
    T record{};
    memcpy(&record, bytes, sizeof(record));
    return record;
}
template<class T> bool respond(T& response, const IMBHeader& request,
                              IMBStatus status, void* output, size_t* size) noexcept {
    response.reply.header = {IMB_ABI_VERSION, static_cast<uint32_t>(sizeof(T)), request.request_id};
    response.reply.status = static_cast<uint32_t>(status);
    memcpy(output, &response, sizeof(T));
    *size = sizeof(T);
    return true;
}
IMBStatus convert(core::Result result) noexcept {
    switch (result) {
        case core::Result::ok: return IMB_STATUS_OK;
        case core::Result::invalid_argument: return IMB_STATUS_INVALID_ARGUMENT;
        case core::Result::truncated: return IMB_STATUS_TRUNCATED;
        case core::Result::malformed: return IMB_STATUS_MALFORMED;
        case core::Result::unsupported: return IMB_STATUS_UNSUPPORTED_FEATURE;
        case core::Result::missing_reference: return IMB_STATUS_MISSING_REFERENCE;
        case core::Result::limit_exceeded: return IMB_STATUS_RESOURCE_LIMIT;
    }
    return IMB_STATUS_INVALID_ARGUMENT;
}
bool validProfile(const IMBOpenRequest& request) noexcept {
    if (request.codec == IMB_CODEC_VP9)
        return (request.profile == 0 && request.bit_depth == 8) ||
               (request.profile == 2 && request.bit_depth == 10);
    return request.codec == IMB_CODEC_AV1 && request.profile == 0 &&
           (request.bit_depth == 8 || request.bit_depth == 10);
}
}

Service::Service(uint32_t client_namespace) noexcept : namespace_(client_namespace) {}
Service::~Service() noexcept { reset(); }
void Service::reset() noexcept {
    for (auto& session : sessions_) clearSession(session);
    // Never reset next_id_: an old handle must not refer to a new session.
}
void Service::releaseFrame(Session& session) noexcept {
    if (session.prepared && session.frontend)
        (void)session.frontend->cancel(session.syntax_serial);
    if (session.prepared && session.av1_frontend)
        (void)session.av1_frontend->cancel(session.syntax_serial);
    session.frame.reset();
    memset(session.scratch_bytes, 0, sizeof(session.scratch_bytes));
    session.scratch_total = 0;
    session.prepared_width = 0;
    session.prepared_height = 0;
    memset(session.header_context, 0, sizeof(session.header_context));
    session.header_context_ready = false;
    session.context_needs_feedback = false;
    session.frame_bytes = 0;
    session.written_bytes = 0;
    session.transaction = 0;
    session.syntax_serial = 0;
    session.prepared = false;
}
void Service::clearSession(Session& session) noexcept {
    releaseFrame(session);
    delete session.frontend;
    delete session.av1_frontend;
    session = {};
}
Service::Session* Service::find(uint64_t id) noexcept {
    if (id == 0 || static_cast<uint32_t>(id >> 32) != namespace_) return nullptr;
    for (auto& session : sessions_) if (session.id == id) return &session;
    return nullptr;
}
size_t Service::inputSize(uint32_t selector) noexcept {
    switch (selector) {
        case IMB_SELECTOR_QUERY: return sizeof(IMBQueryRequest);
        case IMB_SELECTOR_OPEN_SESSION: return sizeof(IMBOpenRequest);
        case IMB_SELECTOR_CLOSE_SESSION:
        case IMB_SELECTOR_FLUSH: return sizeof(IMBSessionRequest);
        case IMB_SELECTOR_INSPECT:
        case IMB_SELECTOR_DECODE: return sizeof(IMBPacketRequest);
        case IMB_SELECTOR_VP9_PROBABILITIES: return sizeof(IMBProbabilityRequest);
        case IMB_SELECTOR_FRONTEND_CAPS:
        case IMB_SELECTOR_KPI_STATUS: return sizeof(IMBQueryRequest);
        case IMB_SELECTOR_BEGIN_FRAME: return sizeof(IMBBeginFrameRequest);
        case IMB_SELECTOR_APPEND_FRAME: return sizeof(IMBFrameChunkRequest);
        case IMB_SELECTOR_PREPARE_VP9:
        case IMB_SELECTOR_PREPARE_AV1:
        case IMB_SELECTOR_RESOURCE_PLAN:
        case IMB_SELECTOR_VP9_HEADER_CONTEXT:
        case IMB_SELECTOR_COMMIT_SYNTAX:
        case IMB_SELECTOR_CANCEL_FRAME:
        case IMB_SELECTOR_END_STREAM: return sizeof(IMBFrameRequest);
        default: return 0;
    }
}
size_t Service::outputSize(uint32_t selector) noexcept {
    switch (selector) {
        case IMB_SELECTOR_QUERY: return sizeof(IMBQueryResponse);
        case IMB_SELECTOR_OPEN_SESSION: return sizeof(IMBOpenResponse);
        case IMB_SELECTOR_CLOSE_SESSION:
        case IMB_SELECTOR_FLUSH:
        case IMB_SELECTOR_DECODE: return sizeof(IMBSessionResponse);
        case IMB_SELECTOR_INSPECT: return sizeof(IMBInspectResponse);
        case IMB_SELECTOR_VP9_PROBABILITIES: return sizeof(IMBProbabilityResponse);
        case IMB_SELECTOR_FRONTEND_CAPS: return sizeof(IMBFrontendCapsResponse);
        case IMB_SELECTOR_PREPARE_VP9: return sizeof(IMBVp9PreparedResponse);
        case IMB_SELECTOR_PREPARE_AV1: return sizeof(IMBAv1PreparedResponse);
        case IMB_SELECTOR_KPI_STATUS: return sizeof(IMBKpiStatusResponse);
        case IMB_SELECTOR_RESOURCE_PLAN: return sizeof(IMBResourcePlanResponse);
        case IMB_SELECTOR_VP9_HEADER_CONTEXT: return sizeof(IMBPreparedProbabilityResponse);
        case IMB_SELECTOR_BEGIN_FRAME:
        case IMB_SELECTOR_APPEND_FRAME:
        case IMB_SELECTOR_COMMIT_SYNTAX:
        case IMB_SELECTOR_CANCEL_FRAME:
        case IMB_SELECTOR_END_STREAM: return sizeof(IMBFrameResponse);
        default: return 0;
    }
}
bool Service::dispatch(uint32_t selector, const void* input, size_t input_size,
                       void* output, size_t* output_size) noexcept {
    const size_t expected = inputSize(selector);
    const size_t response_size = outputSize(selector);
    if (!expected || !input || !output || !output_size || input_size != expected ||
        *output_size < response_size) return false;
    const auto header = readRecord<IMBHeader>(input);
    IMBStatus common = IMB_STATUS_OK;
    if (header.abi_version != IMB_ABI_VERSION) common = IMB_STATUS_UNSUPPORTED_VERSION;
    else if (header.struct_size != expected) common = IMB_STATUS_INVALID_ARGUMENT;
    // Always return a complete, zero-initialized response, even on ABI errors.
    if (common != IMB_STATUS_OK) {
        alignas(8) uint8_t bytes[IMB_MAX_RESPONSE_BYTES]{};
        IMBReply reply{{IMB_ABI_VERSION, static_cast<uint32_t>(response_size), header.request_id},
                       static_cast<uint32_t>(common), 0};
        memcpy(bytes, &reply, sizeof(reply));
        memcpy(output, bytes, response_size);
        *output_size = response_size;
        return true;
    }
    if (selector >= IMB_SELECTOR_BEGIN_FRAME)
        return dispatchFrontend(selector, input, header, output, output_size);
    switch (selector) {
        case IMB_SELECTOR_QUERY: {
            IMBQueryResponse response{};
            const auto owner = kpi::cooperativeOwnerStatus();
            response.backend_state = owner.error == kpi::Error::None ?
                IMB_BACKEND_AVAILABLE_UNQUALIFIED : IMB_BACKEND_UNAVAILABLE;
            response.blocker = IMB_BLOCKER_NO_COOPERATIVE_GPU_OWNER;
            response.target_vendor_id = owner.vendor;
            response.target_device_id = owner.device;
            response.hardware_codec_mask = 0;
            response.inspection_codec_mask = (1u << IMB_CODEC_VP9) | (1u << IMB_CODEC_AV1);
            response.max_width = 3840;
            response.max_height = 2160;
            response.max_sessions = IMB_MAX_SESSIONS;
            response.inline_bytes = IMB_INLINE_BYTES;
            return respond(response, header, IMB_STATUS_OK, output, output_size);
        }
        case IMB_SELECTOR_OPEN_SESSION: {
            const auto request = readRecord<IMBOpenRequest>(input);
            IMBOpenResponse response{};
            IMBStatus status = IMB_STATUS_OK;
            if (request.reserved[0] || request.reserved[1] || !request.width || !request.height ||
                request.width > 3840 || request.height > 2160 ||
                (request.mode != IMB_MODE_INSPECT_ONLY && request.mode != IMB_MODE_HARDWARE_REQUIRED &&
                 request.mode != IMB_MODE_PREPARE_ONLY))
                status = IMB_STATUS_INVALID_ARGUMENT;
            else if (!validProfile(request)) status = IMB_STATUS_UNSUPPORTED_CODEC;
            else if (request.mode == IMB_MODE_HARDWARE_REQUIRED) {
                const auto owner = kpi::requireOwner(kpi::RequiredOwnerCapabilities);
                status = owner == kpi::Error::None ? IMB_STATUS_BACKEND_PARTIAL : IMB_STATUS_BACKEND_UNAVAILABLE;
            }
            else {
                Session* available = nullptr;
                for (auto& session : sessions_) if (!session.id) { available = &session; break; }
                if (!available || !namespace_ || !next_id_) status = IMB_STATUS_RESOURCE_LIMIT;
                else {
                    *available = {};
                    if (request.mode == IMB_MODE_PREPARE_ONLY && request.codec == IMB_CODEC_VP9) {
                        available->frontend = new (std::nothrow) core::Vp9Frontend;
                        if (!available->frontend)
                            return respond(response, header, IMB_STATUS_RESOURCE_LIMIT, output, output_size);
                    }
                    if (request.mode == IMB_MODE_PREPARE_ONLY && request.codec == IMB_CODEC_AV1) {
                        available->av1_frontend = new (std::nothrow) core::Av1Frontend;
                        if (!available->av1_frontend)
                            return respond(response, header, IMB_STATUS_RESOURCE_LIMIT, output, output_size);
                    }
                    available->id = (static_cast<uint64_t>(namespace_) << 32) | next_id_++;
                    available->epoch = 1;
                    available->codec = request.codec;
                    available->profile = request.profile;
                    available->bit_depth = request.bit_depth;
                    available->width = request.width;
                    available->height = request.height;
                    available->mode = request.mode;
                    response.session = available->id;
                    response.epoch = available->epoch;
                }
            }
            return respond(response, header, status, output, output_size);
        }
        case IMB_SELECTOR_CLOSE_SESSION:
        case IMB_SELECTOR_FLUSH: {
            const auto request = readRecord<IMBSessionRequest>(input);
            IMBSessionResponse response{};
            auto* session = find(request.session);
            IMBStatus status = session ? IMB_STATUS_OK : IMB_STATUS_SESSION_NOT_FOUND;
            if (session) {
                if (selector == IMB_SELECTOR_CLOSE_SESSION) clearSession(*session);
                else if (session->epoch == UINT64_MAX) {
                    clearSession(*session);
                    status = IMB_STATUS_RESOURCE_LIMIT;
                } else {
                    releaseFrame(*session);
                    if (session->frontend) status = convert(session->frontend->flush());
                    if (session->av1_frontend) status = convert(session->av1_frontend->flush());
                    if (status != IMB_STATUS_OK) {
                        clearSession(*session);
                        return respond(response, header, status, output, output_size);
                    }
                    response.epoch = ++session->epoch;
                    session->inspected = 0;
                    session->ended = false;
                }
            }
            return respond(response, header, status, output, output_size);
        }
        case IMB_SELECTOR_DECODE:
        case IMB_SELECTOR_INSPECT: {
            const auto request = readRecord<IMBPacketRequest>(input);
            auto* session = find(request.session);
            IMBStatus status = IMB_STATUS_OK;
            if (request.reserved || !request.byte_count || request.byte_count > IMB_INLINE_BYTES)
                status = IMB_STATUS_INVALID_ARGUMENT;
            else if (!session) status = IMB_STATUS_SESSION_NOT_FOUND;
            else if (request.epoch != session->epoch) status = IMB_STATUS_WRONG_STATE;
            if (selector == IMB_SELECTOR_DECODE) {
                IMBSessionResponse response{};
                // Inspect sessions cannot be silently upgraded into decoders.
                if (status == IMB_STATUS_OK) status = IMB_STATUS_BACKEND_UNAVAILABLE;
                return respond(response, header, status, output, output_size);
            }
            IMBInspectResponse response{};
            if (status == IMB_STATUS_OK) {
                response.codec = session->codec;
                const core::ByteView packet{request.bytes, request.byte_count};
                if (session->codec == IMB_CODEC_VP9) {
                    core::Vp9Superframe frames{};
                    status = convert(core::splitVp9Superframe(packet, frames));
                    if (status == IMB_STATUS_OK && frames.count != 1) status = IMB_STATUS_UNSUPPORTED_FEATURE;
                    core::Vp9FrameInfo info{};
                    const core::Vp9ReferenceState refs{};
                    if (status == IMB_STATUS_OK) status = convert(core::inspectVp9(frames.frames[0], refs, info));
                    if (status == IMB_STATUS_OK) {
                        response.profile = info.profile;
                        response.bit_depth = info.bitDepth;
                        response.width = info.width;
                        response.height = info.height;
                        response.units = frames.count;
                    }
                } else {
                    core::Av1ObuList units{};
                    status = convert(core::inspectAv1Obus(packet, units));
                    bool sequence_found = false;
                    if (status == IMB_STATUS_OK) {
                        for (uint32_t i = 0; i < units.count; ++i) {
                            if (units.obus[i].type != 1) continue;
                            if (sequence_found) { status = IMB_STATUS_UNSUPPORTED_FEATURE; break; }
                            core::Av1SequenceInfo sequence{};
                            status = convert(core::inspectAv1Sequence(units.obus[i].payload, sequence));
                            if (status != IMB_STATUS_OK) break;
                            sequence_found = true;
                            response.profile = sequence.profile;
                            response.bit_depth = sequence.bitDepth;
                            response.width = sequence.maxWidth;
                            response.height = sequence.maxHeight;
                        }
                        if (status == IMB_STATUS_OK && !sequence_found) status = IMB_STATUS_UNSUPPORTED_FEATURE;
                        response.units = units.count;
                    }
                }
                if (status == IMB_STATUS_OK && (response.profile != session->profile ||
                    response.bit_depth != session->bit_depth || response.width != session->width ||
                    response.height != session->height)) status = IMB_STATUS_INVALID_ARGUMENT;
                if (status == IMB_STATUS_OK) {
                    if (session->inspected == UINT64_MAX) status = IMB_STATUS_RESOURCE_LIMIT;
                    else response.inspected_packets = ++session->inspected;
                }
            }
            // This is bounded prefix/sequence inspection, not full bitstream validity.
            // Do not commit frame references: no decoded surface or completion exists.
            return respond(response, header, status, output, output_size);
        }
        case IMB_SELECTOR_VP9_PROBABILITIES: {
            const auto request = readRecord<IMBProbabilityRequest>(input);
            IMBProbabilityResponse response{};
            IMBStatus status = IMB_STATUS_OK;
            if (request.reserved || request.key_frame > 1) status = IMB_STATUS_INVALID_ARGUMENT;
            for (auto byte : request.reserved_bytes) if (byte) status = IMB_STATUS_INVALID_ARGUMENT;
            if (status == IMB_STATUS_OK) {
                memcpy(response.bytes + core::kVp9SegmentationProbabilityOffset,
                       request.segmentation_probabilities, sizeof(request.segmentation_probabilities));
                status = convert(core::initializeVp9Probabilities(response.bytes, sizeof(response.bytes), request.key_frame != 0));
            }
            return respond(response, header, status, output, output_size);
        }
        default: return false;
    }
}
bool Service::dispatchFrontend(uint32_t selector, const void* input, const IMBHeader& header,
                               void* output, size_t* output_size) noexcept {
    if (selector == IMB_SELECTOR_FRONTEND_CAPS) {
        IMBFrontendCapsResponse response{};
        response.revision = 2;
        response.codec_mask = (1u << IMB_CODEC_VP9) | (1u << IMB_CODEC_AV1);
        response.max_frame_bytes = IMB_MAX_FRAME_BYTES;
        response.client_frame_budget = IMB_CLIENT_FRAME_BUDGET;
        response.process_frame_budget = IMB_PROCESS_FRAME_BUDGET;
        response.chunk_bytes = IMB_INLINE_BYTES;
        return respond(response, header, IMB_STATUS_OK, output, output_size);
    }
    if (selector == IMB_SELECTOR_KPI_STATUS) {
        const auto owner = kpi::cooperativeOwnerStatus();
        IMBKpiStatusResponse response{};
        response.contract_version = owner.version;
        response.execution_domain = static_cast<uint32_t>(kpi::executionDomain());
        response.available_owner_capabilities = owner.available;
        response.missing_owner_capabilities = owner.missing;
        response.target_vendor_id = owner.vendor;
        response.target_device_id = owner.device;
        response.frame_memory_kind = static_cast<uint32_t>(kpi::CpuBuffer::memoryKind());
        response.owner_error = static_cast<uint32_t>(owner.error);
        return respond(response, header, IMB_STATUS_OK, output, output_size);
    }
    // All transaction records share the session/epoch prefix, but have
    // different tails. Copy only that common prefix before checking state.
    struct Prefix { IMBHeader header; uint64_t session; uint64_t epoch; };
    const auto prefix = readRecord<Prefix>(input);
    Session* session = find(prefix.session);
    IMBStatus status = !session ? IMB_STATUS_SESSION_NOT_FOUND :
        (prefix.epoch != session->epoch || session->mode != IMB_MODE_PREPARE_ONLY ||
         (!session->frontend && !session->av1_frontend)) ? IMB_STATUS_WRONG_STATE : IMB_STATUS_OK;
    IMBFrameResponse response{};
    if (status == IMB_STATUS_OK) response.epoch = session->epoch;
    if (selector == IMB_SELECTOR_BEGIN_FRAME) {
        const auto request = readRecord<IMBBeginFrameRequest>(input);
        if (status == IMB_STATUS_OK && (request.reserved || !request.frame_bytes ||
                                      request.frame_bytes > IMB_MAX_FRAME_BYTES))
            status = IMB_STATUS_INVALID_ARGUMENT;
        if (status == IMB_STATUS_OK && (session->ended || session->frame))
            status = IMB_STATUS_WRONG_STATE;
        if (status == IMB_STATUS_OK && !next_transaction_)
            status = IMB_STATUS_RESOURCE_LIMIT;
        if (status == IMB_STATUS_OK) {
            const auto allocation = session->frame.allocate(request.frame_bytes, frame_budget_, processFrameBudget);
            if (allocation != kpi::Error::None) status = IMB_STATUS_RESOURCE_LIMIT;
            else {
                session->frame_bytes = request.frame_bytes;
                session->transaction = next_transaction_++;
                response.transaction = session->transaction;
            }
        }
        return respond(response, header, status, output, output_size);
    }
    const auto request = readRecord<IMBFrameRequest>(input);
    if (status == IMB_STATUS_OK && selector == IMB_SELECTOR_END_STREAM) {
        if (request.transaction || session->frame || session->ended) status = IMB_STATUS_WRONG_STATE;
        else {
            status = convert(session->frontend ? session->frontend->endOfStream() :
                                                  session->av1_frontend->endOfStream());
            if (status == IMB_STATUS_OK) session->ended = true;
        }
        return respond(response, header, status, output, output_size);
    }
    if (status == IMB_STATUS_OK && (!session->frame || !request.transaction ||
                                  session->transaction != request.transaction))
        status = IMB_STATUS_WRONG_STATE;
    if (status == IMB_STATUS_OK) {
        response.transaction = session->transaction;
        response.accepted_bytes = session->written_bytes;
    }
    if (selector == IMB_SELECTOR_PREPARE_VP9) {
        IMBVp9PreparedResponse prepared{};
        if (status == IMB_STATUS_OK && (!session->frontend || session->prepared ||
            session->written_bytes != session->frame_bytes)) status = IMB_STATUS_WRONG_STATE;
        if (status == IMB_STATUS_OK) {
            core::Vp9Picture picture{};
            status = convert(session->frontend->prepareCompressed({session->frame.data(), session->frame_bytes}, picture));
            if (status == IMB_STATUS_OK) {
                const auto& info = picture.frame;
                if (info.profile != session->profile || info.bitDepth != session->bit_depth ||
                    info.width > session->width || info.height > session->height) {
                    (void)session->frontend->cancel(picture.serial);
                    status = IMB_STATUS_INVALID_ARGUMENT;
                } else {
                    kpi::Vp9ScratchPlan resources{};
                    if (!info.showExisting && kpi::planVp9Scratch(info.width, info.height, info.bitDepth, resources) != kpi::Error::None) {
                        (void)session->frontend->cancel(picture.serial);
                        releaseFrame(*session);
                        return respond(prepared, header, IMB_STATUS_RESOURCE_LIMIT, output, output_size);
                    }
                    static_assert(kpi::Vp9ScratchCount == IMB_SCRATCH_RESOURCE_COUNT, "scratch ABI");
                    memcpy(session->scratch_bytes, resources.bytes, sizeof(resources.bytes));
                    session->scratch_total = resources.totalBytes;
                    session->prepared_width = info.width;
                    session->prepared_height = info.height;
                    // A key frame has a known reset context. Inter reference
                    // banks are not maintained here. Nonparallel refresh also
                    // needs tile entropy feedback; never reuse stale context bytes.
                    if (info.keyFrame && picture.entropy.parsed) {
                        memcpy(session->header_context + core::kVp9SegmentationProbabilityOffset,
                               picture.segmentation.treeProbabilities, 7);
                        memcpy(session->header_context + core::kVp9SegmentationProbabilityOffset + 7,
                               picture.segmentation.predictionProbabilities, 3);
                        auto context = core::initializeVp9Probabilities(session->header_context,
                            sizeof(session->header_context), true);
                        if (context == core::Result::ok)
                            context = core::applyVp9ProbabilityUpdates(picture.entropy,
                                {session->header_context, sizeof(session->header_context)},
                                session->header_context, sizeof(session->header_context));
                        if (context != core::Result::ok) {
                            (void)session->frontend->cancel(picture.serial);
                            releaseFrame(*session);
                            return respond(prepared, header, convert(context), output, output_size);
                        }
                        session->header_context_ready = true;
                        session->context_needs_feedback = picture.entropy.requiresEntropyFeedback;
                    }
                    session->prepared = true;
                    session->syntax_serial = picture.serial;
                    prepared.epoch = session->epoch;
                    prepared.transaction = session->transaction;
                    prepared.syntax_serial = picture.serial;
                    prepared.profile = info.profile;
                    prepared.bit_depth = info.bitDepth;
                    prepared.width = info.width;
                    prepared.height = info.height;
                    prepared.render_width = info.renderWidth;
                    prepared.render_height = info.renderHeight;
                    prepared.flags = (info.keyFrame ? IMB_PICTURE_KEY_FRAME : 0u) |
                        (info.intraOnly ? IMB_PICTURE_INTRA_ONLY : 0u) |
                        (info.showFrame ? IMB_PICTURE_SHOW_FRAME : 0u) |
                        (info.showExisting ? IMB_PICTURE_SHOW_EXISTING : 0u) |
                        (info.fullRange ? IMB_PICTURE_FULL_RANGE : 0u);
                    prepared.tile_count = picture.tileCount;
                    prepared.uncompressed_header_bytes = picture.uncompressedHeaderBytes;
                    prepared.compressed_header_bytes = picture.firstPartitionBytes;
                    prepared.refresh_frame_flags = info.refreshFrameFlags;
                    prepared.color_space = picture.colorSpace;
                }
            }
            // Invalid input does not poison syntax state or retain its storage.
            if (status != IMB_STATUS_OK) releaseFrame(*session);
        }
        return respond(prepared, header, status, output, output_size);
    }
    if (selector == IMB_SELECTOR_VP9_HEADER_CONTEXT) {
        IMBPreparedProbabilityResponse context{};
        if (status == IMB_STATUS_OK && (!session->frontend || !session->prepared))
            status = IMB_STATUS_WRONG_STATE;
        if (status == IMB_STATUS_OK && !session->header_context_ready)
            status = IMB_STATUS_MISSING_REFERENCE;
        if (status == IMB_STATUS_OK) {
            context.epoch = session->epoch;
            context.transaction = session->transaction;
            context.syntax_serial = session->syntax_serial;
            context.context_bytes = IMB_PROBABILITY_BYTES;
            context.flags = IMB_CONTEXT_BEFORE_TILE_DECODE |
                (session->context_needs_feedback ? IMB_CONTEXT_REQUIRES_ENTROPY_FEEDBACK : 0u);
            memcpy(context.bytes, session->header_context, sizeof(context.bytes));
        }
        return respond(context, header, status, output, output_size);
    }
    if (selector == IMB_SELECTOR_RESOURCE_PLAN) {
        IMBResourcePlanResponse plan{};
        if (status == IMB_STATUS_OK && !session->prepared) status = IMB_STATUS_WRONG_STATE;
        if (status == IMB_STATUS_OK) {
            plan.epoch = session->epoch;
            plan.transaction = session->transaction;
            plan.syntax_serial = session->syntax_serial;
            plan.codec = session->codec;
            plan.bit_depth = session->bit_depth;
            plan.width = session->prepared_width;
            plan.height = session->prepared_height;
            memcpy(plan.scratch_bytes, session->scratch_bytes, sizeof(plan.scratch_bytes));
            plan.selected_scratch_total = session->scratch_total;
        }
        return respond(plan, header, status, output, output_size);
    }
    if (selector == IMB_SELECTOR_PREPARE_AV1) {
        IMBAv1PreparedResponse prepared{};
        if (status == IMB_STATUS_OK && (!session->av1_frontend || session->prepared ||
            session->written_bytes != session->frame_bytes)) status = IMB_STATUS_WRONG_STATE;
        if (status == IMB_STATUS_OK) {
            core::Av1Picture picture{};
            status = convert(session->av1_frontend->prepare({session->frame.data(), session->frame_bytes}, picture));
            if (status == IMB_STATUS_OK) {
                const auto& info = picture.sequence.info;
                const auto& image = picture.picture;
                kpi::Av1TemporalPlan resources{};
                if (info.profile != session->profile || info.bitDepth != session->bit_depth ||
                    image.upscaledWidth > session->width || image.height > session->height) {
                    (void)session->av1_frontend->cancel(picture.serial);
                    status = IMB_STATUS_INVALID_ARGUMENT;
                } else if (!picture.showExisting && kpi::planAv1Temporal(image.width, image.height,
                        picture.sequence.use128x128Superblock, resources) != kpi::Error::None) {
                    (void)session->av1_frontend->cancel(picture.serial);
                    status = IMB_STATUS_RESOURCE_LIMIT;
                } else {
                    session->scratch_bytes[static_cast<size_t>(kpi::ScratchKind::SegmentIds)] = resources.segmentIdBytes;
                    session->scratch_bytes[static_cast<size_t>(kpi::ScratchKind::CurrentMotionVectors)] = resources.motionVectorBytes;
                    session->scratch_total = resources.segmentIdBytes + resources.motionVectorBytes;
                    session->prepared_width = image.width;
                    session->prepared_height = image.height;
                    session->prepared = true;
                    session->syntax_serial = picture.serial;
                    prepared.epoch = session->epoch;
                    prepared.transaction = session->transaction;
                    prepared.syntax_serial = picture.serial;
                    prepared.profile = info.profile;
                    prepared.bit_depth = info.bitDepth;
                    prepared.width = image.width;
                    prepared.height = image.height;
                    prepared.render_width = image.renderWidth;
                    prepared.render_height = image.renderHeight;
                    prepared.flags = (picture.frameType == 0 ? IMB_PICTURE_KEY_FRAME : 0u) |
                        (picture.frameType == 2 ? IMB_PICTURE_INTRA_ONLY : 0u) |
                        (picture.showFrame ? IMB_PICTURE_SHOW_FRAME : 0u) |
                        (picture.showExisting ? IMB_PICTURE_SHOW_EXISTING : 0u) |
                        (info.fullRange ? IMB_PICTURE_FULL_RANGE : 0u);
                    prepared.tile_count = picture.tileCount;
                    prepared.frame_type = picture.frameType;
                    prepared.refresh_frame_flags = picture.refreshFrameFlags;
                    prepared.order_hint = picture.orderHint;
                    prepared.cdf_source = static_cast<uint32_t>(picture.cdf.source);
                }
            }
            if (status != IMB_STATUS_OK) releaseFrame(*session);
        }
        return respond(prepared, header, status, output, output_size);
    }
    if (status == IMB_STATUS_OK && selector == IMB_SELECTOR_APPEND_FRAME) {
        const auto chunk = readRecord<IMBFrameChunkRequest>(input);
        if (session->prepared || !chunk.byte_count || chunk.byte_count > IMB_INLINE_BYTES ||
            chunk.offset != session->written_bytes ||
            chunk.byte_count > session->frame_bytes - session->written_bytes)
            status = IMB_STATUS_INVALID_ARGUMENT;
        else {
            if (session->frame.write(session->written_bytes, chunk.bytes, chunk.byte_count) != kpi::Error::None)
                status = IMB_STATUS_INVALID_ARGUMENT;
            else {
                session->written_bytes += chunk.byte_count;
                response.accepted_bytes = session->written_bytes;
            }
        }
    } else if (status == IMB_STATUS_OK && selector == IMB_SELECTOR_COMMIT_SYNTAX) {
        if (!session->prepared) status = IMB_STATUS_WRONG_STATE;
        else {
            status = convert(session->frontend ? session->frontend->commitSyntax(session->syntax_serial) :
                                                  session->av1_frontend->commitSyntax(session->syntax_serial));
            if (status == IMB_STATUS_OK) {
                session->prepared = false; // committed, so release must not cancel
                releaseFrame(*session);
            }
        }
    } else if (status == IMB_STATUS_OK && selector == IMB_SELECTOR_CANCEL_FRAME) {
        releaseFrame(*session);
    }
    return respond(response, header, status, output, output_size);
}

const char* statusName(uint32_t status) noexcept {
    switch (status) {
        case IMB_STATUS_OK: return "ok";
        case IMB_STATUS_INVALID_ARGUMENT: return "invalid_argument";
        case IMB_STATUS_UNSUPPORTED_VERSION: return "unsupported_version";
        case IMB_STATUS_UNSUPPORTED_CODEC: return "unsupported_codec";
        case IMB_STATUS_RESOURCE_LIMIT: return "resource_limit";
        case IMB_STATUS_SESSION_NOT_FOUND: return "session_not_found";
        case IMB_STATUS_BACKEND_UNAVAILABLE: return "backend_unavailable";
        case IMB_STATUS_BACKEND_PARTIAL: return "backend_partial";
        case IMB_STATUS_SUBMISSION_FAILED: return "submission_failed";
        case IMB_STATUS_COMPLETION_FAILED: return "completion_failed";
        case IMB_STATUS_SYNCHRONIZATION_FAILED: return "synchronization_failed";
        case IMB_STATUS_INVALID_OUTPUT: return "invalid_output";
        case IMB_STATUS_TIMED_OUT: return "timed_out";
        case IMB_STATUS_CANCELLED: return "cancelled";
        case IMB_STATUS_TRUNCATED: return "truncated";
        case IMB_STATUS_MALFORMED: return "malformed";
        case IMB_STATUS_UNSUPPORTED_FEATURE: return "unsupported_feature";
        case IMB_STATUS_MISSING_REFERENCE: return "missing_reference";
        case IMB_STATUS_WRONG_STATE: return "wrong_state";
        default: return "unknown_status";
    }
}
}
