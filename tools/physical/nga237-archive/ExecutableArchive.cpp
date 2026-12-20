#include "ExecutableArchive.hpp"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <span>
#include <sys/stat.h>
#include <unistd.h>

namespace wex::intel {
namespace {
constexpr std::string_view Magic = "WEXCLM01";
constexpr size_t RecordLimit = 16;
constexpr size_t PayloadLimit = 64 * 1024 * 1024;
constexpr size_t HeaderSize = Magic.size() + 4 + Digest{}.size();
constexpr size_t RecordHeaderSize = 4 + Digest{}.size();
constexpr size_t FileLimit = HeaderSize + PayloadLimit + RecordLimit * RecordHeaderSize;

struct File {
    int descriptor;
    ~File() {
        if (descriptor >= 0)
            close(descriptor);
    }
    File(const File &) = delete;
    File &operator=(const File &) = delete;
    explicit File(int value) : descriptor(value) {}
    bool closeChecked() {
        const int handle = descriptor;
        descriptor = -1;
        return close(handle) == 0;
    }
};

void append32(Bytes &out, size_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<uint8_t>(value >> shift));
}

std::string_view asText(std::span<const uint8_t> bytes) {
    return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}

class Cursor {
public:
    explicit Cursor(std::span<const uint8_t> data) : data_(data) {}

    std::span<const uint8_t> take(size_t length) {
        if (length > data_.size())
            throw ArchiveError("archive is truncated");
        const auto bytes = data_.first(length);
        data_ = data_.subspan(length);
        return bytes;
    }
    uint32_t integer() {
        const auto bytes = take(4);
        uint32_t result = 0;
        for (unsigned index = 0; index < 4; ++index)
            result |= static_cast<uint32_t>(bytes[index]) << (index * 8);
        return result;
    }
    auto remaining() const { return data_; }

private:
    std::span<const uint8_t> data_;
};

Bytes readPrivate(const std::filesystem::path &path) {
    File file(open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
    if (file.descriptor < 0)
        throw ArchiveError("could not open archive");
    struct stat info{};
    if (fstat(file.descriptor, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid() ||
        (info.st_mode & 077) != 0 || info.st_size < static_cast<off_t>(HeaderSize) ||
        info.st_size > static_cast<off_t>(FileLimit))
        throw ArchiveError("archive is not a bounded private regular file");
    Bytes bytes(static_cast<size_t>(info.st_size));
    size_t offset = 0;
    while (offset < bytes.size()) {
        const auto count = read(file.descriptor, bytes.data() + offset, bytes.size() - offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            throw ArchiveError("archive read failed or was truncated");
        offset += static_cast<size_t>(count);
    }
    uint8_t extra{};
    ssize_t count;
    do {
        count = read(file.descriptor, &extra, 1);
    } while (count < 0 && errno == EINTR);
    if (count != 0)
        throw ArchiveError("archive changed during read");
    return bytes;
}

void publishPrivate(const std::filesystem::path &path, const Bytes &bytes) {
    auto temporary = path.string() + ".tmp.XXXXXX";
    File file(mkstemp(temporary.data()));
    if (file.descriptor < 0)
        throw ArchiveError("could not create private archive staging file");
    struct RemoveTemporary {
        const std::string &path;
        ~RemoveTemporary() { unlink(path.c_str()); }
    } cleanup{temporary};
    if (fchmod(file.descriptor, S_IRUSR | S_IWUSR) != 0)
        throw ArchiveError("could not set private archive permissions");
    size_t offset = 0;
    while (offset < bytes.size()) {
        const auto count = write(file.descriptor, bytes.data() + offset, bytes.size() - offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            throw ArchiveError("could not write archive");
        offset += static_cast<size_t>(count);
    }
    if (fsync(file.descriptor) != 0 || !file.closeChecked())
        throw ArchiveError("could not flush archive");
    if (link(temporary.c_str(), path.c_str()) != 0)
        throw ArchiveError("could not publish archive without replacing an existing file");
}
} // namespace

ExecutableArchive ExecutableArchive::open(const std::filesystem::path &path) {
    const auto bytes = readPrivate(path);
    Cursor cursor(bytes);
    if (asText(cursor.take(Magic.size())) != Magic)
        throw ArchiveError("unrecognized executable archive");
    const auto count = cursor.integer();
    if (count == 0 || count > RecordLimit)
        throw ArchiveError("invalid archive record count");
    const auto digest = cursor.take(Digest{}.size());
    const auto expected = hash(asText(cursor.remaining()));
    if (!std::equal(expected.begin(), expected.end(), digest.begin()))
        throw ArchiveError("archive record checksum mismatch");

    ExecutableArchive archive;
    for (uint32_t index = 0; index < count; ++index) {
        const auto length = cursor.integer();
        if (length <= ArchiveHeaderSize || length > ArchiveHeaderSize + BinaryLimit ||
            length > PayloadLimit - archive.payloadBytes_)
            throw ArchiveError("invalid executable record length");
        Digest key{};
        const auto keyBytes = cursor.take(key.size());
        std::copy(keyBytes.begin(), keyBytes.end(), key.begin());
        const auto record = cursor.take(length);
        if (!archive.records_.empty() && !(archive.records_.rbegin()->first < key))
            throw ArchiveError("archive records out of order or duplicated");
        Bytes encoded(record.begin(), record.end());
        // Validate every record independently before handing any executable to the driver.
        unpack(key, encoded);
        archive.records_.emplace(key, std::move(encoded));
        archive.payloadBytes_ += length;
    }
    if (!cursor.remaining().empty())
        throw ArchiveError("extra data after archive records");
    return archive;
}

void ExecutableArchive::publish(const std::filesystem::path &path) const {
    if (records_.empty())
        throw ArchiveError("cannot publish an empty executable archive");
    Bytes bytes;
    bytes.reserve(HeaderSize + payloadBytes_ + RecordHeaderSize * records_.size());
    bytes.insert(bytes.end(), Magic.begin(), Magic.end());
    append32(bytes, records_.size());
    const auto digestOffset = bytes.size();
    bytes.resize(HeaderSize);
    for (const auto &[key, record] : records_) {
        append32(bytes, record.size());
        bytes.insert(bytes.end(), key.begin(), key.end());
        bytes.insert(bytes.end(), record.begin(), record.end());
    }
    const auto digest = hash(asText(std::span(bytes).subspan(HeaderSize)));
    std::copy(digest.begin(), digest.end(), bytes.begin() + digestOffset);
    publishPrivate(path, bytes);
}

Program ExecutableArchive::compileAndAdd(const Backend &backend, const std::string &source,
                                         const std::string &options) {
    const auto key = backend.key(source, options);
    if (records_.contains(key))
        throw ArchiveError("recipe is already in the archive");
    if (records_.size() == RecordLimit)
        throw ArchiveError("archive record capacity exhausted");
    auto program = backend.compile(source, options);
    auto record = pack(key, backend.binary(program));
    if (record.size() > PayloadLimit - payloadBytes_)
        throw ArchiveError("archive byte capacity exhausted");
    const auto added = record.size();
    records_.emplace(key, std::move(record));
    payloadBytes_ += added;
    return program;
}

Program ExecutableArchive::require(const Backend &backend, const std::string &source,
                                   const std::string &options) const {
    const auto key = backend.key(source, options);
    const auto found = records_.find(key);
    if (found == records_.end())
        throw ArchiveMiss("no executable for this device, driver and recipe");
    return backend.restore(unpack(key, found->second), options);
}

} // namespace wex::intel
