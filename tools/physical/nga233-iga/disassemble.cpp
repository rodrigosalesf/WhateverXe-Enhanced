#include <iga.h>
#include "../nga233-backend/Archive.hpp"

#include <dlfcn.h>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

namespace {
constexpr auto Library = "/Library/GPUBundles/XeCompilerAdapter.bundle/Contents/MacOS/libigc-tgl.dylib";
constexpr std::string_view Expected =
    "a27eaea380aee524a1972927cb44774da1affe0cea93e94c307927f38d41aaf4";
constexpr size_t Limit = 64 * 1024;

std::string read(const char *file, size_t limit) {
    std::ifstream stream(file, std::ios::binary | std::ios::ate);
    const auto length = stream.tellg();
    if (length <= 0 || length > static_cast<std::streamoff>(limit))
        throw std::runtime_error("file outside the qualification size bound");
    std::string result(static_cast<size_t>(length), '\0');
    stream.seekg(0);
    if (!stream.read(result.data(), length))
        throw std::runtime_error("could not read complete file");
    return result;
}

std::string hex(const wex::intel::Digest &digest) {
    constexpr char Alphabet[] = "0123456789abcdef";
    std::string result;
    for (auto byte : digest) {
        result += Alphabet[byte >> 4];
        result += Alphabet[byte & 15];
    }
    return result;
}

template <typename Function> Function lookup(void *image, const char *name) {
    const auto address = dlsym(image, name);
    if (!address)
        throw std::runtime_error(std::string("missing IGA export ") + name);
    return reinterpret_cast<Function>(address);
}
} // namespace

int main(int argc, const char **argv) {
    std::string_view target = argc > 1 ? argv[1] : "";
    if (argc != 3 || (target != "icl" && target != "xelp")) {
        std::cerr << "usage: wex_iga icl|xelp raw-isa-file\n";
        return 2;
    }
    try {
        const auto input = read(argv[2], Limit);
        if (hex(wex::intel::hash(read(Library, 32 * 1024 * 1024))) != Expected)
            throw std::runtime_error("installed IGA provider has a different SHA-256");
        std::unique_ptr<void, decltype(&dlclose)> image(dlopen(Library, RTLD_LOCAL | RTLD_NOW), dlclose);
        if (!image)
            throw std::runtime_error(dlerror());
        const auto version = lookup<decltype(&iga_version_string)>(image.get(), "iga_version_string");
        const auto create = lookup<decltype(&iga_context_create)>(image.get(), "iga_context_create");
        const auto release = lookup<decltype(&iga_context_release)>(image.get(), "iga_context_release");
        const auto decode = lookup<decltype(&iga_context_disassemble)>(image.get(), "iga_context_disassemble");
        constexpr std::string_view IdentifiedVersion = "0.15.17-int (Feb 11 2022)";
        if (version() != IdentifiedVersion)
            throw std::runtime_error("unqualified IGA version");
        const iga_context_options_t options = IGA_CONTEXT_OPTIONS_INIT(target == "icl" ? IGA_GEN11 : IGA_GEN12p1);
        iga_context_t raw = nullptr;
        if (create(&options, &raw) != IGA_SUCCESS || !raw)
            throw std::runtime_error("IGA context initialization failed");
        auto cleanup = [release](void *ctx) { release(ctx); };
        std::unique_ptr<void, decltype(cleanup)> context(raw, cleanup);
        iga_disassemble_options_t decodeOptions{};
        decodeOptions.cb = sizeof(decodeOptions);
        decodeOptions.formatting_opts = IGA_FORMATTING_OPT_PRINT_PC;
        char *text = nullptr;
        const auto status = decode(raw, &decodeOptions, input.data(), static_cast<uint32_t>(input.size()),
                                   nullptr, nullptr, &text);
        if (status != IGA_SUCCESS || !text)
            throw std::runtime_error("IGA rejected ISA with status " + std::to_string(status));
        std::cout << text;
    } catch (const std::exception &error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
