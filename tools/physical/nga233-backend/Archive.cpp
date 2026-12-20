#include "Archive.hpp"

#include <CommonCrypto/CommonDigest.h>
#include <algorithm>
#include <limits>

namespace wex::intel {
namespace {
constexpr std::string_view Magic = "WEXCLB01";
constexpr size_t KeyOffset = 8;
constexpr size_t DigestOffset = 40;
constexpr size_t LengthOffset = 72;

std::string_view view(const Bytes &bytes) {
    return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}
} // namespace

Digest hash(std::string_view bytes) {
    if (bytes.size() > std::numeric_limits<CC_LONG>::max())
        throw ArchiveError("hash input exceeds limit");
    Digest digest{};
    CC_SHA256(bytes.data(), static_cast<CC_LONG>(bytes.size()), digest.data());
    return digest;
}

Bytes pack(const Digest &key, const Bytes &binary) {
    if (binary.empty() || binary.size() > BinaryLimit)
        throw ArchiveError("binary length outside limits");
    Bytes archive;
    archive.reserve(ArchiveHeaderSize + binary.size());
    archive.insert(archive.end(), Magic.begin(), Magic.end());
    archive.insert(archive.end(), key.begin(), key.end());
    const auto checksum = hash(view(binary));
    archive.insert(archive.end(), checksum.begin(), checksum.end());
    for (unsigned shift = 0; shift < 64; shift += 8)
        archive.push_back(static_cast<uint8_t>(static_cast<uint64_t>(binary.size()) >> shift));
    archive.insert(archive.end(), binary.begin(), binary.end());
    return archive;
}

Bytes unpack(const Digest &key, const Bytes &archive) {
    if (archive.size() < ArchiveHeaderSize || archive.size() > ArchiveHeaderSize + BinaryLimit ||
        !std::equal(Magic.begin(), Magic.end(), archive.begin()))
        throw ArchiveError("invalid archive envelope");
    if (!std::equal(key.begin(), key.end(), archive.begin() + KeyOffset))
        throw ArchiveError("incompatible source, options or device");
    uint64_t length = 0;
    for (unsigned index = 0; index < 8; ++index)
        length |= static_cast<uint64_t>(archive[LengthOffset + index]) << (index * 8);
    if (length == 0 || length != archive.size() - ArchiveHeaderSize)
        throw ArchiveError("invalid archive payload length");
    const auto checksum = hash(view(archive).substr(ArchiveHeaderSize));
    if (!std::equal(checksum.begin(), checksum.end(), archive.begin() + DigestOffset))
        throw ArchiveError("archive payload checksum mismatch");
    return {archive.begin() + ArchiveHeaderSize, archive.end()};
}

} // namespace wex::intel
