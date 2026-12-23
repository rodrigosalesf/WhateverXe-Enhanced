// wexbridge_firstlight.mm - NEXUS First Light: a real GPU operation through the owner contract.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// This tool binds the Metal backend to the production owner contract and runs a real,
// deterministic transformation on the physical GPU: the owner service admits the job,
// resolves both resources to owner storage, and the backend executes it through the
// owner's own Metal driver -- the same driver Metal clients use for the desktop. Nothing
// here writes a register, maps MMIO, or submits an engine command stream, and the bridge
// never becomes a second owner of the PCI device.
//
// Evidence discipline, stated in the trace itself:
//   * path            = "metal-compute": the Apple driver dispatches; the bridge coordinates.
//   * hardwareDispatch= 0: this backend submits no engine command stream of its own. The
//     flag keeps meaning what it always meant, so a later engine-backed backend cannot be
//     confused with this one.
//   * every stage reports the CPU reference result, the byte-exact comparison against what
//     the GPU produced, and an identity control (the GPU output must NOT equal the input,
//     otherwise the comparison would prove nothing).
//   * GPU timings come from the command buffer's own GPUStartTime/GPUEndTime, not from wall
//     clock around a blocking wait.
//
// Exit code 0 only when every stage matches its independent reference and every control
// behaves. Any deviation exits non-zero; there is no CPU fallback path to hide behind.

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <IOKit/IOKitLib.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

#include "../Core/WexBridgeOwnerService.hpp"

namespace WB = WexBridge;

