#pragma once

#include "Archive.hpp"
#ifndef CL_SILENCE_DEPRECATION
#define CL_SILENCE_DEPRECATION
#endif
#include <OpenCL/opencl.h>
#include <memory>
#include <string>
#include <type_traits>

namespace wex::intel {

template <typename T, cl_int (*Release)(T)> struct ReleaseCL {
    void operator()(T object) const noexcept { Release(object); }
};
template <typename T, cl_int (*Release)(T)> using CLRef =
    std::unique_ptr<std::remove_pointer_t<T>, ReleaseCL<T, Release>>;

using Context = CLRef<cl_context, clReleaseContext>;
using Program = CLRef<cl_program, clReleaseProgram>;

void check(cl_int status, std::string_view operation);

class Backend {
public:
    explicit Backend(uint64_t registry);
    Digest key(std::string_view source, std::string_view options) const;
    Program compile(const std::string &source, const std::string &options) const;
    Program restore(const Bytes &binary, const std::string &options) const;
    Bytes binary(const Program &program) const;
    cl_context context() const { return context_.get(); }
    cl_device_id device() const { return device_; }
    std::string identity() const;

private:
    void build(const Program &program, const std::string &options) const;
    uint64_t registry_;
    cl_device_id device_;
    Context context_;
};

} // namespace wex::intel
