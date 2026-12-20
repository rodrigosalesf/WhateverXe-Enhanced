#include "ExecutableArchive.hpp"
#include "../nga237-compiler/PipelineRecipe.hpp"

#include <array>
#include <charconv>
#include <iostream>
#include <unistd.h>

using namespace wex::intel;

namespace {
constexpr size_t Grid = 256;
constexpr cl_uint Count = 233;
constexpr cl_uint Sentinel = 0xe6a573b2;
constexpr unsigned Rounds = 4;
constexpr const char *Options = "-cl-std=CL1.2";
using Buffer = CLRef<cl_mem, clReleaseMemObject>;

Buffer allocate(const Backend &backend, cl_mem_flags flags) {
    cl_int status = CL_SUCCESS;
    Buffer result(clCreateBuffer(backend.context(), flags, Grid * sizeof(cl_uint), nullptr, &status));
    check(status, "allocate recipe buffer");
    return result;
}

void verify(const Backend &backend, const Program &program, unsigned variant) {
    cl_int status = CL_SUCCESS;
    CLRef<cl_command_queue, clReleaseCommandQueue> queue(
        clCreateCommandQueue(backend.context(), backend.device(), 0, &status));
    check(status, "create recipe queue");
    CLRef<cl_kernel, clReleaseKernel> kernel(clCreateKernel(program.get(), "wex_recipe", &status));
    check(status, "create recipe kernel");
    const auto leftBuffer = allocate(backend, CL_MEM_READ_ONLY);
    const auto rightBuffer = allocate(backend, CL_MEM_READ_ONLY);
    const auto outputBuffer = allocate(backend, CL_MEM_WRITE_ONLY);
    unsigned binding = 0;
    for (auto object : {leftBuffer.get(), rightBuffer.get(), outputBuffer.get()})
        check(clSetKernelArg(kernel.get(), binding++, sizeof(object), &object), "bind recipe buffer");
    check(clSetKernelArg(kernel.get(), binding, sizeof(Count), &Count), "bind recipe length");
    std::array<cl_uint, Grid> left{}, right{}, output{};
    for (unsigned seed = 0; seed < Rounds; ++seed) {
        for (cl_uint index = 0; index < Grid; ++index) {
            left[index] = 0xfac02932u * (index + 1) + seed;
            right[index] = 0xe6371426u * (seed + 1) - index;
        }
        output.fill(Sentinel);
        check(clEnqueueWriteBuffer(queue.get(), leftBuffer.get(), CL_TRUE, 0, sizeof(left),
                                   left.data(), 0, nullptr, nullptr), "upload left input");
        check(clEnqueueWriteBuffer(queue.get(), rightBuffer.get(), CL_TRUE, 0, sizeof(right),
                                   right.data(), 0, nullptr, nullptr), "upload right input");
        check(clEnqueueWriteBuffer(queue.get(), outputBuffer.get(), CL_TRUE, 0, sizeof(output),
                                   output.data(), 0, nullptr, nullptr), "initialize output");
        check(clEnqueueNDRangeKernel(queue.get(), kernel.get(), 1, nullptr, &Grid, nullptr,
                                     0, nullptr, nullptr), "dispatch recipe");
        check(clEnqueueReadBuffer(queue.get(), outputBuffer.get(), CL_TRUE, 0, sizeof(output),
                                  output.data(), 0, nullptr, nullptr), "read GPU output");
        for (cl_uint index = 0; index < Grid; ++index) {
            cl_uint expected = Sentinel;
            if (index < Count) {
                if (variant == 0)
                    expected = ((left[index] * 97u) ^ (right[index] >> 7)) + index;
                else
                    expected = (left[index] ^ index) * (right[index] + 0xf1234567u);
            }
            if (output[index] != expected)
                throw std::runtime_error("GPU readback mismatch at word " + std::to_string(index));
        }
    }
}

std::string source(unsigned variant) {
    return wex::recipe::lowerOpenCL(wex::recipe::example(variant));
}
} // namespace

int main(int argc, const char **argv) {
    if (argc != 4) {
        std::cerr << "usage: wex_recipe_archive registry-hex write|read|miss path\n";
        return 2;
    }
    const std::string_view mode = argv[2];
    const auto registry = std::string_view(argv[1]);
    const auto digits = registry.starts_with("0x") ? registry.substr(2) : registry;
    uint64_t id = 0;
    const auto parsed = std::from_chars(digits.begin(), digits.end(), id, 16);
    if (id == 0 || parsed.ec != std::errc() || parsed.ptr != digits.end() ||
        (mode != "write" && mode != "read" && mode != "miss")) {
        std::cerr << "invalid registry ID or archive mode\n";
        return 2;
    }
    try {
        const Backend backend(id);
        auto archive = mode == "write" ? ExecutableArchive{} : ExecutableArchive::open(argv[3]);
        if (mode == "miss") {
            try {
                archive.require(backend, source(0), "-cl-std=CL1.2 -cl-opt-disable");
                throw std::runtime_error("unexpected hit for omitted compiler options");
            } catch (const ArchiveMiss &) {
                std::cout << "PASS strict-miss pid=" << getpid() << " entries=" << archive.size() << '\n';
                return 0;
            }
        }
        for (unsigned variant = 0; variant < 2; ++variant) {
            auto program = mode == "write" ? archive.compileAndAdd(backend, source(variant), Options)
                                           : archive.require(backend, source(variant), Options);
            verify(backend, program, variant);
        }
        if (mode == "write")
            archive.publish(argv[3]);
        std::cout << "PASS " << mode << " pid=" << getpid() << " entries=" << archive.size()
                  << " device=" << backend.identity()
                  << " verified_words=" << 2 * Count * Rounds
                  << " untouched_words=" << 2 * (Grid - Count) * Rounds << '\n';
        return 0;
    } catch (const ArchiveError &error) {
        std::cerr << "archive-rejected: " << error.what() << '\n';
        return 3;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
