// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <IntelMediaHAL/Protocol.h>
#include <DarwinMediaKPI/Runtime.hpp>
#include <stddef.h>

namespace imb::core { class Vp9Frontend; class Av1Frontend; }
namespace imb::hal {
// One instance per authorized user-client connection. The caller serializes
// dispatch and reset on its DriverKit queue. Never share an instance across clients.
class Service final {
public:
    explicit Service(uint32_t client_namespace = 1) noexcept;
    Service(const Service&) = delete;
    Service& operator=(const Service&) = delete;
    ~Service() noexcept;
    static size_t inputSize(uint32_t selector) noexcept;
    static size_t outputSize(uint32_t selector) noexcept;
    // False = malformed transport (no response). True = complete ABI response;
    // inspect reply.status independently of transport success.
    bool dispatch(uint32_t selector, const void* input, size_t input_size,
                  void* output, size_t* output_size) noexcept;
    void reset() noexcept;
private:
    struct Session {
        uint64_t id{};
        uint64_t epoch{};
        uint64_t inspected{};
        uint32_t codec{};
        uint32_t profile{};
        uint32_t bit_depth{};
        uint32_t width{};
        uint32_t height{};
        uint32_t mode{};
        core::Vp9Frontend* frontend{};
        core::Av1Frontend* av1_frontend{};
        kpi::CpuBuffer frame;
        uint64_t scratch_bytes[11]{};
        uint64_t scratch_total{};
        uint32_t prepared_width{};
        uint32_t prepared_height{};
        uint8_t header_context[IMB_PROBABILITY_BYTES]{};
        bool header_context_ready{};
        bool context_needs_feedback{};
        uint64_t transaction{};
        uint64_t syntax_serial{};
        uint32_t frame_bytes{};
        uint32_t written_bytes{};
        bool prepared{};
        bool ended{};
    };
    // Declared before sessions so it outlives every session's CPU reservation.
    kpi::ByteBudget frame_budget_{IMB_CLIENT_FRAME_BUDGET};
    Session sessions_[IMB_MAX_SESSIONS]{};
    uint32_t namespace_{};
    uint32_t next_id_{1};
    uint64_t next_transaction_{1};
    Session* find(uint64_t id) noexcept;
    void releaseFrame(Session& session) noexcept;
    void clearSession(Session& session) noexcept;
    bool dispatchFrontend(uint32_t selector, const void* input, const IMBHeader& header,
                          void* output, size_t* output_size) noexcept;
};
const char* statusName(uint32_t status) noexcept;
}
