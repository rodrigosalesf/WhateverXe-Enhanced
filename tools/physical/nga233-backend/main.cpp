#include "Backend.hpp"

#include <array>
#include <charconv>
#include <fcntl.h>
#include <cerrno>
#include <iostream>
#include <unistd.h>
#include <sys/stat.h>

using namespace wex::intel;

namespace {
constexpr std::string_view Source = R"CLC(
__kernel void fill(__global uint *out, uint seed) {
    const uint i = (uint)get_global_id(0);
    out[i] = (i * 37u) ^ (seed * 97u) ^ 0x2330u;
}
)CLC";
constexpr size_t WordCount = 64;
constexpr uint32_t Rounds = 12;

Bytes load(const char *path) {
    const int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd == -1)
        throw ArchiveError("cache file missing or could not be opened");
    struct CloseOnExit {
        int handle;
        ~CloseOnExit() { close(handle); }
    } opened{fd};
    struct stat info{};
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid() ||
        (info.st_mode & 077) != 0 || info.st_size < static_cast<off_t>(ArchiveHeaderSize) ||
        info.st_size > static_cast<off_t>(BinaryLimit + ArchiveHeaderSize))
        throw ArchiveError("cache file is not a bounded private regular file");
    Bytes bytes(static_cast<size_t>(info.st_size));
    size_t done = 0;
    while (done < bytes.size()) {
        const auto count = read(fd, bytes.data() + done, bytes.size() - done);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            throw ArchiveError("cache file truncated or unreadable");
        done += static_cast<size_t>(count);
    }
    uint8_t trailing{};
    ssize_t count;
    do {
        count = read(fd, &trailing, 1);
    } while (count < 0 && errno == EINTR);
    if (count != 0)
        throw ArchiveError("cache file grew or became unreadable");
    return bytes;
}

void save(const char *path, const Bytes &bytes) {
    std::string temporary = std::string(path) + ".tmp.XXXXXX";
    const int file = mkstemp(temporary.data());
    if (file == -1)
        throw ArchiveError("could not create private cache staging file");
    size_t done = 0;
    while (done < bytes.size()) {
        const auto count = write(file, bytes.data() + done, bytes.size() - done);
        if (count <= 0)
            break;
        done += static_cast<size_t>(count);
    }
    const bool durable = done == bytes.size() && fsync(file) == 0;
    const bool closed = close(file) == 0;
    const bool published = durable && closed && link(temporary.c_str(), path) == 0;
    unlink(temporary.c_str());
    if (!published)
        throw ArchiveError("could not publish cache without overwriting an existing file");
}

void verify(const Backend &backend, const Program &program) {
    cl_int status = CL_SUCCESS;
    CLRef<cl_command_queue, clReleaseCommandQueue> queue(
        clCreateCommandQueue(backend.context(), backend.device(), 0, &status));
    check(status, "create queue");
    CLRef<cl_kernel, clReleaseKernel> kernel(clCreateKernel(program.get(), "fill", &status));
    check(status, "create kernel");
    std::array<cl_uint, WordCount> words{};
    CLRef<cl_mem, clReleaseMemObject> output(
        clCreateBuffer(backend.context(), CL_MEM_WRITE_ONLY, sizeof(words), nullptr, &status));
    check(status, "allocate output");
    cl_mem outputBuffer = output.get();
    check(clSetKernelArg(kernel.get(), 0, sizeof(outputBuffer), &outputBuffer), "bind output");
    for (cl_uint seed = 1; seed <= Rounds; ++seed) {
        words.fill(0xdeadbeef);
        check(clEnqueueWriteBuffer(queue.get(), output.get(), CL_TRUE, 0, sizeof(words), words.data(),
                                   0, nullptr, nullptr), "initialize output");
        check(clSetKernelArg(kernel.get(), 1, sizeof(seed), &seed), "bind seed");
        check(clEnqueueNDRangeKernel(queue.get(), kernel.get(), 1, nullptr, &WordCount, nullptr,
                                     0, nullptr, nullptr), "dispatch");
        check(clEnqueueReadBuffer(queue.get(), output.get(), CL_TRUE, 0, sizeof(words), words.data(),
                                  0, nullptr, nullptr), "read GPU output");
        for (cl_uint i = 0; i < WordCount; ++i)
            if (words[i] != ((i * 37u) ^ (seed * 97u) ^ 0x2330u))
                throw std::runtime_error("GPU readback mismatch at word " + std::to_string(i));
    }
}
} // namespace

int main(int argc, const char **argv) {
    if (argc != 4 || (std::string_view(argv[2]) != "write" && std::string_view(argv[2]) != "read")) {
        std::cerr << "usage: wex_intel_backend registry-hex write|read archive\n";
        return 2;
    }
    const auto registry = std::string_view(argv[1]);
    const auto digits = registry.substr(registry.rfind("0x", 0) == 0 ? 2 : 0);
    uint64_t id = 0;
    const auto parsed = std::from_chars(digits.begin(), digits.end(), id, 16);
    if (parsed.ec != std::errc() || parsed.ptr != digits.end() || id == 0) {
        std::cerr << "invalid GPU registry ID\n";
        return 2;
    }

    try {
        const Backend backend(id);
        const std::string options = "-cl-std=CL1.2";
        const auto key = backend.key(Source, options);
        std::cout << "registry=" << registry << " intel-device=" << backend.identity() << std::endl;
        const bool write = std::string_view(argv[2]) == "write";
        if (write) {
            const auto program = backend.compile(std::string(Source), options);
            verify(backend, program);
            const Bytes binary = backend.binary(program);
            save(argv[3], pack(key, binary));
            std::cout << "executable_bytes=" << binary.size() << "\n";
        } else {
            const Bytes binary = unpack(key, load(argv[3]));
            std::cout << "phase=submit-executable-to-driver bytes=" << binary.size() << std::endl;
            const auto program = backend.restore(binary, options);
            verify(backend, program);
        }
        std::cout << "PASS " << (write ? "compiler-source" : "executable-binary")
                  << " verified_words=" << WordCount * Rounds << "\n";
    } catch (const ArchiveError &error) {
        std::cerr << "archive-rejected: " << error.what() << "\n";
        return 3;
    } catch (const std::exception &error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