namespace {

// ---------------------------------------------------------------------------------------------
// Metal backend bound to the owner contract
// ---------------------------------------------------------------------------------------------

// One owner allocation. The GPU operates directly on these bytes: Metal wraps them with
// newBufferWithBytesNoCopy, so the pointer the owner handed out is the memory the shader
// reads and writes -- there is no staging copy that could make a CPU fallback look like GPU
// work.
struct OwnerAllocation {
    void *pointer;
    uint64_t bytes;
};

// Alignment the owner allocations must satisfy for Metal to wrap them without a copy.
constexpr uint64_t kAllocationAlign = 16384ull;
constexpr uint64_t kCommandTimeoutNs = 5000000000ull;  // 5 s, per dispatch

struct MetalBackend {
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLComputePipelineState> pipeline;
    uint64_t dispatches;
    uint64_t bytesExecuted;
    double gpuMs;
    uint32_t timedOut;
    uint32_t deviceErrors;
    OwnerAllocation allocations[WB::MaxResources * 2];
};

void *metalAllocate(void *context, uint64_t bytes) {
    MetalBackend *backend = static_cast<MetalBackend *>(context);
    if (!backend || !bytes || bytes > WB::OwnerMaxBlockBytes) return nullptr;
    const uint64_t rounded = (bytes + kAllocationAlign - 1) & ~(kAllocationAlign - 1);
    void *pointer = nullptr;
    if (posix_memalign(&pointer, kAllocationAlign, rounded) != 0 || !pointer) return nullptr;
    std::memset(pointer, 0, rounded);
    for (OwnerAllocation &slot : backend->allocations) {
        if (slot.pointer) continue;
        slot.pointer = pointer;
        slot.bytes = rounded;
        return pointer;
    }
    std::free(pointer);
    return nullptr;
}

void metalRelease(void *context, void *pointer, uint64_t bytes) {
    MetalBackend *backend = static_cast<MetalBackend *>(context);
    (void)bytes;
    if (!backend || !pointer) return;
    for (OwnerAllocation &slot : backend->allocations) {
        if (slot.pointer != pointer) continue;
        slot.pointer = nullptr;
        slot.bytes = 0;
        break;
    }
    std::free(pointer);
}

// Transform constant shared by the shader and the reference. It is a fixed part of the
// operation, not a runtime parameter: a value the CPU could not predict would make the
// comparison meaningless, and a value the shader derives from bridge state would couple the
// verification to the thing being verified.
constexpr uint32_t kTransformBias = 0x0100u;

// The same transform the shader applies, written independently in C++ so the comparison is
// against a reference the GPU code cannot influence.
inline uint8_t referenceByte(uint8_t value, uint32_t index) {
    const uint32_t mixed = (static_cast<uint32_t>(value) * 31u) + kTransformBias + index;
    return static_cast<uint8_t>((mixed ^ 0x5Au) & 0xFFu);
}

WB::Status metalExecute(void *context, const WB::OwnerBackendJob &job) {
    MetalBackend *backend = static_cast<MetalBackend *>(context);
    if (!backend || !job.src || !job.dst || !job.bytes) return WB::Status::InvalidArgument;
    if (job.bytes > WB::MaxJobBytes) return WB::Status::OutOfBounds;

    // A job names a range inside owner storage, so both pointers may sit at an offset into a
    // larger allocation. Metal wraps the whole allocation without copying and the shader is
    // given the interior offset, so the GPU still operates on the owner's own bytes and
    // nothing is staged through a copy that a CPU fallback could hide in.
    const OwnerAllocation *srcBase = nullptr;
    const OwnerAllocation *dstBase = nullptr;
    for (const OwnerAllocation &slot : backend->allocations) {
        if (!slot.pointer) continue;
        const uintptr_t start = reinterpret_cast<uintptr_t>(slot.pointer);
        const uintptr_t srcAt = reinterpret_cast<uintptr_t>(job.src);
        const uintptr_t dstAt = reinterpret_cast<uintptr_t>(job.dst);
        if (!srcBase && srcAt >= start && srcAt + job.bytes <= start + slot.bytes) srcBase = &slot;
        if (!dstBase && dstAt >= start && dstAt + job.bytes <= start + slot.bytes) dstBase = &slot;
    }
    if (!srcBase || !dstBase) return WB::Status::NotSupported;
    const uint64_t srcOffset = reinterpret_cast<uintptr_t>(job.src) -
                               reinterpret_cast<uintptr_t>(srcBase->pointer);
    const uint64_t dstOffset = reinterpret_cast<uintptr_t>(job.dst) -
                               reinterpret_cast<uintptr_t>(dstBase->pointer);

    @autoreleasepool {
        id<MTLBuffer> src = [backend->device newBufferWithBytesNoCopy:srcBase->pointer
                                                               length:srcBase->bytes
                                                              options:MTLResourceStorageModeShared
                                                          deallocator:nil];
        id<MTLBuffer> dst = [backend->device newBufferWithBytesNoCopy:dstBase->pointer
                                                               length:dstBase->bytes
                                                              options:MTLResourceStorageModeShared
                                                          deallocator:nil];
        if (!src || !dst) return WB::Status::DeviceLost;

        uint32_t count = job.bytes;
        uint32_t bias = kTransformBias;
        id<MTLCommandBuffer> command = [backend->queue commandBuffer];
        id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
        if (!command || !encoder) return WB::Status::DeviceLost;
        [encoder setComputePipelineState:backend->pipeline];
        [encoder setBuffer:src offset:static_cast<NSUInteger>(srcOffset) atIndex:0];
        [encoder setBuffer:dst offset:static_cast<NSUInteger>(dstOffset) atIndex:1];
        [encoder setBytes:&count length:sizeof(count) atIndex:2];
        [encoder setBytes:&bias length:sizeof(bias) atIndex:3];
        const NSUInteger width = backend->pipeline.threadExecutionWidth;
        const NSUInteger perGroup = backend->pipeline.maxTotalThreadsPerThreadgroup;
        NSUInteger threads = width;
        while (threads * 2 <= perGroup && threads * 2 <= 256) threads *= 2;
        const NSUInteger groups = (count + threads - 1) / threads;
        [encoder dispatchThreadgroups:MTLSizeMake(groups, 1, 1)
                threadsPerThreadgroup:MTLSizeMake(threads, 1, 1)];
        [encoder endEncoding];

        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        [command addCompletedHandler:^(id<MTLCommandBuffer> buffer) {
            (void)buffer;
            dispatch_semaphore_signal(done);
        }];
        [command commit];
        const dispatch_time_t deadline = dispatch_time(DISPATCH_TIME_NOW, kCommandTimeoutNs);
        if (dispatch_semaphore_wait(done, deadline) != 0) {
            backend->timedOut++;
            return WB::Status::Timeout;
        }
        if (command.status == MTLCommandBufferStatusError || command.error) {
            backend->deviceErrors++;
            return WB::Status::DeviceLost;
        }
        backend->dispatches++;
        backend->bytesExecuted += job.bytes;
        if (command.GPUEndTime > command.GPUStartTime)
            backend->gpuMs += (command.GPUEndTime - command.GPUStartTime) * 1000.0;
    }
    return WB::Status::Ok;
}

const WB::OwnerBackend kMetalOwnerBackend = {
    "metal-compute", 0u, metalExecute, metalAllocate, metalRelease
};

// The one shader. Kept inline so the tool needs no separate .metallib next to it, and so the
// exact source that ran is visible in review.
const char *kShaderSource = R"MSL(
#include <metal_stdlib>
using namespace metal;

kernel void wex_first_light(device const uchar *src [[buffer(0)]],
                            device uchar *dst [[buffer(1)]],
                            constant uint &count [[buffer(2)]],
                            constant uint &bias [[buffer(3)]],
                            uint gid [[thread_position_in_grid]])
{
    if (gid >= count) return;
    uint mixed = (uint(src[gid]) * 31u) + bias + gid;
    dst[gid] = uchar((mixed ^ 0x5Au) & 0xFFu);
}
)MSL";

