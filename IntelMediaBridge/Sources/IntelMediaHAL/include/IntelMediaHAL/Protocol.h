/* SPDX-License-Identifier: BSD-3-Clause
 * IntelMediaBridge ABI 1. All records are fixed width, little endian, x86_64.
 * No address, register, command buffer or global surface identifier crosses it.
 */
#ifndef INTEL_MEDIA_BRIDGE_PROTOCOL_H
#define INTEL_MEDIA_BRIDGE_PROTOCOL_H
#include <stdint.h>
#define IMB_ABI_VERSION 1u
#define IMB_DRIVER_BUNDLE_ID "org.whateverxe.IntelMediaBridge.driver"
#define IMB_MAX_SESSIONS 8u
#define IMB_INLINE_BYTES 2048u
#define IMB_PROBABILITY_BYTES 2048u
#define IMB_MAX_RESPONSE_BYTES 4096u
#define IMB_MAX_FRAME_BYTES (32u * 1024u * 1024u)
#define IMB_CLIENT_FRAME_BUDGET (64u * 1024u * 1024u)
#define IMB_PROCESS_FRAME_BUDGET (128u * 1024u * 1024u)

typedef enum IMBSelector {
    IMB_SELECTOR_QUERY = 0,
    IMB_SELECTOR_OPEN_SESSION = 1,
    IMB_SELECTOR_CLOSE_SESSION = 2,
    IMB_SELECTOR_INSPECT = 3,
    IMB_SELECTOR_FLUSH = 4,
    IMB_SELECTOR_DECODE = 5,
    IMB_SELECTOR_VP9_PROBABILITIES = 6,
    /* Additive ABI-1 operations. Existing selectors and record sizes are unchanged. */
    IMB_SELECTOR_BEGIN_FRAME = 7,
    IMB_SELECTOR_APPEND_FRAME = 8,
    IMB_SELECTOR_PREPARE_VP9 = 9,
    IMB_SELECTOR_COMMIT_SYNTAX = 10,
    IMB_SELECTOR_CANCEL_FRAME = 11,
    IMB_SELECTOR_END_STREAM = 12,
    IMB_SELECTOR_FRONTEND_CAPS = 13,
    IMB_SELECTOR_KPI_STATUS = 14,
    IMB_SELECTOR_RESOURCE_PLAN = 15,
    IMB_SELECTOR_PREPARE_AV1 = 16,
    IMB_SELECTOR_VP9_HEADER_CONTEXT = 17,
    IMB_SELECTOR_COUNT = 18
} IMBSelector;
typedef enum IMBStatus {
    IMB_STATUS_OK = 0,
    IMB_STATUS_INVALID_ARGUMENT = 1,
    IMB_STATUS_UNSUPPORTED_VERSION = 2,
    IMB_STATUS_UNSUPPORTED_CODEC = 3,
    IMB_STATUS_RESOURCE_LIMIT = 4,
    IMB_STATUS_SESSION_NOT_FOUND = 5,
    IMB_STATUS_BACKEND_UNAVAILABLE = 6,
    IMB_STATUS_BACKEND_PARTIAL = 7,
    IMB_STATUS_SUBMISSION_FAILED = 8,
    IMB_STATUS_COMPLETION_FAILED = 9,
    IMB_STATUS_SYNCHRONIZATION_FAILED = 10,
    IMB_STATUS_INVALID_OUTPUT = 11,
    IMB_STATUS_TIMED_OUT = 12,
    IMB_STATUS_CANCELLED = 13,
    IMB_STATUS_TRUNCATED = 14,
    IMB_STATUS_MALFORMED = 15,
    IMB_STATUS_UNSUPPORTED_FEATURE = 16,
    IMB_STATUS_MISSING_REFERENCE = 17,
    IMB_STATUS_WRONG_STATE = 18
} IMBStatus;
typedef enum IMBCodec {
    IMB_CODEC_VP9 = 1, IMB_CODEC_AV1 = 2, IMB_CODEC_AVC = 3,
    IMB_CODEC_HEVC = 4, IMB_CODEC_VP8 = 5
} IMBCodec;
typedef enum IMBMode {
    /* Explicit CPU inspection. Never produces decoded frames. */
    IMB_MODE_INSPECT_ONLY = 1,
    IMB_MODE_HARDWARE_REQUIRED = 2,
    /* Stateful CPU picture preparation. No GPU resource or decode completion. */
    IMB_MODE_PREPARE_ONLY = 3
} IMBMode;
typedef enum IMBBackendState {
    IMB_BACKEND_UNAVAILABLE = 0, IMB_BACKEND_PARTIAL = 1,
    IMB_BACKEND_AVAILABLE_UNQUALIFIED = 2, IMB_BACKEND_PHYSICALLY_QUALIFIED = 3
} IMBBackendState;
typedef enum IMBBlocker {
    IMB_BLOCKER_NONE = 0,
    IMB_BLOCKER_NO_COOPERATIVE_GPU_OWNER = 1
} IMBBlocker;
typedef struct IMBHeader {
    uint32_t abi_version;
    uint32_t struct_size;
    uint64_t request_id;
} IMBHeader;
typedef struct IMBReply {
    IMBHeader header;
    uint32_t status;
    uint32_t reserved;
} IMBReply;
typedef struct IMBQueryRequest { IMBHeader header; } IMBQueryRequest;
typedef struct IMBQueryResponse {
    IMBReply reply;
    uint32_t backend_state;
    uint32_t blocker;
    uint32_t target_vendor_id;
    uint32_t target_device_id;
    uint32_t hardware_codec_mask;
    uint32_t inspection_codec_mask;
    uint32_t max_width;
    uint32_t max_height;
    uint32_t max_sessions;
    uint32_t inline_bytes;
    uint64_t decoded_frames;
} IMBQueryResponse;
typedef struct IMBOpenRequest {
    IMBHeader header;
    uint32_t codec;
    uint32_t profile;
    uint32_t bit_depth;
    uint32_t mode;
    uint32_t width;
    uint32_t height;
    uint32_t reserved[2];
} IMBOpenRequest;
typedef struct IMBOpenResponse {
    IMBReply reply;
    uint64_t session;
    uint64_t epoch;
} IMBOpenResponse;
typedef struct IMBSessionRequest {
    IMBHeader header;
    uint64_t session;
} IMBSessionRequest;
typedef struct IMBSessionResponse {
    IMBReply reply;
    uint64_t epoch;
} IMBSessionResponse;
typedef struct IMBPacketRequest {
    IMBHeader header;
    uint64_t session;
    uint64_t epoch;
    uint32_t byte_count;
    uint32_t reserved;
    uint8_t bytes[IMB_INLINE_BYTES];
} IMBPacketRequest;
typedef struct IMBInspectResponse {
    IMBReply reply;
    uint32_t codec;
    uint32_t profile;
    uint32_t bit_depth;
    uint32_t width;
    uint32_t height;
    uint32_t units;
    /* Inspection has no GPU completion, surface or decode proof. */
    uint64_t inspected_packets;
} IMBInspectResponse;
typedef struct IMBProbabilityRequest {
    IMBHeader header;
    uint32_t key_frame;
    uint32_t reserved;
    uint8_t segmentation_probabilities[10];
    uint8_t reserved_bytes[6];
} IMBProbabilityRequest;
typedef struct IMBProbabilityResponse {
    IMBReply reply;
    uint8_t bytes[IMB_PROBABILITY_BYTES];
} IMBProbabilityResponse;
typedef struct IMBFrontendCapsResponse {
    IMBReply reply;
    uint32_t revision;
    uint32_t codec_mask;
    uint32_t max_frame_bytes;
    uint32_t client_frame_budget;
    uint32_t process_frame_budget;
    uint32_t chunk_bytes;
} IMBFrontendCapsResponse;
typedef struct IMBBeginFrameRequest {
    IMBHeader header;
    uint64_t session;
    uint64_t epoch;
    uint32_t frame_bytes;
    uint32_t reserved;
} IMBBeginFrameRequest;
typedef struct IMBFrameRequest {
    IMBHeader header;
    uint64_t session;
    uint64_t epoch;
    uint64_t transaction;
} IMBFrameRequest;
typedef struct IMBFrameChunkRequest {
    IMBHeader header;
    uint64_t session;
    uint64_t epoch;
    uint64_t transaction;
    uint32_t offset;
    uint32_t byte_count;
    uint8_t bytes[IMB_INLINE_BYTES];
} IMBFrameChunkRequest;
typedef struct IMBFrameResponse {
    IMBReply reply;
    uint64_t epoch;
    uint64_t transaction;
    uint32_t accepted_bytes;
    uint32_t reserved;
} IMBFrameResponse;
#define IMB_PICTURE_KEY_FRAME 1u
#define IMB_PICTURE_INTRA_ONLY 2u
#define IMB_PICTURE_SHOW_FRAME 4u
#define IMB_PICTURE_SHOW_EXISTING 8u
#define IMB_PICTURE_FULL_RANGE 16u
typedef struct IMBVp9PreparedResponse {
    IMBReply reply;
    uint64_t epoch;
    uint64_t transaction;
    uint64_t syntax_serial;
    uint32_t profile;
    uint32_t bit_depth;
    uint32_t width;
    uint32_t height;
    uint32_t render_width;
    uint32_t render_height;
    uint32_t flags;
    uint32_t tile_count;
    uint32_t uncompressed_header_bytes;
    uint32_t compressed_header_bytes;
    uint32_t refresh_frame_flags;
    uint32_t color_space;
    /* This reply contains parsed syntax, never a fence or a decoded surface. */
} IMBVp9PreparedResponse;
typedef struct IMBKpiStatusResponse {
    IMBReply reply;
    uint32_t contract_version;
    uint32_t execution_domain;
    uint32_t available_owner_capabilities;
    uint32_t missing_owner_capabilities;
    uint32_t target_vendor_id;
    uint32_t target_device_id;
    uint32_t frame_memory_kind;
    uint32_t owner_error;
} IMBKpiStatusResponse;
#define IMB_SCRATCH_RESOURCE_COUNT 11u
typedef struct IMBResourcePlanResponse {
    IMBReply reply;
    uint64_t epoch;
    uint64_t transaction;
    uint64_t syntax_serial;
    uint32_t codec;
    uint32_t bit_depth;
    uint32_t width;
    uint32_t height;
    uint64_t scratch_bytes[IMB_SCRATCH_RESOURCE_COUNT];
    uint64_t selected_scratch_total;
    /* Advisory selected iHD scratch sizes. No allocation or GPU mapping. */
} IMBResourcePlanResponse;
typedef struct IMBAv1PreparedResponse {
    IMBReply reply;
    uint64_t epoch;
    uint64_t transaction;
    uint64_t syntax_serial;
    uint32_t profile;
    uint32_t bit_depth;
    uint32_t width;
    uint32_t height;
    uint32_t render_width;
    uint32_t render_height;
    uint32_t flags;
    uint32_t tile_count;
    uint32_t frame_type;
    uint32_t refresh_frame_flags;
    uint32_t order_hint;
    uint32_t cdf_source;
    /* Syntax/CDF dependencies only; never a decoded frame or entropy feedback. */
} IMBAv1PreparedResponse;
#define IMB_CONTEXT_BEFORE_TILE_DECODE 1u
#define IMB_CONTEXT_REQUIRES_ENTROPY_FEEDBACK 2u
typedef struct IMBPreparedProbabilityResponse {
    IMBReply reply;
    uint64_t epoch;
    uint64_t transaction;
    uint64_t syntax_serial;
    uint32_t context_bytes;
    uint32_t flags;
    uint8_t bytes[IMB_PROBABILITY_BYTES];
    /* Known key-frame context after compressed header, before tile decoding. */
} IMBPreparedProbabilityResponse;
#ifdef __cplusplus
static_assert(sizeof(IMBHeader) == 16, "ABI header");
static_assert(sizeof(IMBReply) == 24, "ABI reply");
static_assert(sizeof(IMBQueryResponse) == 72, "ABI query");
static_assert(sizeof(IMBOpenRequest) == 48, "ABI open");
static_assert(sizeof(IMBPacketRequest) == 2088, "ABI packet");
static_assert(sizeof(IMBInspectResponse) == 56, "ABI inspect");
static_assert(sizeof(IMBProbabilityResponse) == 2072, "ABI probabilities");
static_assert(sizeof(IMBFrontendCapsResponse) == 48, "ABI frontend capabilities");
static_assert(sizeof(IMBBeginFrameRequest) == 40, "ABI begin frame");
static_assert(sizeof(IMBFrameRequest) == 40, "ABI frame transaction");
static_assert(sizeof(IMBFrameChunkRequest) == 2096, "ABI frame chunk");
static_assert(sizeof(IMBFrameResponse) == 48, "ABI frame response");
static_assert(sizeof(IMBVp9PreparedResponse) == 96, "ABI prepared syntax");
static_assert(sizeof(IMBKpiStatusResponse) == 56, "ABI KPI status");
static_assert(sizeof(IMBResourcePlanResponse) == 160, "ABI resource plan");
static_assert(sizeof(IMBAv1PreparedResponse) == 96, "ABI AV1 syntax");
static_assert(sizeof(IMBPreparedProbabilityResponse) == 2104, "ABI prepared probability context");
#endif
#endif
