#pragma once

#include "../nga233-backend/Backend.hpp"
#include <filesystem>
#include <map>

namespace wex::intel {

struct ArchiveMiss : ArchiveError {
    using ArchiveError::ArchiveError;
};

// Private, boot-scoped OpenCL executable cache. Only load files produced by this application.
class ExecutableArchive {
public:
    static ExecutableArchive open(const std::filesystem::path &path);
    void publish(const std::filesystem::path &path) const;

    Program compileAndAdd(const Backend &backend, const std::string &source,
                          const std::string &options);
    Program require(const Backend &backend, const std::string &source,
                    const std::string &options) const;
    size_t size() const { return records_.size(); }

private:
    std::map<Digest, Bytes> records_;
    size_t payloadBytes_{};
};

} // namespace wex::intel
