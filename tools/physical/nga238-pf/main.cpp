#include "../nga237-archive/ExecutableArchive.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <unistd.h>

namespace {
using namespace wex::intel;

constexpr std::string_view Options = "-cl-std=CL1.2";
constexpr cl_uint Count = 513;
constexpr size_t Group = 32;
constexpr size_t Global = ((Count + Group - 1) / Group) * Group;
constexpr cl_uint Sentinel = 0xEEEEEEEE;

struct Fill {
    cl_uint indexMultiplier;
    cl_uint seedMultiplier;
    cl_uint mask;

    std::string source() const {
        return "__kernel void wex_pf_fill(__global uint *out, uint n, uint seed) {\n"
               "    uint i = (uint)get_global_id(0);\n"
               "    if (i < n) out[i] = (i * " + std::to_string(indexMultiplier) +
               "u) ^ (seed * " + std::to_string(seedMultiplier) + "u) ^ " +
               std::to_string(mask) + "u;\n}\n";
    }

    cl_uint expected(cl_uint index, cl_uint seed) const {
        return (index * indexMultiplier) ^ (seed * seedMultiplier) ^ mask;
    }
};

template <typename T>
T number(std::string_view text, unsigned base = 10) {
    T result = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result, base);
    if (text.empty() || parsed.ec != std::errc() || parsed.ptr != text.data() + text.size())
        throw std::invalid_argument("invalid numeric argument");
    return result;
}

void verify(const Backend &backend, const Program &program, const Fill &fill) {
    cl_int error;
    CLRef<cl_command_queue, clReleaseCommandQueue> queue(
        clCreateCommandQueue(backend.context(), backend.device(), 0, &error));
    check(error, "command queue");
    CLRef<cl_kernel, clReleaseKernel> kernel(clCreateKernel(program.get(), "wex_pf_fill", &error));
    check(error, "kernel");
    std::array<cl_uint, Global> words{};
    CLRef<cl_mem, clReleaseMemObject> buffer(
        clCreateBuffer(backend.context(), CL_MEM_READ_WRITE, sizeof(words), nullptr, &error));
    check(error, "buffer");
    cl_mem handle = buffer.get();
    check(clSetKernelArg(kernel.get(), 0, sizeof(handle), &handle), "output argument");
    check(clSetKernelArg(kernel.get(), 1, sizeof(Count), &Count), "count argument");
    for (const cl_uint seed : {1u, 0x80000001u}) {
        words.fill(Sentinel);
        check(clEnqueueWriteBuffer(queue.get(), handle, CL_TRUE, 0, sizeof(words), words.data(), 0, nullptr, nullptr),
              "seed output and guards");
        check(clSetKernelArg(kernel.get(), 2, sizeof(seed), &seed), "seed argument");
        check(clEnqueueNDRangeKernel(queue.get(), kernel.get(), 1, nullptr, &Global, &Group, 0, nullptr, nullptr), "dispatch");
        check(clEnqueueReadBuffer(queue.get(), handle, CL_TRUE, 0, sizeof(words), words.data(), 0, nullptr, nullptr), "readback");
        for (cl_uint index = 0; index < Count; ++index)
            if (words[index] != fill.expected(index, seed))
                throw std::runtime_error("readback mismatch at " + std::to_string(index));
        if (!std::all_of(words.begin() + Count, words.end(), [](auto value) { return value == Sentinel; }))
            throw std::runtime_error("padding changed");
    }
}

} // namespace

int main(int argc, const char **argv) {
    if (argc != 7) {
        std::cerr << "usage: wex_pf_fill 0xREGISTRY write|read|miss archive indexMultiplier seedMultiplier mask\n";
        return 2;
    }
    try {
        const std::string_view registry = argv[1], mode = argv[2];
        if (!registry.starts_with("0x") || (mode != "write" && mode != "read" && mode != "miss"))
            throw std::invalid_argument("invalid registry or mode");
        const Backend backend(number<uint64_t>(registry.substr(2), 16));
        const Fill fill{number<cl_uint>(argv[4]), number<cl_uint>(argv[5]), number<cl_uint>(argv[6])};
        if (fill.indexMultiplier > 32767 || fill.seedMultiplier > 32767 || fill.mask > 65535)
            throw std::invalid_argument("coefficient outside the recognized ISA domain");
        auto archive = mode == "write" ? ExecutableArchive{} : ExecutableArchive::open(argv[3]);
        const std::string options(Options);
        if (mode == "miss") {
            try {
                archive.require(backend, fill.source(), options);
            } catch (const ArchiveMiss &) {
                std::cout << "PASS strict-miss pid=" << getpid() << '\n';
                return 0;
            }
            throw std::runtime_error("unexpected executable cache hit");
        }
        const auto program = mode == "write" ? archive.compileAndAdd(backend, fill.source(), options)
                                              : archive.require(backend, fill.source(), options);
        verify(backend, program, fill);
        if (mode == "write")
            archive.publish(argv[3]);
        std::cout << "PASS " << mode << " backend=OpenCL-source-recompile pid=" << getpid()
                  << " registry=" << registry << " device=" << backend.identity()
                  << " verified_words=" << Count * 2 << " untouched_words=" << (Global - Count) * 2 << '\n';
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
