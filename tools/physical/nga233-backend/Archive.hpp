#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace wex::intel {

using Bytes = std::vector<uint8_t>;
using Digest = std::array<uint8_t, 32>;

constexpr size_t BinaryLimit = 16 * 1024 * 1024;
constexpr size_t ArchiveHeaderSize = 80;

struct ArchiveError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

Digest hash(std::string_view bytes);
Bytes pack(const Digest &key, const Bytes &binary);
Bytes unpack(const Digest &key, const Bytes &archive);

} // namespace wex::intel
