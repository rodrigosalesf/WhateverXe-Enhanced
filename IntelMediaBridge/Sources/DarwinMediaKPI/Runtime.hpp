// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace imb::kpi {

constexpr std::uint32_t ContractVersion = 1;
enum class Domain : std::uint32_t { UserProcess = 1, DriverKitProcess = 2, Kernel = 3 };
enum class MemoryKind : std::uint32_t { CpuVirtual = 1, NativeSurface = 2, OwnerGpu = 3 };
enum class Error : std::uint32_t {
    None, InvalidArgument, Overflow, BudgetExceeded, AllocationFailed, WrongState,
    UnsupportedDomain, OwnerUnavailable, UnsupportedLayout,
};
const char* errorName(Error error) noexcept;
Domain executionDomain() noexcept;
bool checkedAdd(std::uint64_t a, std::uint64_t b, std::uint64_t& value) noexcept;
bool checkedMultiply(std::uint64_t a, std::uint64_t b, std::uint64_t& value) noexcept;
bool checkedAlign(std::uint64_t value, std::uint32_t alignment,
                  std::uint64_t& output) noexcept;

// CPU allocation accounting. Relaxed atomics reserve capacity only; they do not
// publish buffer contents and are NOT a GPU fence or cache-coherency operation.
// The budget outlives every buffer charged to it. No public release operation:
// only a successfully allocated CpuBuffer can return its reservation.
class ByteBudget final {
public:
    explicit ByteBudget(std::uint64_t limit) noexcept : limit_(limit) {}
    ByteBudget(const ByteBudget&) = delete;
    ByteBudget& operator=(const ByteBudget&) = delete;
    std::uint64_t used() const noexcept { return used_.load(std::memory_order_relaxed); }
    std::uint64_t limit() const noexcept { return limit_; }
private:
    friend class CpuBuffer;
    bool reserve(std::uint64_t bytes) noexcept;
    void release(std::uint64_t bytes) noexcept;
    const std::uint64_t limit_;
    std::atomic<std::uint64_t> used_{0};
};

// MOS-style host allocation/lifetime adapter, deliberately distinct from
// MOS_RESOURCE/GEM/IOSurface. It has no physical address, DMA or GPU address.
// The owning serial queue controls read/write access. Independent buffers can
// reserve the same budgets concurrently. Moves transfer all accounting once.
class CpuBuffer final {
public:
    CpuBuffer() noexcept = default;
    ~CpuBuffer() noexcept { reset(); }
    CpuBuffer(const CpuBuffer&) = delete;
    CpuBuffer& operator=(const CpuBuffer&) = delete;
    CpuBuffer(CpuBuffer&& other) noexcept;
    CpuBuffer& operator=(CpuBuffer&& other) noexcept;
    Error allocate(std::size_t bytes, ByteBudget& client, ByteBudget& process) noexcept;
    Error write(std::size_t offset, const void* bytes, std::size_t count) noexcept;
    void reset() noexcept;
    const std::uint8_t* data() const noexcept { return bytes_; }
    std::size_t size() const noexcept { return size_; }
    explicit operator bool() const noexcept { return bytes_ != nullptr; }
    static constexpr MemoryKind memoryKind() noexcept { return MemoryKind::CpuVirtual; }
private:
    std::uint8_t* bytes_{};
    std::size_t size_{};
    ByteBudget* client_{};
    ByteBudget* process_{};
};

// Specific missing obligations for an iHD backend. These are descriptive
// capability bits, never handles, permissions, callbacks or an ioctl ABI.
enum OwnerCapability : std::uint32_t {
    Context = 1u << 0, ResourceImport = 1u << 1, GpuAddressSpace = 1u << 2,
    CodecSubmission = 1u << 3, CompletionFence = 1u << 4, Coherency = 1u << 5,
    BoundedWait = 1u << 6, ResetAndPower = 1u << 7,
};
constexpr std::uint32_t RequiredOwnerCapabilities = 0xffu;
struct OwnerStatus {
    std::uint32_t version = ContractVersion;
    std::uint32_t available = 0;
    std::uint32_t missing = RequiredOwnerCapabilities;
    std::uint32_t vendor = 0x8086;
    std::uint32_t device = 0x46a3;
    Error error = Error::OwnerUnavailable;
};
// No owner endpoint has been connected. Public native compressed-frame decode
// is a separate HAL backend and must not set any of these iHD capabilities.
OwnerStatus cooperativeOwnerStatus() noexcept;
Error requireOwner(std::uint32_t capabilities) noexcept;
} // namespace imb::kpi
