#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include "Backend.hpp"
#include "Pipeline.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace wex::pipeline;
using wex::intel::check;
using wex::intel::CLRef;

namespace {
constexpr uint32_t Count = 257;
constexpr size_t Padded = 320;
constexpr uint32_t Sentinel = 0xe5e5e5e5u;
using Words = std::vector<uint32_t>;
using Buffers = std::vector<Words>;

void require(bool condition, const std::string &message) {
    if (!condition) throw std::runtime_error(message);
}

template <typename Action> void reject(Action action) {
    try {
        action();
    } catch (const std::invalid_argument &) {
        return;
    }
    throw std::runtime_error("invalid contract accepted");
}

void verifyHost(Pipeline candidate) {
    reject([&] {
        auto wrong = candidate;
        wrong.buffers[0].metalSlot = wrong.metalCountSlot;
        validate(wrong);
    });
    reject([&] {
        auto wrong = candidate;
        wrong.stores[1].buffer = wrong.stores[0].buffer;
        validate(wrong);
    });
    reject([&] {
        auto wrong = candidate;
        wrong.nodes[0].a = 1;
        validate(wrong);
    });
    reject([&] {
        auto wrong = candidate;
        wrong.nodes[0].b = UINT32_MAX;
        validate(wrong);
    });
    reject([&] { validateExtents(candidate, Count, {Count + 5, 290, 301, 287}); });
    reject([&] { validateExtents(candidate, 0, {Padded, Padded, Padded, Padded}); });
    reject([&] {
        auto wrong = candidate;
        wrong.nodes[4].b = 4;
        validate(wrong);
    });
    std::cout << "PASS host rejected=7\n";
}

std::string errorText(NSError *error) {
    return error.localizedDescription.UTF8String ?: "no diagnostic";
}

struct BindingMismatch : std::runtime_error {
    using std::runtime_error::runtime_error;
};

void requireBinding(bool condition, const char *message) {
    if (!condition) throw BindingMismatch(message);
}

void verifyReflection(MTLComputePipelineReflection *reflection, const Pipeline &recipe) {
    std::array<bool, 31> seen{};
    for (id<MTLBinding> binding in reflection.bindings) {
        if (!binding.used) continue;
        const NSUInteger slot = binding.index;
        requireBinding(binding.type == MTLBindingTypeBuffer && slot < seen.size() && !seen[slot],
                "unexpected or duplicate Metal binding");
        seen[slot] = true;
        id<MTLBufferBinding> typed = (id<MTLBufferBinding>)binding;
        requireBinding(typed.bufferDataType == MTLDataTypeUInt, "Metal reflected buffer type is not uint");
        if (slot == recipe.metalCountSlot) {
            requireBinding([binding.name isEqualToString:@"count"] &&
                           binding.access == MTLBindingAccessReadOnly && typed.bufferDataSize == sizeof(Count),
                    "Metal count ABI mismatch");
            continue;
        }
        const auto expected = std::find_if(recipe.buffers.begin(), recipe.buffers.end(),
            [&](Buffer entry) { return entry.metalSlot == slot; });
        requireBinding(expected != recipe.buffers.end(), "unmapped Metal binding");
        const auto logical = static_cast<size_t>(expected - recipe.buffers.begin());
        NSString *expectedName = [NSString stringWithFormat:@"buf%zu", logical];
        requireBinding([binding.name isEqualToString:expectedName], "Metal logical buffer name mismatch");
        const bool matchingAccess = expected->access == Access::read
            ? binding.access == MTLBindingAccessReadOnly
            : binding.access == MTLBindingAccessWriteOnly || binding.access == MTLBindingAccessReadWrite;
        requireBinding(matchingAccess, "Metal reflected access disagrees with the declared ABI");
    }
    requireBinding(seen[recipe.metalCountSlot], "missing Metal count");
    for (auto entry : recipe.buffers) requireBinding(seen[entry.metalSlot], "missing Metal resource");
}

Buffers runMetal(id<MTLDevice> device, const Pipeline &recipe, const Buffers &input, NSURL *offline = nil) {
    const auto shader = lower(recipe, Backend::metal);
    NSError *error = nil;
    id<MTLLibrary> library = offline ? [device newLibraryWithURL:offline error:&error]
        : [device newLibraryWithSource:@(shader.c_str()) options:nil error:&error];
    require(library != nil, "Metal compile: " + errorText(error));
    MTLComputePipelineDescriptor *descriptor = [MTLComputePipelineDescriptor new];
    descriptor.computeFunction = [library newFunctionWithName:@"wex_pipeline"];
    require(descriptor.computeFunction != nil, "missing Metal entry");
    MTLComputePipelineReflection *reflection = nil;
    id<MTLComputePipelineState> pipeline =
        [device newComputePipelineStateWithDescriptor:descriptor
            options:MTLPipelineOptionBindingInfo | MTLPipelineOptionBufferTypeInfo
            reflection:&reflection error:&error];
    require(pipeline != nil && reflection != nil, "Metal PSO: " + errorText(error));
    verifyReflection(reflection, recipe);

    NSMutableArray<id<MTLBuffer>> *memory = [NSMutableArray new];
    for (const auto &words : input) {
        id<MTLBuffer> buffer = [device newBufferWithBytes:words.data()
            length:words.size() * sizeof(uint32_t) options:MTLResourceStorageModeShared];
        require(buffer != nil, "allocate Metal resource");
        [memory addObject:buffer];
    }
    id<MTLCommandQueue> queue = [device newCommandQueue];
    id<MTLCommandBuffer> command = [queue commandBuffer];
    id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
    require(encoder != nil, "create Metal encoder");
    [encoder setComputePipelineState:pipeline];
    for (size_t i = 0; i < recipe.buffers.size(); ++i)
        [encoder setBuffer:memory[i] offset:0 atIndex:recipe.buffers[i].metalSlot];
    [encoder setBytes:&Count length:sizeof(Count) atIndex:recipe.metalCountSlot];
    const auto group = pipeline.threadExecutionWidth;
    require(group != 0 && group <= pipeline.maxTotalThreadsPerThreadgroup &&
            Padded % group == 0, "Metal geometry mismatch");
    [encoder dispatchThreadgroups:MTLSizeMake(Padded / group, 1, 1)
            threadsPerThreadgroup:MTLSizeMake(group, 1, 1)];
    [encoder endEncoding];
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [command addCompletedHandler:^(id<MTLCommandBuffer>) { dispatch_semaphore_signal(done); }];
    [command commit];
    require(!dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC)),
            "Metal shader did not finish in time");
    require(command.status == MTLCommandBufferStatusCompleted, "Metal dispatch: " + errorText(command.error));
    Buffers result = input;
    for (size_t i = 0; i < result.size(); ++i)
        std::memcpy(result[i].data(), memory[i].contents, result[i].size() * sizeof(uint32_t));
    return result;
}

