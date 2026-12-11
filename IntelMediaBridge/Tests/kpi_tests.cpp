// SPDX-License-Identifier: BSD-3-Clause
// Actual CPU resource/production Surface contracts. No modeled GPU completion.
#include <DarwinMediaKPI/MediaResources.hpp>
#include <IntelMediaSurface/Surface.hpp>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <utility>

using namespace imb::kpi;
int main() {
    std::uint64_t value = 23;
    assert(!checkedAdd(UINT64_MAX, 1, value) && value == 23);
    assert(!checkedMultiply(UINT64_MAX, 2, value) && value == 23);
    assert(!checkedAlign(UINT64_MAX, 64, value) && value == 23);
    assert(!checkedAlign(1, 3, value) && value == 23);
    assert(checkedAlign(4097, 4096, value) && value == 8192);
    ByteBudget client(16), process(32), otherClient(32);
    CpuBuffer first, second;
    assert(first.allocate(16, client, process) == Error::None);
    assert(client.used() == 16 && process.used() == 16);
    assert(second.allocate(1, client, process) == Error::BudgetExceeded);
    assert(first.allocate(1, client, process) == Error::WrongState);
    assert(second.allocate(17, otherClient, process) == Error::BudgetExceeded);
    assert(otherClient.used() == 0 && process.used() == 16); // pair rollback
    const std::uint8_t input[] = {1, 2, 3, 4};
    assert(first.write(12, input, sizeof(input)) == Error::None);
    assert(first.write(13, input, sizeof(input)) == Error::InvalidArgument);
    assert(std::memcmp(first.data() + 12, input, sizeof(input)) == 0);
    second = std::move(first);
    assert(!first && second.size() == 16 && process.used() == 16);
    second.reset(); second.reset();
    assert(!client.used() && !process.used());
    assert(second.allocate(0, client, process) == Error::InvalidArgument);
    assert(second.allocate(1, client, client) == Error::InvalidArgument);
    // Independent clients reserve a shared capacity concurrently, hold it until
    // all attempted allocations finish, then release it. No ordering is assumed.
    ByteBudget shared(4096);
    std::atomic<unsigned> attempted{0}, admitted{0};
    std::atomic<bool> release{false};
    std::thread workers[8];
    for (auto& worker : workers) worker = std::thread([&] {
        ByteBudget own(1024);
        CpuBuffer buffer;
        const auto result = buffer.allocate(1024, own, shared);
        assert(result == Error::None || result == Error::BudgetExceeded);
        if (result == Error::None) ++admitted;
        ++attempted;
        while (!release.load()) std::this_thread::yield();
    });
    while (attempted.load() != 8) std::this_thread::yield();
    assert(admitted.load() == 4 && shared.used() == 4096);
    release.store(true);
    for (auto& worker : workers) worker.join();
    assert(shared.used() == 0);

    // Independently executed unmodified GetVp9BufferSize at pinned iHD 26.3.5,
    // 30x17 64px superblocks, YUV420; no GPU/MOS allocation in this oracle.
    const std::uint64_t expected[2][Vp9ScratchCount] = {
        {34560,34560,18496,9600,9600,5440,293760,293760,32640,1920,1920},
        {69120,69120,36992,9600,9600,5440,293760,293760,32640,1920,1920},
    };
    for (unsigned depth = 0; depth != 2; ++depth) {
        Vp9ScratchPlan plan{};
        assert(planVp9Scratch(1920, 1080, depth ? 10u : 8u, plan) == Error::None);
        assert(plan.widthInSuperblocks == 30 && plan.heightInSuperblocks == 17);
        for (std::size_t i = 0; i != Vp9ScratchCount; ++i) assert(plan.bytes[i] == expected[depth][i]);
        assert(plan.totalBytes == (depth ? 823872u : 736256u));
        const auto before = plan;
        assert(planVp9Scratch(UINT32_MAX, 1080, 8, plan) == Error::InvalidArgument);
        assert(std::memcmp(&before, &plan, sizeof(plan)) == 0);
        assert(planVp9Scratch(1920, 1080, 12, plan) == Error::InvalidArgument);
    }
    Av1TemporalPlan temporal{};
    // Selected iHD AVP segments: 510 SB64, or 135 SB128 at 1920x1080.
    assert(planAv1Temporal(1920, 1080, false, temporal) == Error::None);
    assert(temporal.segmentIdBytes == 65280 && temporal.motionVectorBytes == 130560);
    assert(planAv1Temporal(1920, 1080, true, temporal) == Error::None);
    assert(temporal.segmentIdBytes == 69120 && temporal.motionVectorBytes == 138240);
    LinearImageInfo image{};
    image.width = 5; image.height = 3;
    image.pitch[0] = 8; image.pitch[1] = 8;
    image.storage[0] = 24; image.storage[1] = 16;
    image.offset[1] = 32; image.allocationBytes = 48;
    assert(validateLinearImage(image) == Error::None);
    image.memory = MemoryKind::NativeSurface;
    assert(validateLinearImage(image) == Error::None);
    image.memory = MemoryKind::OwnerGpu;
    assert(validateLinearImage(image) == Error::OwnerUnavailable);
    image.memory = MemoryKind::CpuVirtual;
    image.offset[1] = 23;
    assert(validateLinearImage(image) == Error::UnsupportedLayout);
    image.offset[1] = 32; image.pitch[1] = UINT64_MAX;
    assert(validateLinearImage(image) == Error::Overflow);
    // Existing Surface producer and validator both consume KPI arithmetic/layout.
    imb::surface::Layout surface{};
    assert(imb::surface::makeLinearLayout(imb::surface::PixelFormat::P010, 1920, 1080, 1, 1, surface) == imb::surface::Error::None);
    assert(surface.allocationBytes == 6220800 && surface.planes[1].offset == 4147200);
    surface.planes[1].offset = 0;
    assert(imb::surface::validateLayout(surface) == imb::surface::Error::InvalidLayout);
    const auto owner = cooperativeOwnerStatus();
    assert(owner.version == 1 && owner.vendor == 0x8086 && owner.device == 0x46a3);
    assert(owner.available == 0 && owner.missing == RequiredOwnerCapabilities);
    assert(requireOwner(CompletionFence | BoundedWait) == Error::OwnerUnavailable);
    assert(requireOwner(0) == Error::InvalidArgument);
    std::puts("DarwinMediaKPI CPU resources, concurrent quotas, source-oracle sizing and linear surface contracts passed; owner execution unavailable.");
}
