#include "kern_adlp_dmc.hpp"

#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>

using Bytes = std::vector<uint8_t>;

static void word(Bytes &bytes, size_t offset, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes.at(offset + i) = value >> (i * 8);
}

static Bytes fixture() {
    // CSS 128 bytes, v2 directory 400 bytes, two v3 main records.
    Bytes bytes(528 + 2 * 260);
    word(bytes, 0, 9);
    word(bytes, 4, 32);
    word(bytes, 8, 0x10000);
    word(bytes, 24, bytes.size() / 4);
    word(bytes, 88, 0x20014);
    word(bytes, 128, 0x264);
    word(bytes, 140, 2);
    bytes[146] = 'A';
    bytes[147] = '*';
    bytes[158] = '*';
    bytes[159] = '*';
    word(bytes, 160, 65);
    for (unsigned i = 0; i < 2; ++i) {
        const size_t start = 528 + 260 * i;
        word(bytes, start, 0x40403E3E);
        word(bytes, start + 4, 0x340);
        word(bytes, start + 8, 0xC0A);
        word(bytes, start + 12, 1);
        word(bytes, start + 20, 0x80000);
        word(bytes, start + 92, 1);
        word(bytes, start + 96, 0x8F034);
        word(bytes, start + 176, 0x200);
        word(bytes, start + 256, i + 1);
    }
    return bytes;
}

int main(int argc, char **argv) {
    const auto bytes = fixture();
    ADLPDMC::Firmware fw;
    assert(ADLPDMC::parse(bytes.data(), bytes.size(), 'A', '0', fw));
    assert(fw.programs[0].words == 1 && fw.programs[0].address == 0x80000);
    assert(fw.programs[0].mmio[0].offset == 0x8F034 && fw.programs[0].mmio[0].value == 0x200);
    assert(ADLPDMC::le32(fw.programs[0].payload) == 1);
    assert(ADLPDMC::parse(bytes.data(), bytes.size(), 'B', '0', fw));
    assert(ADLPDMC::le32(fw.programs[0].payload) == 2);
    for (size_t size = 0; size < bytes.size(); ++size)
        assert(!ADLPDMC::parse(bytes.data(), size, 'B', '0', fw) && !fw.programs[0].payload);
    for (const auto &corruption : std::vector<std::pair<size_t, uint32_t>> {
        {88, 0x10000}, {140, 33}, {148, UINT32_MAX}, {160, 0}, {528 + 8, 0xC01},
        {528 + 12, UINT32_MAX}, {528 + 20, 0x86FFF}, {528 + 92, 21},
        {528 + 96, 0x5F034}, {528 + 96, 0x8F035}
    }) {
        auto invalid = bytes;
        word(invalid, corruption.first, corruption.second);
        assert(!ADLPDMC::parse(invalid.data(), invalid.size(), 'B', '0', fw));
        assert(!fw.programs[0].payload);
    }
    for (int i = 1; i < argc; ++i) {
        std::ifstream file(argv[i], std::ios::binary);
        const Bytes original((std::istreambuf_iterator<char>(file)), {});
        assert(ADLPDMC::parse(original.data(), original.size(), 'A', '0', fw));
        const auto first = fw.programs[0].payload;
        assert(ADLPDMC::parse(original.data(), original.size(), 'B', '0', fw));
        assert(fw.programs[0].payload != first);
        for (const auto &program : fw.programs)
            assert(program.payload && program.words && program.mmioCount);
    }
}