// ---------------------------------------------------------------------------------------------
// Device identity
// ---------------------------------------------------------------------------------------------

// Metal reports the registry ID of the device it will execute on. Matching it against the
// kernel object the Apple graphics stack published is what turns "some Metal device" into
// "the Intel accelerator WhateverXe and AppleIntelTGLGraphics own": the compute ran on the
// same object the desktop uses.
struct AcceleratorIdentity {
    uint64_t entryID;
    bool found;
    bool matches;
    char path[512];
};

AcceleratorIdentity lookupAccelerator(uint64_t registryID) {
    AcceleratorIdentity out {};
    CFMutableDictionaryRef match = IOServiceMatching("IOAccelerator");
    if (!match) return out;
    io_iterator_t iterator = 0;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, match, &iterator) != KERN_SUCCESS)
        return out;
    io_object_t entry = 0;
    while ((entry = IOIteratorNext(iterator))) {
        uint64_t entryID = 0;
        if (IORegistryEntryGetRegistryEntryID(entry, &entryID) == KERN_SUCCESS) {
            if (!out.found) {
                out.found = true;
                out.entryID = entryID;
            }
            if (entryID == registryID) {
                out.matches = true;
                out.entryID = entryID;
                IORegistryEntryGetPath(entry, kIOServicePlane, out.path);
                IOObjectRelease(entry);
                break;
            }
        }
        IOObjectRelease(entry);
    }
    IOObjectRelease(iterator);
    return out;
}

// ---------------------------------------------------------------------------------------------
// Device + operation driver
// ---------------------------------------------------------------------------------------------

WB::DeviceInfo acerDevice() {
    WB::DeviceInfo d {};
    d.vendorId = 0x8086;
    d.deviceId = 0x46A3;
    d.revision = 0x0C;
    d.subsystemVendor = 0x1025;
    d.subsystemId = 0x1616;
    d.family = WB::FamilyAlderLakeP;
    d.display = WB::DisplayXeLPD;
    d.gt = WB::GtAdlpMobile;
    d.bar0Bytes = 16u * 1024 * 1024;
    return d;
}

uint64_t nowNs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<uint64_t>(ts.tv_nsec);
}

// Deterministic input: a fixed LCG, so every run feeds the GPU the same bytes.
uint8_t patternByte(uint64_t index, uint32_t seed) {
    uint32_t x = static_cast<uint32_t>(index) * 2654435761u + seed;
    x ^= x >> 13;
    x *= 1274126177u;
    return static_cast<uint8_t>(x >> 24);
}

