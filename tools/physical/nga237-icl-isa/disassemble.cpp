#include "iga.h"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char **argv) {
    if (argc != 2) {
        std::cerr << "usage: wex_gen12_disassemble raw-isa\n";
        return 2;
    }
    std::ifstream input(argv[1], std::ios::binary);
    input.seekg(0, std::ios::end);
    const auto length = input.tellg();
    if (length <= 0 || length > 16 * 1024 * 1024) {
        std::cerr << "invalid or oversized ISA input\n";
        return 2;
    }
    input.seekg(0);
    std::vector<unsigned char> bytes(static_cast<std::size_t>(length));
    if (!input.read(reinterpret_cast<char *>(bytes.data()), length)) {
        std::cerr << "could not read complete ISA input\n";
        return 2;
    }

    iga_context_t context = nullptr;
    const iga_context_options_t options = IGA_CONTEXT_OPTIONS_INIT(IGA_GEN12p1);
    if (iga_context_create(&options, &context) != IGA_SUCCESS)
        return 2;

    iga_disassemble_options_t disassembly{};
    disassembly.cb = sizeof(disassembly);
    disassembly.formatting_opts = IGA_FORMATTING_OPTS_DEFAULT;
    disassembly.decoder_opts = IGA_DECODING_OPTS_DEFAULT;
    char *text = nullptr;
    const auto status = iga_context_disassemble(context, &disassembly, bytes.data(),
        static_cast<uint32_t>(bytes.size()), nullptr, nullptr, &text);
    const bool decoded = status == IGA_SUCCESS && text && *text;
    if (decoded)
        std::cout << text;
    else
        std::cerr << "IGA could not decode Gen12LP ISA (" << status << ")\n";
    iga_context_release(context);
    return decoded ? 0 : 1;
}
