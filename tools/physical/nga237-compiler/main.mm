#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include "Backend.hpp"
#include "PipelineRecipe.hpp"

#include <array>
#include <charconv>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
using wex::intel::CLRef;
using wex::intel::check;
using wex::recipe::Recipe;

constexpr uint32_t WordCount = 513;
constexpr size_t PaddedCount = 576;
constexpr uint32_t Sentinel = 0xa5a5a5a5;
using Words = std::array<uint32_t, PaddedCount>;

Words runOpenCL(const wex::intel::Backend &backend, const Recipe &recipe,
                const Words &left, const Words &right) {
    const auto program = backend.compile(wex::recipe::lowerOpenCL(recipe), "-cl-std=CL1.2");
    cl_int status = CL_SUCCESS;
    CLRef<cl_command_queue, clReleaseCommandQueue> queue(
        clCreateCommandQueue(backend.context(), backend.device(), 0, &status));
    check(status, "create OpenCL queue");
    CLRef<cl_kernel, clReleaseKernel> kernel(clCreateKernel(program.get(), "wex_recipe", &status));
    check(status, "create OpenCL kernel");
    Words output;
    output.fill(Sentinel);
    const auto buffer = [&](cl_mem_flags flags, const Words &data) {
        CLRef<cl_mem, clReleaseMemObject> object(clCreateBuffer(
            backend.context(), flags | CL_MEM_COPY_HOST_PTR, sizeof(Words),
            const_cast<uint32_t *>(data.data()), &status));
        check(status, "create OpenCL buffer");
        return object;
    };
    const auto leftBuffer = buffer(CL_MEM_READ_ONLY, left);
    const auto rightBuffer = buffer(CL_MEM_READ_ONLY, right);
    const auto outputBuffer = buffer(CL_MEM_WRITE_ONLY, output);
    const cl_mem arguments[] = {leftBuffer.get(), rightBuffer.get(), outputBuffer.get()};
    for (cl_uint i = 0; i < std::size(arguments); ++i)
        check(clSetKernelArg(kernel.get(), i, sizeof(cl_mem), &arguments[i]), "bind OpenCL buffer");
    check(clSetKernelArg(kernel.get(), 3, sizeof(WordCount), &WordCount), "bind OpenCL count");
    check(clEnqueueNDRangeKernel(queue.get(), kernel.get(), 1, nullptr, &PaddedCount, nullptr,
                                 0, nullptr, nullptr), "dispatch OpenCL kernel");
    check(clEnqueueReadBuffer(queue.get(), outputBuffer.get(), CL_TRUE, 0, sizeof(output),
                              output.data(), 0, nullptr, nullptr), "read back OpenCL output");
    return output;
}

std::string describe(NSError *error) {
    return error.localizedDescription.UTF8String ?: "no diagnostic";
}

Words runMetal(id<MTLDevice> device, const Recipe &recipe, const Words &left, const Words &right,
               NSURL *offlineLibrary) {
    const std::string source = wex::recipe::lowerMetal(recipe);
    NSError *error = nil;
    id<MTLLibrary> library = offlineLibrary
        ? [device newLibraryWithURL:offlineLibrary error:&error]
        : [device newLibraryWithSource:@(source.c_str()) options:nil error:&error];
    if (!library) throw std::runtime_error("Metal library load: " + describe(error));
    id<MTLFunction> function = [library newFunctionWithName:@"wex_recipe"];
    if (!function) throw std::runtime_error("Metal could not find recipe kernel");
    id<MTLComputePipelineState> pipeline =
        [device newComputePipelineStateWithFunction:function error:&error];
    if (!pipeline) throw std::runtime_error("Metal pipeline compile: " + describe(error));

    Words output;
    output.fill(Sentinel);
    const auto buffer = [&](const Words &data) {
        return [device newBufferWithBytes:data.data() length:sizeof(Words)
                                  options:MTLResourceStorageModeShared];
    };
    id<MTLBuffer> leftBuffer = buffer(left);
    id<MTLBuffer> rightBuffer = buffer(right);
    id<MTLBuffer> outputBuffer = buffer(output);
    id<MTLCommandQueue> queue = [device newCommandQueue];
    id<MTLCommandBuffer> command = [queue commandBuffer];
    id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
    if (!leftBuffer || !rightBuffer || !outputBuffer || !encoder)
        throw std::runtime_error("Metal allocation or encoding failed");
    [encoder setComputePipelineState:pipeline];
    [encoder setBuffer:leftBuffer offset:0 atIndex:0];
    [encoder setBuffer:rightBuffer offset:0 atIndex:1];
    [encoder setBuffer:outputBuffer offset:0 atIndex:2];
    [encoder setBytes:&WordCount length:sizeof(WordCount) atIndex:3];
    const NSUInteger group = pipeline.threadExecutionWidth;
    if (group == 0 || group > pipeline.maxTotalThreadsPerThreadgroup || PaddedCount % group != 0)
        throw std::runtime_error("Metal thread group incompatible with test size");
    [encoder dispatchThreadgroups:MTLSizeMake(PaddedCount / group, 1, 1)
            threadsPerThreadgroup:MTLSizeMake(group, 1, 1)];
    [encoder endEncoding];
    dispatch_semaphore_t completion = dispatch_semaphore_create(0);
    [command addCompletedHandler:^(id<MTLCommandBuffer>) { dispatch_semaphore_signal(completion); }];
    [command commit];
    if (dispatch_semaphore_wait(completion, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC)))
        throw std::runtime_error("Metal completion timeout");
    if (command.status != MTLCommandBufferStatusCompleted)
        throw std::runtime_error("Metal command failed: " + describe(command.error));
    std::memcpy(output.data(), outputBuffer.contents, sizeof(output));
    return output;
}

