#include "Backend.hpp"

#include <OpenCL/cl_ext.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <sys/sysctl.h>
#include <vector>

namespace wex::intel {

void check(cl_int status, std::string_view operation) {
    if (status != CL_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed with OpenCL status " + std::to_string(status));
}

namespace {
uint32_t pciVendor(uint64_t registry) {
    auto service = IOServiceGetMatchingService(kIOMainPortDefault, IORegistryEntryIDMatching(registry));
    if (service == IO_OBJECT_NULL)
        throw std::runtime_error("Metal registry service was not found");
    while (!IOObjectConformsTo(service, "IOPCIDevice")) {
        io_registry_entry_t parent = IO_OBJECT_NULL;
        const auto result = IORegistryEntryGetParentEntry(service, kIOServicePlane, &parent);
        IOObjectRelease(service);
        if (result != KERN_SUCCESS)
            throw std::runtime_error("Metal registry service has no PCI device parent");
        service = parent;
    }
    auto property = IORegistryEntryCreateCFProperty(service, CFSTR("vendor-id"), kCFAllocatorDefault, 0);
    IOObjectRelease(service);
    uint32_t vendor = 0;
    if (property) {
        if (CFGetTypeID(property) == CFDataGetTypeID()) {
            auto data = static_cast<CFDataRef>(property);
            if (CFDataGetLength(data) == sizeof(vendor)) {
                const auto *bytes = CFDataGetBytePtr(data);
                for (unsigned i = 0; i < sizeof(vendor); ++i)
                    vendor |= static_cast<uint32_t>(bytes[i]) << (i * 8);
            }
        }
        CFRelease(property);
    }
    return vendor;
}

std::string bootIdentity() {
    char value[64]{};
    size_t size = sizeof(value);
    if (sysctlbyname("kern.bootsessionuuid", value, &size, nullptr, 0) != 0 ||
        size < 2 || size > sizeof(value) || value[size - 1] != '\0')
        throw std::runtime_error("cannot read the kernel boot session identifier");
    return std::string(value, size - 1);
}

cl_device_id findDevice(uint64_t registry) {
    if (pciVendor(registry) != 0x8086)
        throw std::runtime_error("Metal registry service has no Intel PCI parent");
    cl_uint platformCount = 0;
    check(clGetPlatformIDs(0, nullptr, &platformCount), "enumerate platforms");
    std::vector<cl_platform_id> platforms(platformCount);
    if (platformCount)
        check(clGetPlatformIDs(platformCount, platforms.data(), nullptr), "list platforms");
    cl_device_id found = nullptr;
    for (auto platform : platforms) {
        cl_uint deviceCount = 0;
        const auto status = clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, 0, nullptr, &deviceCount);
        if (status == CL_DEVICE_NOT_FOUND)
            continue;
        check(status, "enumerate GPUs");
        if (deviceCount == 0)
            continue;
        std::vector<cl_device_id> devices(deviceCount);
        check(clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, deviceCount, devices.data(), nullptr), "list GPUs");
        for (auto device : devices) {
            cl_ulong id = 0;
            if (clGetDeviceInfo(device, CL_DEVICE_REGISTRY_ID_APPLE, sizeof(id), &id, nullptr) != CL_SUCCESS ||
                id != registry)
                continue;
            if (found)
                throw std::runtime_error("ambiguous OpenCL registry ID");
            found = device;
        }
    }
    if (!found)
        throw std::runtime_error("no Intel OpenCL GPU with the requested Metal registry ID");
    return found;
}

std::string deviceString(cl_device_id device, cl_device_info field) {
    size_t length = 0;
    check(clGetDeviceInfo(device, field, 0, nullptr, &length), "measure GPU property");
    if (length == 0 || length > 4096)
        throw std::runtime_error("invalid GPU property length");
    std::string text(length, '\0');
    check(clGetDeviceInfo(device, field, length, text.data(), nullptr), "read GPU property");
    if (text.back() != '\0')
        throw std::runtime_error("GPU property is not NUL-terminated");
    text.pop_back();
    return text;
}

void append(std::string &key, std::string_view value) {
    key += std::to_string(value.size());
    key += '#';
    key.append(value);
}
} // namespace

Backend::Backend(uint64_t registry) : registry_(registry), device_(findDevice(registry)) {
    cl_int status = CL_SUCCESS;
    context_.reset(clCreateContext(nullptr, 1, &device_, nullptr, nullptr, &status));
    check(status, "create Intel GPU context");
}

std::string Backend::identity() const {
    return deviceString(device_, CL_DEVICE_NAME) + " / " + deviceString(device_, CL_DRIVER_VERSION);
}

Digest Backend::key(std::string_view source, std::string_view options) const {
    std::string input = "wex-intel-binary/1";
    append(input, bootIdentity());
    append(input, std::to_string(registry_));
    for (const cl_device_info property : {CL_DEVICE_VENDOR, CL_DEVICE_NAME, CL_DEVICE_VERSION,
                                         CL_DEVICE_OPENCL_C_VERSION, CL_DRIVER_VERSION})
        append(input, deviceString(device_, property));
    append(input, source);
    append(input, options);
    return hash(input);
}

void Backend::build(const Program &program, const std::string &options) const {
    check(clBuildProgram(program.get(), 1, &device_, options.c_str(), nullptr, nullptr), "link executable program");
    cl_program_binary_type type{};
    check(clGetProgramBuildInfo(program.get(), device_, CL_PROGRAM_BINARY_TYPE, sizeof(type), &type, nullptr),
          "read program binary type");
    if (type != CL_PROGRAM_BINARY_TYPE_EXECUTABLE)
        throw std::runtime_error("driver did not provide an executable program");
}

Program Backend::compile(const std::string &source, const std::string &options) const {
    if (source.empty())
        throw std::runtime_error("empty kernel source");
    const auto *text = source.data();
    const auto size = source.size();
    cl_int status = CL_SUCCESS;
    Program program(clCreateProgramWithSource(context(), 1, &text, &size, &status));
    check(status, "create source program");
    build(program, options);
    return program;
}

Program Backend::restore(const Bytes &binary, const std::string &options) const {
    if (binary.empty() || binary.size() > BinaryLimit)
        throw ArchiveError("binary length outside limits");
    const auto *data = binary.data();
    const auto size = binary.size();
    cl_int status = CL_SUCCESS, binaryStatus = CL_SUCCESS;
    Program program(clCreateProgramWithBinary(context(), 1, &device_, &size, &data, &binaryStatus, &status));
    check(status, "create binary program");
    check(binaryStatus, "admit binary");
    build(program, options);
    return program;
}

Bytes Backend::binary(const Program &program) const {
    cl_uint devices = 0;
    check(clGetProgramInfo(program.get(), CL_PROGRAM_NUM_DEVICES, sizeof(devices), &devices, nullptr), "count program devices");
    if (devices != 1)
        throw ArchiveError("expected a single-device binary");
    size_t size = 0;
    check(clGetProgramInfo(program.get(), CL_PROGRAM_BINARY_SIZES, sizeof(size), &size, nullptr), "measure executable");
    if (size == 0 || size > BinaryLimit)
        throw ArchiveError("binary length outside limits");
    Bytes result(size);
    auto *pointer = result.data();
    check(clGetProgramInfo(program.get(), CL_PROGRAM_BINARIES, sizeof(pointer), &pointer, nullptr), "export executable");
    return result;
}

} // namespace wex::intel