Buffers runOpenCL(const wex::intel::Backend &backend, const Pipeline &recipe, const Buffers &input) {
    const auto program = backend.compile(lower(recipe, Backend::openCL), "-cl-std=CL1.2");
    cl_int code = CL_SUCCESS;
    CLRef<cl_command_queue, clReleaseCommandQueue> queue(
        clCreateCommandQueue(backend.context(), backend.device(), 0, &code));
    check(code, "create OpenCL queue");
    CLRef<cl_kernel, clReleaseKernel> kernel(clCreateKernel(program.get(), "wex_pipeline", &code));
    check(code, "create OpenCL kernel");
    cl_uint arguments = 0;
    check(clGetKernelInfo(kernel.get(), CL_KERNEL_NUM_ARGS, sizeof(arguments), &arguments, nullptr),
          "query OpenCL ABI");
    require(arguments == recipe.buffers.size() + 1, "OpenCL ABI count mismatch");
    std::vector<CLRef<cl_mem, clReleaseMemObject>> memory;
    for (cl_uint i = 0; i < input.size(); ++i) {
        const auto flag = recipe.buffers[i].access == Access::read ? CL_MEM_READ_ONLY : CL_MEM_WRITE_ONLY;
        memory.emplace_back(clCreateBuffer(backend.context(), flag | CL_MEM_COPY_HOST_PTR,
            input[i].size() * sizeof(uint32_t), const_cast<uint32_t *>(input[i].data()), &code));
        check(code, "allocate OpenCL resource");
        auto handle = memory.back().get();
        check(clSetKernelArg(kernel.get(), i, sizeof(handle), &handle), "bind OpenCL resource");
    }
    check(clSetKernelArg(kernel.get(), arguments - 1, sizeof(Count), &Count), "bind OpenCL count");
    check(clEnqueueNDRangeKernel(queue.get(), kernel.get(), 1, nullptr, &Padded,
                                nullptr, 0, nullptr, nullptr), "dispatch OpenCL");
    Buffers result = input;
    for (size_t i = 0; i < result.size(); ++i)
        check(clEnqueueReadBuffer(queue.get(), memory[i].get(), CL_TRUE, 0,
              result[i].size() * sizeof(uint32_t), result[i].data(), 0, nullptr, nullptr), "read OpenCL");
    return result;
}