struct StageResult {
    const char *label;
    uint64_t bytes;
    uint32_t jobs;
    uint64_t uploadNs;
    uint64_t executeNs;
    uint64_t downloadNs;
    uint64_t cpuReferenceNs;
    uint64_t gpuNs;
    uint64_t mismatches;
    uint64_t identitySame;      // bytes where the output equals the input (must be < bytes)
    uint64_t ownerLiveBytes;
    bool passed;
};

WB::OwnerRequest makeRequest(uint32_t op, uint32_t client) {
    return WB::ownerMakeRequest(op, client);
}

// Runs one full stage through the production contract. Returns false if any step refuses.
bool runStage(WB::OwnerService &service, uint32_t client, MetalBackend &backend,
              const char *label, uint64_t bytes, uint32_t seed, StageResult &out,
              bool deliberateMismatch = false) {
    out = StageResult {};
    out.label = label;
    out.bytes = bytes;

    uint32_t context = 0, src = 0, dst = 0, fence = 0;
    auto create = [&](uint32_t kind, uint64_t size, uint32_t engines) -> uint32_t {
        WB::OwnerRequest req = makeRequest(WB::OwnerCreateResource, client);
        req.args.create.kind = kind;
        req.args.create.sizeBytes = size;
        req.args.create.engines = engines;
        WB::OwnerResponse res {};
        if (WB::ownerHandle(service, req, res, nowNs()) != WB::Status::Ok) return 0;
        return res.handle;
    };
    context = create(static_cast<uint32_t>(WB::ResourceKind::Context), 0, WB::EngineBCS);
    src = create(static_cast<uint32_t>(WB::ResourceKind::Buffer), bytes, 0);
    dst = create(static_cast<uint32_t>(WB::ResourceKind::Buffer), bytes, 0);
    fence = create(static_cast<uint32_t>(WB::ResourceKind::Fence), 0, 0);
    if (!context || !src || !dst || !fence) {
        std::fprintf(stderr, "firstlight: %s create failed (context=%u src=%u dst=%u fence=%u)\n",
                     label, context, src, dst, fence);
        return false;
    }

    bool ok = true;

    // Upload: the contract's own path, chunked to OwnerMaxPayload per call.
    const uint64_t uploadStart = nowNs();
    for (uint64_t offset = 0; ok && offset < bytes; offset += WB::OwnerMaxPayload) {
        const uint64_t chunk = (bytes - offset < WB::OwnerMaxPayload) ? (bytes - offset)
                                                                     : WB::OwnerMaxPayload;
        WB::OwnerRequest req = makeRequest(WB::OwnerUpload, client);
        req.args.io.resource = src;
        req.args.io.offset = offset;
        req.args.io.bytes = chunk;
        req.payloadBytes = static_cast<uint32_t>(chunk);
        for (uint64_t i = 0; i < chunk; ++i)
            req.payload[i] = patternByte(offset + i, seed);
        WB::OwnerResponse res {};
        const WB::Status st = WB::ownerHandle(service, req, res, nowNs());
        if (st != WB::Status::Ok) {
            std::fprintf(stderr, "firstlight: %s upload at %llu failed: %s\n", label,
                         static_cast<unsigned long long>(offset), WB::statusName(st));
            ok = false;
        }
    }
    out.uploadNs = nowNs() - uploadStart;

    // Execute: one admitted job per MaxJobBytes window, each fenced.
    const uint64_t executeStart = nowNs();
    uint64_t fenceValue = 0;
    for (uint64_t offset = 0; ok && offset < bytes; offset += WB::MaxJobBytes) {
        const uint64_t chunk = (bytes - offset < WB::MaxJobBytes) ? (bytes - offset)
                                                                 : WB::MaxJobBytes;
        WB::OwnerRequest req = makeRequest(WB::OwnerSubmit, client);
        req.args.submit.context = context;
        req.args.submit.engine = WB::EngineBCS;
        req.args.submit.srcResource = src;
        req.args.submit.dstResource = dst;
        req.args.submit.fence = fence;
        req.args.submit.srcOffset = offset;
        req.args.submit.dstOffset = offset;
        req.args.submit.srcBytes = chunk;
        req.args.submit.dstBytes = chunk;
        req.args.submit.timeoutMs = WB::DefaultTimeoutMs;
        req.args.submit.fenceValue = ++fenceValue;
        WB::OwnerResponse res {};
        WB::Status st = WB::ownerHandle(service, req, res, nowNs());
        if (st != WB::Status::Ok) {
            std::fprintf(stderr, "firstlight: %s submit at %llu failed: %s\n", label,
                         static_cast<unsigned long long>(offset), WB::statusName(st));
            ok = false;
            break;
        }

        req = makeRequest(WB::OwnerPump, client);
        req.args.pump.engine = WB::EngineBCS;
        st = WB::ownerHandle(service, req, res, nowNs());
        if (st != WB::Status::Ok) {
            std::fprintf(stderr, "firstlight: %s pump at %llu failed: %s\n", label,
                         static_cast<unsigned long long>(offset), WB::statusName(st));
            ok = false;
            break;
        }

        req = makeRequest(WB::OwnerWaitFence, client);
        req.args.fence.resource = fence;
        req.args.fence.value = fenceValue;
        st = WB::ownerHandle(service, req, res, nowNs());
        if (st != WB::Status::Ok) {
            std::fprintf(stderr, "firstlight: %s fence wait at %llu failed: %s\n", label,
                         static_cast<unsigned long long>(offset), WB::statusName(st));
            ok = false;
            break;
        }
        out.jobs++;
    }
    out.executeNs = nowNs() - executeStart;

    // Independent reference, computed before the download so nothing here can be influenced by
    // what the GPU produced.
    const uint64_t cpuStart = nowNs();
    std::vector<uint8_t> reference(static_cast<size_t>(bytes));
    std::vector<uint8_t> input(static_cast<size_t>(bytes));
    for (uint64_t i = 0; i < bytes; ++i) {
        input[static_cast<size_t>(i)] = patternByte(i, seed);
        const uint8_t expected = referenceByte(input[static_cast<size_t>(i)],
                                               static_cast<uint32_t>(i));
        // The control stage inverts the expectation on purpose: it must be rejected, and a
        // control that passes would mean the comparison itself is vacuous.
        reference[static_cast<size_t>(i)] = deliberateMismatch
            ? static_cast<uint8_t>(expected ^ 0xFFu) : expected;
    }
    out.cpuReferenceNs = nowNs() - cpuStart;

    // Download and compare byte for byte.
    const uint64_t downloadStart = nowNs();
    uint64_t position = 0;
    for (uint64_t offset = 0; ok && offset < bytes; offset += WB::OwnerMaxPayload) {
        const uint64_t chunk = (bytes - offset < WB::OwnerMaxPayload) ? (bytes - offset)
                                                                     : WB::OwnerMaxPayload;
        WB::OwnerRequest req = makeRequest(WB::OwnerDownload, client);
        req.args.io.resource = dst;
        req.args.io.offset = offset;
        req.args.io.bytes = chunk;
        WB::OwnerResponse res {};
        if (WB::ownerHandle(service, req, res, nowNs()) != WB::Status::Ok) { ok = false; break; }
        if (res.payloadBytes != chunk) { ok = false; break; }
        for (uint64_t i = 0; i < chunk; ++i) {
            const uint8_t got = res.payload[i];
            const size_t index = static_cast<size_t>(offset + i);
            if (got != reference[index]) out.mismatches++;
            if (got == input[index]) out.identitySame++;
        }
        position += chunk;
    }
    out.downloadNs = nowNs() - downloadStart;
    if (position != bytes) ok = false;
    out.gpuNs = static_cast<uint64_t>(backend.gpuMs * 1e6);

    // Release everything the stage allocated.
    auto releaseResource = [&](uint32_t resource) {
        if (!resource) return;
        WB::OwnerRequest req = makeRequest(WB::OwnerReleaseResource, client);
        req.args.io.resource = resource;
        WB::OwnerResponse res {};
        (void)WB::ownerHandle(service, req, res, nowNs());
    };
    releaseResource(context);
    releaseResource(src);
    releaseResource(dst);
    releaseResource(fence);

    uint64_t live = 0;
    for (const OwnerAllocation &slot : backend.allocations)
        if (slot.pointer) live += slot.bytes;
    out.ownerLiveBytes = live;

    if (deliberateMismatch)
        out.passed = ok && out.mismatches == bytes && live == 0;
    else
        out.passed = ok && out.mismatches == 0 && out.identitySame < bytes && live == 0;
    return out.passed;
}