void verifyHost() {
    using wex::recipe::Op;
    const Recipe invalid[] = {{}, {{Op::add, 0, 1}}, {{Op::left}, {Op::shiftRight, 0, 32}},
                              {{Op::left}, {Op::right}}, {{Op::left, 1}},
                              Recipe(33, {Op::left})};
    for (const auto &recipe : invalid) {
        try {
            (void)wex::recipe::lowerOpenCL(recipe);
        } catch (const std::invalid_argument &) {
            continue;
        }
        throw std::runtime_error("invalid recipe accepted");
    }
    const Recipe overflow = {{Op::left}, {Op::right}, {Op::add, 0, 1}};
    if (wex::recipe::evaluate(overflow, UINT32_MAX, 1, 0) != 0)
        throw std::runtime_error("unsigned addition does not wrap");
    std::cout << "PASS host rejected=6 modular_overflow=1\n";
}

uint64_t registryID(std::string_view text) {
    if (text.substr(0, 2) == "0x") text.remove_prefix(2);
    if (text.empty()) return 0;
    uint64_t id = 0;
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, id, 16);
    return result.ec == std::errc{} && result.ptr == end ? id : 0;
}
} // namespace

int main(int argc, const char **argv) {
    @autoreleasepool {
        try {
            if (argc == 3) {
                const std::string_view format(argv[1]);
                const std::string_view variant(argv[2]);
                if ((format == "--emit-metal" || format == "--emit-opencl") &&
                    (variant == "0" || variant == "1")) {
                    const auto recipe = wex::recipe::example(variant == "1" ? 1 : 0);
                    std::cout << (format == "--emit-metal"
                                      ? wex::recipe::lowerMetal(recipe)
                                      : wex::recipe::lowerOpenCL(recipe));
                    return 0;
                }
            }
            if (argc != 2 && argc != 3)
                throw std::invalid_argument("usage: wex_recipe_compare --host, 0xregistry [library-directory], "
                                            "--emit-metal variant, or --emit-opencl variant");
            verifyHost();
            if (argc == 2 && std::string_view(argv[1]) == "--host") return 0;
            const uint64_t registry = registryID(argv[1]);
            if (!registry) throw std::invalid_argument("invalid GPU registry ID");
            id<MTLDevice> device = nil;
            for (id<MTLDevice> candidate in MTLCopyAllDevices())
                if (candidate.registryID == registry) device = candidate;
            if (!device) throw std::runtime_error("requested Metal GPU not found");
            const wex::intel::Backend backend(registry);
            Words left, right;
            for (size_t i = 0; i < PaddedCount; ++i) {
                left[i] = 0xffffffffu - uint32_t(i * 591937);
                right[i] = 0x80000000u ^ uint32_t(i * 754877);
            }
            std::cout << "registry=0x" << std::hex << registry << std::dec
                      << " opencl=" << backend.identity() << " metal=" << device.name.UTF8String << '\n';
            NSURL *libraryDirectory = argc == 3 ? [NSURL fileURLWithPath:@(argv[2]) isDirectory:YES] : nil;
            for (unsigned variant = 0; variant < 2; ++variant) {
                const auto recipe = wex::recipe::example(variant);
                const auto opencl = runOpenCL(backend, recipe, left, right);
                NSURL *offlineLibrary =
                    [libraryDirectory URLByAppendingPathComponent:[NSString stringWithFormat:@"%u.metallib", variant]];
                const auto metal = runMetal(device, recipe, left, right, offlineLibrary);
                for (size_t i = 0; i < PaddedCount; ++i) {
                    const auto index = uint32_t(i);
                    const uint32_t result = variant == 0
                        ? ((left[i] * 97u) ^ (right[i] >> 7u)) + index
                        : (left[i] ^ index) * (right[i] + 0xf1234567u);
                    const uint32_t expected = i < WordCount ? result : Sentinel;
                    if (i < WordCount && wex::recipe::evaluate(recipe, left[i], right[i], index) != expected)
                        throw std::runtime_error("CPU recipe interpreter mismatch");
                    if (opencl[i] != expected || metal[i] != expected)
                        throw std::runtime_error("recipe " + std::to_string(variant) +
                                                 " readback mismatch at word " + std::to_string(i));
                }
                std::cout << "PASS recipe=" << variant << " verified_words=" << WordCount
                          << " untouched_padding=" << PaddedCount - WordCount
                          << " metal_library=" << (offlineLibrary ? "offline" : "runtime") << '\n';
            }
        } catch (const std::exception &error) {
            std::cerr << "FAIL " << error.what() << '\n';
            return 1;
        }
    }
}
