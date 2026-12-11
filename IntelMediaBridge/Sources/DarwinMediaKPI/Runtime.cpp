// SPDX-License-Identifier: BSD-3-Clause
#include <DarwinMediaKPI/Runtime.hpp>
#include <cstring>
#include <limits>
#include <new>

namespace imb::kpi {
Domain executionDomain() noexcept {
#if defined(IMB_DRIVERKIT)
    return Domain::DriverKitProcess;
#else
    return Domain::UserProcess;
#endif
}
bool checkedAdd(std::uint64_t a, std::uint64_t b, std::uint64_t& value) noexcept {
    if (b > UINT64_MAX - a) return false;
    value = a + b;
    return true;
}
bool checkedMultiply(std::uint64_t a, std::uint64_t b, std::uint64_t& value) noexcept {
    if (a && b > UINT64_MAX / a) return false;
    value = a * b;
    return true;
}
bool checkedAlign(std::uint64_t value, std::uint32_t alignment,
                  std::uint64_t& output) noexcept {
    if (!alignment || (alignment & (alignment - 1))) return false;
    std::uint64_t sum = 0;
    if (!checkedAdd(value, alignment - 1, sum)) return false;
    output = sum & ~(std::uint64_t(alignment) - 1);
    return true;
}
bool ByteBudget::reserve(std::uint64_t bytes) noexcept {
    auto used = used_.load(std::memory_order_relaxed);
    while (used <= limit_ && bytes <= limit_ - used) {
        if (used_.compare_exchange_weak(used, used + bytes,
                std::memory_order_relaxed, std::memory_order_relaxed)) return true;
    }
    return false;
}
void ByteBudget::release(std::uint64_t bytes) noexcept {
    used_.fetch_sub(bytes, std::memory_order_relaxed);
}
CpuBuffer::CpuBuffer(CpuBuffer&& other) noexcept { *this = static_cast<CpuBuffer&&>(other); }
CpuBuffer& CpuBuffer::operator=(CpuBuffer&& other) noexcept {
    if (this != &other) {
        reset();
        bytes_ = other.bytes_; size_ = other.size_;
        client_ = other.client_; process_ = other.process_;
        other.bytes_ = nullptr; other.size_ = 0;
        other.client_ = nullptr; other.process_ = nullptr;
    }
    return *this;
}
Error CpuBuffer::allocate(std::size_t bytes, ByteBudget& client, ByteBudget& process) noexcept {
    if (bytes_) return Error::WrongState;
    if (!bytes || &client == &process || bytes > std::numeric_limits<std::ptrdiff_t>::max())
        return Error::InvalidArgument;
    if (!client.reserve(bytes)) return Error::BudgetExceeded;
    if (!process.reserve(bytes)) {
        client.release(bytes);
        return Error::BudgetExceeded;
    }
    auto* allocation = new (std::nothrow) std::uint8_t[bytes];
    if (!allocation) {
        process.release(bytes); client.release(bytes);
        return Error::AllocationFailed;
    }
    bytes_ = allocation; size_ = bytes; client_ = &client; process_ = &process;
    return Error::None;
}
Error CpuBuffer::write(std::size_t offset, const void* bytes, std::size_t count) noexcept {
    if (!bytes_) return Error::WrongState;
    if (!bytes || !count || offset > size_ || count > size_ - offset)
        return Error::InvalidArgument;
    // memmove also defines behavior for an in-process overlapping source view.
    // Uninitialized storage is never exposed by HAL until every byte arrives.
    std::memmove(bytes_ + offset, bytes, count);
    return Error::None;
}
void CpuBuffer::reset() noexcept {
    if (!bytes_) return;
    delete[] bytes_;
    client_->release(size_); process_->release(size_);
    bytes_ = nullptr; size_ = 0; client_ = nullptr; process_ = nullptr;
}
OwnerStatus cooperativeOwnerStatus() noexcept { return {}; }
Error requireOwner(std::uint32_t capabilities) noexcept {
    if (!capabilities || (capabilities & ~RequiredOwnerCapabilities)) return Error::InvalidArgument;
    return Error::OwnerUnavailable;
}
const char* errorName(Error error) noexcept {
    switch (error) {
        case Error::None: return "ok";
        case Error::InvalidArgument: return "invalid_argument";
        case Error::Overflow: return "arithmetic_overflow";
        case Error::BudgetExceeded: return "cpu_budget_exceeded";
        case Error::AllocationFailed: return "cpu_allocation_failed";
        case Error::WrongState: return "wrong_state";
        case Error::UnsupportedDomain: return "unsupported_execution_domain";
        case Error::OwnerUnavailable: return "no_authorized_gpu_owner_interface";
        case Error::UnsupportedLayout: return "unsupported_resource_layout";
    }
    return "unknown_kpi_error";
}
} // namespace imb::kpi