void printStage(const StageResult &stage) {
    // Trailing comma on purpose: the close entry is always printed after the stages.
    std::printf("    {\"stage\": \"%s\", \"bytes\": %llu, \"jobs\": %u, "
                "\"uploadMs\": %.3f, \"executeMs\": %.3f, \"gpuMs\": %.3f, \"downloadMs\": %.3f, "
                "\"cpuReferenceMs\": %.3f, \"mismatches\": %llu, \"identityBytes\": %llu, "
                "\"ownerLiveBytes\": %llu, \"result\": \"%s\"},\n",
                stage.label,
                static_cast<unsigned long long>(stage.bytes), stage.jobs,
                stage.uploadNs / 1e6, stage.executeNs / 1e6, stage.gpuNs / 1e6,
                stage.downloadNs / 1e6, stage.cpuReferenceNs / 1e6,
                static_cast<unsigned long long>(stage.mismatches),
                static_cast<unsigned long long>(stage.identitySame),
                static_cast<unsigned long long>(stage.ownerLiveBytes),
                stage.passed ? "pass" : "fail");
}

}  // namespace

int main(int argc, char **argv) {
    uint32_t seed = 0x1234u;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc)
            seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else {
            std::fprintf(stderr, "usage: %s [--seed N]\n", argv[0]);
            return 2;
        }
    }

    @autoreleasepool {
        MetalBackend backend {};
        backend.device = MTLCreateSystemDefaultDevice();
        if (!backend.device) {
            std::printf("{\"tool\": \"wexbridge firstlight\", \"result\": \"skipped\", "
                        "\"reason\": \"no-metal-device\"}\n");
            return 3;
        }
        NSError *error = nil;
        id<MTLLibrary> library =
            [backend.device newLibraryWithSource:[NSString stringWithUTF8String:kShaderSource]
                                         options:nil
                                           error:&error];
        if (!library) {
            std::printf("{\"tool\": \"wexbridge firstlight\", \"result\": \"fail\", "
                        "\"reason\": \"shader-compile\", \"detail\": \"%s\"}\n",
                        error ? [[error description] UTF8String] : "unknown");
            return 1;
        }
        id<MTLFunction> function = [library newFunctionWithName:@"wex_first_light"];
        backend.pipeline = function
            ? [backend.device newComputePipelineStateWithFunction:function error:&error]
            : nil;
        backend.queue = [backend.device newCommandQueue];
        if (!backend.pipeline || !backend.queue) {
            std::printf("{\"tool\": \"wexbridge firstlight\", \"result\": \"fail\", "
                        "\"reason\": \"pipeline\"}\n");
            return 1;
        }

        const AcceleratorIdentity accelerator = lookupAccelerator(backend.device.registryID);

        WB::OwnerService service {};
        const WB::Status initStatus = WB::ownerInit(service, acerDevice(), true,
                                                    &kMetalOwnerBackend, &backend, 1000);
        if (initStatus != WB::Status::Ok) {
            std::printf("{\"tool\": \"wexbridge firstlight\", \"result\": \"fail\", "
                        "\"reason\": \"owner-init\", \"status\": \"%s\"}\n",
                        WB::statusName(initStatus));
            return 1;
        }

        WB::OwnerRequest req = makeRequest(WB::OwnerOpen, 0);
        req.args.open.features = WB::FeatureBase;
        req.args.open.engines = WB::EngineBCS;
        WB::OwnerResponse res {};
        if (WB::ownerHandle(service, req, res, nowNs()) != WB::Status::Ok || !res.handle) {
            std::printf("{\"tool\": \"wexbridge firstlight\", \"result\": \"fail\", "
                        "\"reason\": \"owner-open\"}\n");
            return 1;
        }
        const uint32_t client = res.handle;

        std::printf("{\n");
        std::printf("  \"tool\": \"wexbridge firstlight\",\n");
        std::printf("  \"executionPath\": \"metal-compute\",\n");
        std::printf("  \"device\": {\"name\": \"%s\", \"registryID\": %llu, "
                    "\"unifiedMemory\": %s, \"lowPower\": %s, \"headless\": %s},\n",
                    [[backend.device name] UTF8String],
                    static_cast<unsigned long long>(backend.device.registryID),
                    backend.device.hasUnifiedMemory ? "true" : "false",
                    backend.device.isLowPower ? "true" : "false",
                    backend.device.isHeadless ? "true" : "false");
        std::printf("  \"accelerator\": {\"found\": %s, \"matchesMetalDevice\": %s, "
                    "\"entryID\": %llu, \"path\": \"%s\"},\n",
                    accelerator.found ? "true" : "false",
                    accelerator.matches ? "true" : "false",
                    static_cast<unsigned long long>(accelerator.entryID),
                    accelerator.path);
        std::printf("  \"backend\": {\"name\": \"%s\", \"hardwareDispatch\": %u, "
                    "\"note\": \"owner driver dispatches; the bridge submits no engine command stream\"},\n",
                    kMetalOwnerBackend.name, kMetalOwnerBackend.hardwareDispatch);
        std::printf("  \"seed\": %u,\n", seed);
        std::printf("  \"stages\": [\n");

        const uint64_t stageSizes[] = { 4096ull, WB::MaxJobBytes, 16ull * WB::MaxJobBytes };
        StageResult stages[3] {};
        bool allPassed = true;
        for (size_t i = 0; i < 3; ++i) {
            const bool ok = runStage(service, client, backend, i == 0 ? "4KiB"
                                   : (i == 1 ? "64KiB" : "1MiB"),
                                   stageSizes[i], seed, stages[i]);
            printStage(stages[i]);
            if (!ok) allPassed = false;
        }

        // Repeatability: the 64 KiB stage again, same seed, must reproduce byte for byte.
        StageResult repeat {};
        const bool repeatOk = runStage(service, client, backend, "64KiB-repeat",
                                       WB::MaxJobBytes, seed, repeat);
        printStage(repeat);
        const bool reproducible = repeatOk && repeat.mismatches == 0 &&
                                  repeat.jobs == stages[1].jobs;
        if (!reproducible) allPassed = false;

        // Negative control: the same GPU work compared against a deliberately wrong
        // expectation must be rejected byte for byte. Without this, "0 mismatches" would only
        // prove that the comparison loop ran, not that it can fail.
        StageResult control {};
        const bool controlOk = runStage(service, client, backend, "4KiB-control", 4096, seed,
                                        control, true);
        printStage(control);
        if (!controlOk) allPassed = false;

        req = makeRequest(WB::OwnerClose, client);
        const WB::Status closeStatus = WB::ownerHandle(service, req, res, nowNs());
        uint64_t live = 0;
        for (const OwnerAllocation &slot : backend.allocations)
            if (slot.pointer) live += slot.bytes;
        WB::ownerShutdown(service);
        if (closeStatus != WB::Status::Ok || live != 0) allPassed = false;

        std::printf("    {\"stage\": \"close\", \"status\": \"%s\", \"ownerLiveBytes\": %llu}\n",
                    WB::statusName(closeStatus), static_cast<unsigned long long>(live));
        std::printf("  ],\n");
        std::printf("  \"dispatches\": %llu, \"bytesExecuted\": %llu, \"gpuMsTotal\": %.3f, "
                    "\"timedOut\": %u, \"deviceErrors\": %u,\n",
                    static_cast<unsigned long long>(backend.dispatches),
                    static_cast<unsigned long long>(backend.bytesExecuted),
                    backend.gpuMs, backend.timedOut, backend.deviceErrors);
        std::printf("  \"reproducible\": %s,\n", reproducible ? "true" : "false");
        std::printf("  \"acceleratorMatched\": %s,\n", accelerator.matches ? "true" : "false");
        if (!accelerator.matches) allPassed = false;
        std::printf("  \"result\": \"%s\"\n}\n", allPassed ? "pass" : "fail");
        return allPassed ? 0 : 1;
    }
}
