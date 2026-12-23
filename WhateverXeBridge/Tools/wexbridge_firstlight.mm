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
#import <IOSurface/IOSurface.h>
#import <IOKit/IOKitLib.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <ctime>
#include <thread>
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

// A producer surface the backend imported for the owner. The backend keeps the reference and
// the geometry so release can drop the import (never free the producer's memory) and the
// execute path can address the surface as a texture.
struct OwnerSurfaceRecord {
    uint32_t surfaceID;
    IOSurfaceRef reference;
    void *pointer;
    uint64_t bytes;
    uint32_t width;
    uint32_t height;
    uint32_t rowBytes;
};

struct MetalBackend {
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLComputePipelineState> pipeline;
    id<MTLComputePipelineState> surfacePipeline;
    OwnerSurfaceRecord surfaces[4];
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
    // Imported storage belongs to the producer: the owner dropping the import must not free
    // memory it never allocated.
    for (OwnerSurfaceRecord &surface : backend->surfaces) {
        if (surface.pointer != pointer) continue;
        if (surface.reference) CFRelease(surface.reference);
        surface = OwnerSurfaceRecord {};
        return;
    }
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

    // A job whose destination is an imported surface writes into storage the producer owns,
    // so the backend addresses it as a texture on the producer's IOSurface rather than as a
    // plain buffer it allocated.
    for (const OwnerSurfaceRecord &surface : backend->surfaces) {
        if (surface.pointer != job.dst || !surface.reference) continue;
        if (job.bytes > surface.bytes) return WB::Status::OutOfBounds;
        const OwnerAllocation *source = nullptr;
        for (const OwnerAllocation &slot : backend->allocations) {
            if (!slot.pointer) continue;
            const uintptr_t start = reinterpret_cast<uintptr_t>(slot.pointer);
            const uintptr_t at = reinterpret_cast<uintptr_t>(job.src);
            if (at >= start && at + job.bytes <= start + slot.bytes) { source = &slot; break; }
        }
        if (!source || !backend->surfacePipeline) return WB::Status::NotSupported;
        @autoreleasepool {
            MTLTextureDescriptor *descriptor = [MTLTextureDescriptor
                texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                             width:surface.width
                                            height:surface.height
                                         mipmapped:NO];
            descriptor.usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead;
            descriptor.storageMode = MTLStorageModeShared;
            id<MTLTexture> texture = [backend->device newTextureWithDescriptor:descriptor
                                                                     iosurface:surface.reference
                                                                         plane:0];
            id<MTLBuffer> srcBuffer = [backend->device newBufferWithBytesNoCopy:source->pointer
                                                                        length:source->bytes
                                                                       options:MTLResourceStorageModeShared
                                                                   deallocator:nil];
            if (!texture || !srcBuffer) return WB::Status::DeviceLost;
            const uint64_t srcOffset = reinterpret_cast<uintptr_t>(job.src) -
                                       reinterpret_cast<uintptr_t>(source->pointer);
            uint32_t count = static_cast<uint32_t>(job.bytes);
            id<MTLCommandBuffer> command = [backend->queue commandBuffer];
            id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
            [encoder setComputePipelineState:backend->surfacePipeline];
            [encoder setTexture:texture atIndex:0];
            [encoder setBuffer:srcBuffer offset:static_cast<NSUInteger>(srcOffset) atIndex:0];
            [encoder setBytes:&count length:sizeof(count) atIndex:1];
            const NSUInteger threads = 16;
            [encoder dispatchThreadgroups:MTLSizeMake((surface.width + threads - 1) / threads,
                                                      (surface.height + threads - 1) / threads, 1)
                    threadsPerThreadgroup:MTLSizeMake(threads, threads, 1)];
            [encoder endEncoding];
            dispatch_semaphore_t done = dispatch_semaphore_create(0);
            [command addCompletedHandler:^(id<MTLCommandBuffer> buffer) {
                (void)buffer;
                dispatch_semaphore_signal(done);
            }];
            [command commit];
            if (dispatch_semaphore_wait(done,
                    dispatch_time(DISPATCH_TIME_NOW, kCommandTimeoutNs)) != 0) {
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

WB::Status metalImportSurface(void *context, uint64_t surfaceID, WB::OwnerSurfaceView *out) {
    MetalBackend *backend = static_cast<MetalBackend *>(context);
    if (!backend || !out || surfaceID == 0u || surfaceID > 0xFFFFFFFFull)
        return WB::Status::InvalidArgument;
    IOSurfaceRef reference = IOSurfaceLookup(static_cast<IOSurfaceID>(surfaceID));
    if (!reference) return WB::Status::NotFound;
    OwnerSurfaceRecord *slot = nullptr;
    for (OwnerSurfaceRecord &surface : backend->surfaces) {
        if (!surface.reference) { slot = &surface; break; }
    }
    void *base = IOSurfaceGetBaseAddress(reference);
    const uint64_t bytes = IOSurfaceGetAllocSize(reference);
    if (!slot || !base || !bytes) {
        CFRelease(reference);
        return slot ? WB::Status::Internal : WB::Status::QuotaExceeded;
    }
    slot->surfaceID = static_cast<uint32_t>(surfaceID);
    slot->reference = reference;
    slot->pointer = base;
    slot->bytes = bytes;
    slot->width = static_cast<uint32_t>(IOSurfaceGetWidth(reference));
    slot->height = static_cast<uint32_t>(IOSurfaceGetHeight(reference));
    slot->rowBytes = static_cast<uint32_t>(IOSurfaceGetBytesPerRow(reference));

    out->pointer = base;
    out->sizeBytes = bytes;
    out->rowBytes = slot->rowBytes;
    out->width = slot->width;
    out->height = slot->height;
    out->format = static_cast<uint32_t>(WB::SurfaceFormat::BGRA8);
    out->reserved = 0;
    return WB::Status::Ok;
}

const WB::OwnerBackend kMetalOwnerBackend = {
    "metal-compute", 0u, metalExecute, metalAllocate, metalRelease, metalImportSurface
};

// The one shader. Kept inline so the tool needs no separate .metallib next to it, and so the
// exact source that ran is visible in review.
const char *kShaderSource = R"MSL(
#include <metal_stdlib>
using namespace metal;

kernel void wex_surface_from_buffer(texture2d<float, access::write> dst [[texture(0)]],
                                    device const uchar *src [[buffer(0)]],
                                    constant uint &count [[buffer(1)]],
                                    uint2 gid [[thread_position_in_grid]])
{
    if (gid.x >= dst.get_width() || gid.y >= dst.get_height()) return;
    uint index = (gid.y * dst.get_width() + gid.x) * 4u;
    if (index + 3u >= count) return;
    // BGRA8 in memory; the texture is the same format, so the channels map straight across.
    dst.write(float4(float(src[index + 2u]) / 255.0f,
                     float(src[index + 1u]) / 255.0f,
                     float(src[index + 0u]) / 255.0f,
                     float(src[index + 3u]) / 255.0f), gid);
}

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
    const double gpuBefore = backend.gpuMs;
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
    // Per-stage GPU time: the backend accumulates across the run, so report the delta.
    out.gpuNs = static_cast<uint64_t>((backend.gpuMs - gpuBefore) * 1e6);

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


// ---------------------------------------------------------------------------------------------
// Surface stage: GPU output lands in an IOSurface the owner's layout rules accept
// ---------------------------------------------------------------------------------------------

// The bridge's surface contract is applied to the real surface before anything is written to
// it: the IOSurface's own geometry, stride and allocation size are handed to
// WexBridge::validateSurface, so a layout the bridge would refuse never receives GPU output.
// The surface is not yet an owner-allocated resource - that is a contract extension - and the
// trace says so rather than implying more.
struct SurfaceResult {
    uint32_t surfaceID;
    uint32_t width;
    uint32_t height;
    uint32_t bytesPerRow;
    uint64_t allocBytes;
    uint64_t requiredBytes;
    uint32_t planes;
    uint64_t ownerReportedBytes;  // what OwnerCreateResource reported for the import
    uint64_t comparedBytes;
    uint64_t mismatches;
    uint32_t jobs;
    double gpuMs;
    bool layoutAccepted;
    bool passed;
};

constexpr uint32_t kSurfaceSeed = 0x51u;

char surfaceStatus[64] = "ok";

// The surface now enters the session like any other resource: the tool creates the producer
// surface, hands its ID to OwnerCreateResource with the import flag, uploads the source bytes
// through the contract, submits a job whose destination is that surface, and only then reads
// the producer's memory back. If the owner refuses the import, nothing is written.
bool runSurfaceStage(WB::OwnerService &service, uint32_t client, MetalBackend &backend,
                     SurfaceResult &out) {
    out = SurfaceResult {};
    constexpr uint32_t kWidth = 128;
    constexpr uint32_t kHeight = 128;
    constexpr uint64_t kSurfaceBytes = static_cast<uint64_t>(kWidth) * kHeight * 4u;

    NSDictionary *properties = @{
        (id)kIOSurfaceWidth : @(kWidth),
        (id)kIOSurfaceHeight : @(kHeight),
        (id)kIOSurfaceBytesPerElement : @(4),
        (id)kIOSurfaceBytesPerRow : @(kWidth * 4),
        (id)kIOSurfacePixelFormat : @((uint32_t)'BGRA'),
    };
    IOSurfaceRef producer = IOSurfaceCreate((__bridge CFDictionaryRef)properties);
    if (!producer) {
        std::snprintf(surfaceStatus, sizeof(surfaceStatus), "iosurface-create");
        return false;
    }
    out.surfaceID = IOSurfaceGetID(producer);
    out.width = static_cast<uint32_t>(IOSurfaceGetWidth(producer));
    out.height = static_cast<uint32_t>(IOSurfaceGetHeight(producer));
    out.bytesPerRow = static_cast<uint32_t>(IOSurfaceGetBytesPerRow(producer));
    out.allocBytes = static_cast<uint64_t>(IOSurfaceGetAllocSize(producer));

    // The bridge's own layout rules still have to accept what the producer handed over.
    WB::SurfaceDesc desc {};
    desc.format = static_cast<uint32_t>(WB::SurfaceFormat::BGRA8);
    desc.width = out.width;
    desc.height = out.height;
    desc.strideBytes = out.bytesPerRow;
    desc.planeStride[0] = out.bytesPerRow;
    desc.planeOffset[0] = 0;
    desc.sizeBytes = out.allocBytes;
    desc.tiling = WB::TilingLinear;
    desc.flags = WB::SurfaceFlagIOSurfaceBacked;
    const WB::Status layout = WB::validateSurface(desc, WB::MaxSurfaceDimension, out.allocBytes,
                                                  &out.requiredBytes, &out.planes);
    out.layoutAccepted = (layout == WB::Status::Ok);
    if (!out.layoutAccepted) {
        std::snprintf(surfaceStatus, sizeof(surfaceStatus), "layout-refused:%s",
                      WB::statusName(layout));
        CFRelease(producer);
        return false;
    }

    bool ok = true;
    uint32_t context = 0, source = 0, surface = 0, fence = 0;

    auto createResource = [&](uint32_t kind, uint64_t size, uint32_t engines, uint32_t flags,
                              uint64_t surfaceID) -> uint32_t {
        WB::OwnerRequest request = makeRequest(WB::OwnerCreateResource, client);
        request.args.create.kind = kind;
        request.args.create.sizeBytes = size;
        request.args.create.engines = engines;
        request.args.create.flags = flags;
        request.args.create.surfaceID = surfaceID;
        if (kind == static_cast<uint32_t>(WB::ResourceKind::Surface))
            request.args.create.format = static_cast<uint32_t>(WB::SurfaceFormat::BGRA8);
        WB::OwnerResponse response {};
        if (WB::ownerHandle(service, request, response, nowNs()) != WB::Status::Ok) return 0;
        return response.handle;
    };

    context = createResource(static_cast<uint32_t>(WB::ResourceKind::Context), 0, WB::EngineBCS,
                             0, 0);
    source = createResource(static_cast<uint32_t>(WB::ResourceKind::Buffer), kSurfaceBytes, 0,
                            0, 0);
    fence = createResource(static_cast<uint32_t>(WB::ResourceKind::Fence), 0, 0, 0, 0);
    if (!context || !source || !fence) {
        std::snprintf(surfaceStatus, sizeof(surfaceStatus), "create-failed");
        ok = false;
    }

    // Import the producer surface into the owner session.
    if (ok) {
        WB::OwnerRequest request = makeRequest(WB::OwnerCreateResource, client);
        request.args.create.kind = static_cast<uint32_t>(WB::ResourceKind::Surface);
        request.args.create.format = static_cast<uint32_t>(WB::SurfaceFormat::BGRA8);
        request.args.create.flags = WB::OwnerCreateFlagIOSurface;
        request.args.create.surfaceID = out.surfaceID;
        WB::OwnerResponse response {};
        const WB::Status st = WB::ownerHandle(service, request, response, nowNs());
        if (st != WB::Status::Ok || !response.handle) {
            std::snprintf(surfaceStatus, sizeof(surfaceStatus), "import-refused:%s",
                          WB::statusName(st));
            ok = false;
        } else {
            surface = response.handle;
            out.ownerReportedBytes = response.u64[0];
        }
    }

    // Upload the source pattern through the contract.
    if (ok) {
        for (uint64_t offset = 0; ok && offset < kSurfaceBytes; offset += WB::OwnerMaxPayload) {
            const uint64_t chunk = (kSurfaceBytes - offset < WB::OwnerMaxPayload)
                                       ? (kSurfaceBytes - offset) : WB::OwnerMaxPayload;
            WB::OwnerRequest request = makeRequest(WB::OwnerUpload, client);
            request.args.io.resource = source;
            request.args.io.offset = offset;
            request.args.io.bytes = chunk;
            request.payloadBytes = static_cast<uint32_t>(chunk);
            for (uint64_t i = 0; i < chunk; ++i)
                request.payload[i] = patternByte(offset + i, kSurfaceSeed);
            WB::OwnerResponse response {};
            if (WB::ownerHandle(service, request, response, nowNs()) != WB::Status::Ok) {
                std::snprintf(surfaceStatus, sizeof(surfaceStatus), "upload-failed");
                ok = false;
            }
        }
    }

    // One job, fenced: the backend copies the owner buffer into the imported surface.
    const double gpuBefore = backend.gpuMs;
    if (ok) {
        WB::OwnerRequest request = makeRequest(WB::OwnerSubmit, client);
        request.args.submit.context = context;
        request.args.submit.engine = WB::EngineBCS;
        request.args.submit.srcResource = source;
        request.args.submit.dstResource = surface;
        request.args.submit.fence = fence;
        request.args.submit.srcBytes = kSurfaceBytes;
        request.args.submit.dstBytes = kSurfaceBytes;
        request.args.submit.fenceValue = 1;
        request.args.submit.timeoutMs = WB::DefaultTimeoutMs;
        WB::OwnerResponse response {};
        WB::Status st = WB::ownerHandle(service, request, response, nowNs());
        if (st == WB::Status::Ok) {
            request = makeRequest(WB::OwnerPump, client);
            request.args.pump.engine = WB::EngineBCS;
            st = WB::ownerHandle(service, request, response, nowNs());
        }
        if (st == WB::Status::Ok) {
            request = makeRequest(WB::OwnerWaitFence, client);
            request.args.fence.resource = fence;
            request.args.fence.value = 1;
            st = WB::ownerHandle(service, request, response, nowNs());
        }
        if (st != WB::Status::Ok) {
            std::snprintf(surfaceStatus, sizeof(surfaceStatus), "job-refused:%s",
                          WB::statusName(st));
            ok = false;
        } else {
            out.jobs = 1;
            out.gpuMs = backend.gpuMs - gpuBefore;
        }
    }

    // Compare the producer's own memory against what the owner session asked for.
    if (ok) {
        IOSurfaceLock(producer, kIOSurfaceLockReadOnly, nullptr);
        const uint8_t *base = static_cast<const uint8_t *>(IOSurfaceGetBaseAddress(producer));
        for (uint32_t y = 0; y < out.height; ++y) {
            const uint8_t *row = base + static_cast<uint64_t>(y) * out.bytesPerRow;
            for (uint32_t x = 0; x < out.width; ++x) {
                const uint64_t index = (static_cast<uint64_t>(y) * out.width + x) * 4u;
                const uint8_t *pixel = row + static_cast<uint64_t>(x) * 4u;
                out.comparedBytes += 4;
                if (pixel[0] != patternByte(index + 0u, kSurfaceSeed) ||
                    pixel[1] != patternByte(index + 1u, kSurfaceSeed) ||
                    pixel[2] != patternByte(index + 2u, kSurfaceSeed) ||
                    pixel[3] != patternByte(index + 3u, kSurfaceSeed))
                    out.mismatches++;
            }
        }
        IOSurfaceUnlock(producer, kIOSurfaceLockReadOnly, nullptr);
        out.passed = out.mismatches == 0;
        if (!out.passed) std::snprintf(surfaceStatus, sizeof(surfaceStatus), "mismatch");
    }

    // Release everything through the contract: the surface release is what drops the import.
    auto release = [&](uint32_t resource) {
        if (!resource) return;
        WB::OwnerRequest request = makeRequest(WB::OwnerReleaseResource, client);
        request.args.io.resource = resource;
        WB::OwnerResponse response {};
        (void)WB::ownerHandle(service, request, response, nowNs());
    };
    release(context);
    release(source);
    release(surface);
    release(fence);
    bool importsHeld = false;
    for (const OwnerSurfaceRecord &record : backend.surfaces)
        if (record.reference) importsHeld = true;
    if (importsHeld) {
        std::snprintf(surfaceStatus, sizeof(surfaceStatus), "import-not-released");
        ok = false;
    }
    CFRelease(producer);
    out.passed = out.passed && ok;
    return out.passed;
}

void printSurface(const SurfaceResult &s) {
    std::printf("    {\"stage\": \"surface\", \"path\": \"iosurface-owner-resource\", "
                "\"surfaceID\": %u, \"width\": %u, \"height\": %u, \"bytesPerRow\": %u, "
                "\"allocBytes\": %llu, \"bridgeRequiredBytes\": %llu, \"planes\": %u, "
                "\"ownerReportedBytes\": %llu, \"layoutAccepted\": %s, \"jobs\": %u, "
                "\"comparedBytes\": %llu, \"mismatches\": %llu, \"gpuMs\": %.3f, "
                "\"status\": \"%s\", \"result\": \"%s\"},\n",
                s.surfaceID, s.width, s.height, s.bytesPerRow,
                static_cast<unsigned long long>(s.allocBytes),
                static_cast<unsigned long long>(s.requiredBytes), s.planes,
                static_cast<unsigned long long>(s.ownerReportedBytes),
                s.layoutAccepted ? "true" : "false", s.jobs,
                static_cast<unsigned long long>(s.comparedBytes),
                static_cast<unsigned long long>(s.mismatches), s.gpuMs,
                surfaceStatus, s.passed ? "pass" : "fail");
}

// ---------------------------------------------------------------------------------------------
// Concurrency: the same contract work while another client hammers the same GPU
// ---------------------------------------------------------------------------------------------

struct ConcurrencyResult {
    uint32_t backgroundJobs;
    uint64_t backgroundBytes;
    double baselineGpuMs;
    double contendedGpuMs[3];
    uint64_t mismatches[3];
    bool passed;
};

bool runConcurrency(MetalBackend &backend, WB::OwnerService &service, uint32_t client,
                    const StageResult &baseline, ConcurrencyResult &out) {
    out = ConcurrencyResult {};
    out.baselineGpuMs = baseline.gpuNs / 1e6;
    @autoreleasepool {
        id<MTLBuffer> a = [backend.device newBufferWithLength:(1u << 20)
                                                     options:MTLResourceStorageModeShared];
        id<MTLBuffer> b = [backend.device newBufferWithLength:(1u << 20)
                                                     options:MTLResourceStorageModeShared];
        if (!a || !b) return false;
        MetalBackend *shared = &backend;
        std::atomic<bool> stop {false};
        std::atomic<uint32_t> jobs {0};
        std::atomic<uint64_t> bytes {0};
        std::thread worker([&]() {
            @autoreleasepool {
                id<MTLCommandQueue> queue = [shared->device newCommandQueue];
                uint32_t count = 1u << 20;
                uint32_t bias = kTransformBias;
                while (!stop.load(std::memory_order_relaxed)) {
                    id<MTLCommandBuffer> command = [queue commandBuffer];
                    id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
                    [encoder setComputePipelineState:shared->pipeline];
                    [encoder setBuffer:a offset:0 atIndex:0];
                    [encoder setBuffer:b offset:0 atIndex:1];
                    [encoder setBytes:&count length:sizeof(count) atIndex:2];
                    [encoder setBytes:&bias length:sizeof(bias) atIndex:3];
                    [encoder dispatchThreadgroups:MTLSizeMake((count + 63) / 64, 1, 1)
                            threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
                    [encoder endEncoding];
                    [command commit];
                    [command waitUntilCompleted];
                    jobs.fetch_add(1, std::memory_order_relaxed);
                    bytes.fetch_add(count, std::memory_order_relaxed);
                }
            }
        });
        // Give the competing client time to reach the GPU before the measured stages start.
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        bool ok = true;
        for (int i = 0; i < 3; ++i) {
            StageResult stage {};
            const bool stageOk = runStage(service, client, backend, "contended-1MiB",
                                          16ull * WB::MaxJobBytes, 0x1234u, stage);
            out.contendedGpuMs[i] = stage.gpuNs / 1e6;
            out.mismatches[i] = stage.mismatches;
            if (!stageOk) ok = false;
        }
        stop.store(true, std::memory_order_relaxed);
        worker.join();
        out.backgroundJobs = jobs.load();
        out.backgroundBytes = bytes.load();
        // Zero background jobs would mean the "contended" numbers were measured alone.
        out.passed = ok && out.backgroundJobs > 0;
    }
    return out.passed;
}

void printConcurrency(const ConcurrencyResult &c) {
    std::printf("    {\"stage\": \"concurrency\", \"backgroundJobs\": %u, "
                "\"backgroundBytes\": %llu, \"baselineGpuMs\": %.3f, "
                "\"contendedGpuMs\": [%.3f, %.3f, %.3f], "
                "\"mismatches\": [%llu, %llu, %llu], \"result\": \"%s\"},\n",
                c.backgroundJobs, static_cast<unsigned long long>(c.backgroundBytes),
                c.baselineGpuMs, c.contendedGpuMs[0], c.contendedGpuMs[1], c.contendedGpuMs[2],
                static_cast<unsigned long long>(c.mismatches[0]),
                static_cast<unsigned long long>(c.mismatches[1]),
                static_cast<unsigned long long>(c.mismatches[2]),
                c.passed ? "pass" : "fail");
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
        id<MTLFunction> surfaceFunction = [library newFunctionWithName:@"wex_surface_from_buffer"];
        backend.surfacePipeline = surfaceFunction
            ? [backend.device newComputePipelineStateWithFunction:surfaceFunction error:&error]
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

        // GPU output into an IOSurface whose layout the bridge accepts.
        SurfaceResult surface {};
        const bool surfaceOk = runSurfaceStage(service, client, backend, surface);
        printSurface(surface);
        if (!surfaceOk) allPassed = false;

        // The same contract work while another client loads the same GPU.
        ConcurrencyResult concurrency {};
        const bool concurrencyOk = runConcurrency(backend, service, client, stages[2], concurrency);
        printConcurrency(concurrency);
        if (!concurrencyOk) allPassed = false;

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
        std::printf("  \"surfaceLayoutAccepted\": %s,\n", surface.layoutAccepted ? "true" : "false");
        std::printf("  \"concurrencyBackgroundJobs\": %u,\n", concurrency.backgroundJobs);
        if (!accelerator.matches) allPassed = false;
        std::printf("  \"result\": \"%s\"\n}\n", allPassed ? "pass" : "fail");
        return allPassed ? 0 : 1;
    }
}