void verifyAcer(uint64_t registry, Pipeline recipe, NSURL *offline) {
    id<MTLDevice> device = nil;
    for (id<MTLDevice> entry in MTLCopyAllDevices())
        if (entry.registryID == registry) device = entry;
    require(device != nil, "Metal GPU not found");
    const wex::intel::Backend openCL(registry);

    const std::vector<size_t> sizes{273, 281, 299, 289};
    validateExtents(recipe, Count, sizes);
    Buffers input;
    for (auto size : sizes) input.emplace_back(size, Sentinel);
    for (size_t i = 0; i < input[0].size(); ++i) input[0][i] = 0xffffffffu ^ (i * 3624719u);
    for (size_t i = 0; i < input[2].size(); ++i) input[2][i] = 0x811991f2u + i * 51199u;
    Buffers truth = input;
    for (uint32_t i = 0; i < Count; ++i) {
        const uint32_t sum = input[0][i + 4] + input[0][i + 5] + input[0][i + 6];
        truth[1][i + 6] = sum ^ input[2][i + 8];
        truth[3][i + 5] = sum ^ (input[2][i + 8] * 17u + i);
    }
    const auto metal = runMetal(device, recipe, input, offline);
    const auto cl = runOpenCL(openCL, recipe, input);
    require(metal == truth, "Metal output, guard or input corruption");
    require(cl == truth, "OpenCL output, guard or input corruption");

    // Rebind both outputs and the scalar in a second Metal compilation.
    std::swap(recipe.buffers[1].metalSlot, recipe.buffers[3].metalSlot);
    if (offline) {
        bool rejected = false;
        try {
            (void)runMetal(device, recipe, input, offline);
        } catch (const BindingMismatch &) {
            rejected = true;
        }
        require(rejected, "Metal reflection accepted a stale same-type output binding map");
    }
    recipe.metalCountSlot = 4;
    require(runMetal(device, recipe, input) == truth, "Metal relocated ABI readback mismatch");
    std::cout << "PASS registry=0x" << std::hex << registry << std::dec << " OpenCL="
              << openCL.identity() << " Metal=" << device.name.UTF8String
              << " output_words=" << 2 * Count
              << " guard_words=" << sizes[1] + sizes[3] - 2 * Count
              << " unchanged_input_words=" << sizes[0] + sizes[2]
              << " Metal_ABI_layouts=2 offline=" << (offline != nil)
              << " rejected_stale_layout=" << (offline != nil) << '\n';
}
} // namespace

int main(int argc, const char **argv) {
    @autoreleasepool {
        try {
            require(argc == 2 || argc == 3,
                    "usage: wex_pipeline --host | --emit-metal | --emit-opencl | 0xregistry [Pipeline.metallib]");
            auto recipe = stencilAndResidual();
            std::string_view arg(argv[1]);
            if (argc == 2 && (arg == "--emit-metal" || arg == "--emit-opencl")) {
                std::cout << lower(recipe, arg == "--emit-metal" ? Backend::metal : Backend::openCL);
                return 0;
            }
            verifyHost(recipe);
            if (argc == 2 && arg == "--host") return 0;
            if (arg.substr(0, 2) == "0x") arg.remove_prefix(2);
            uint64_t registry = 0;
            const auto end = arg.data() + arg.size();
            const auto parsed = std::from_chars(arg.data(), end, registry, 16);
            require(parsed.ec == std::errc{} && parsed.ptr == end && registry != 0, "invalid registry");
            NSURL *offline = argc == 3 ? [NSURL fileURLWithPath:@(argv[2])] : nil;
            verifyAcer(registry, std::move(recipe), offline);
            return 0;
        } catch (const std::exception &error) {
            std::cerr << "FAIL " << error.what() << '\n';
            return 1;
        }
    }
}
