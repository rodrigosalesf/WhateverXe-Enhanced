// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <IntelMediaHAL/Protocol.h>
#include <stddef.h>
#include <stdint.h>
#include <mutex>

namespace imb::hal {
// RAII transport for an authorized macOS client. DriverKit and GPU availability
// are separate: a successful call still requires checking IMBReply::status.
// Calls/close are serialized. No API accepts a GPU address or registry offset.
class DarwinClient final {
public:
    DarwinClient() noexcept = default;
    ~DarwinClient() noexcept;
    DarwinClient(const DarwinClient&) = delete;
    DarwinClient& operator=(const DarwinClient&) = delete;
    DarwinClient(DarwinClient&& other) noexcept;
    DarwinClient& operator=(DarwinClient&& other) noexcept;

    int32_t connect() noexcept;
    void close() noexcept;
    bool connected() const noexcept;
    int32_t call(uint32_t selector, const void* input, size_t input_size,
                 void* output, size_t& output_size) noexcept;
private:
    uint32_t connection_{};
    mutable std::mutex mutex_;
};
}
