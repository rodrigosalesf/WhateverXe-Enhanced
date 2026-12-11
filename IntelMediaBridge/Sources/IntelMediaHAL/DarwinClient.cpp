// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaHAL/DarwinClient.hpp>
#include <IntelMediaHAL/Service.hpp>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>
#include <cstring>
#include <utility>

namespace imb::hal {
DarwinClient::~DarwinClient() noexcept { close(); }

DarwinClient::DarwinClient(DarwinClient&& other) noexcept {
    const std::lock_guard<std::mutex> guard(other.mutex_);
    connection_ = std::exchange(other.connection_, IO_OBJECT_NULL);
}

DarwinClient& DarwinClient::operator=(DarwinClient&& other) noexcept {
    if (this != &other) {
        const std::scoped_lock guard(mutex_, other.mutex_);
        if (connection_ != IO_OBJECT_NULL) IOServiceClose(connection_);
        connection_ = std::exchange(other.connection_, IO_OBJECT_NULL);
    }
    return *this;
}

int32_t DarwinClient::connect() noexcept {
    const std::lock_guard<std::mutex> guard(mutex_);
    if (connection_ != IO_OBJECT_NULL) return kIOReturnExclusiveAccess;
    CFMutableDictionaryRef match = IOServiceNameMatching(IMB_DRIVER_BUNDLE_ID);
    if (!match) return kIOReturnNoMemory;
    io_iterator_t iterator = IO_OBJECT_NULL;
    kern_return_t result = IOServiceGetMatchingServices(kIOMainPortDefault, match, &iterator);
    if (result != kIOReturnSuccess) return result;
    io_service_t service = IOIteratorNext(iterator);
    if (service == IO_OBJECT_NULL) {
        IOObjectRelease(iterator);
        return kIOReturnNotFound;
    }
    // Refuse an ambiguous service name instead of connecting to an arbitrary
    // instance. Neither of these queries opens the PCI device.
    const io_service_t duplicate = IOIteratorNext(iterator);
    IOObjectRelease(iterator);
    if (duplicate != IO_OBJECT_NULL) {
        IOObjectRelease(duplicate);
        IOObjectRelease(service);
        return kIOReturnExclusiveAccess;
    }
    io_connect_t opened = IO_OBJECT_NULL;
    result = IOServiceOpen(service, mach_task_self(), 0, &opened);
    IOObjectRelease(service);
    if (result == kIOReturnSuccess) connection_ = opened;
    else if (opened != IO_OBJECT_NULL) IOServiceClose(opened);
    return result;
}

void DarwinClient::close() noexcept {
    const std::lock_guard<std::mutex> guard(mutex_);
    if (connection_ != IO_OBJECT_NULL) {
        IOServiceClose(connection_);
        connection_ = IO_OBJECT_NULL;
    }
}

bool DarwinClient::connected() const noexcept {
    const std::lock_guard<std::mutex> guard(mutex_);
    return connection_ != IO_OBJECT_NULL;
}

int32_t DarwinClient::call(uint32_t selector, const void* input, size_t input_size,
                          void* output, size_t& output_size) noexcept {
    const std::lock_guard<std::mutex> guard(mutex_);
    if (connection_ == IO_OBJECT_NULL) return kIOReturnNotOpen;
    const size_t expectedInput = Service::inputSize(selector);
    const size_t expectedOutput = Service::outputSize(selector);
    if (!input || !output || expectedInput == 0 || expectedOutput == 0 ||
        input_size != expectedInput || output_size != expectedOutput ||
        input_size < sizeof(IMBHeader) || output_size < sizeof(IMBReply))
        return kIOReturnBadArgument;
    IMBHeader sent{};
    std::memcpy(&sent, input, sizeof(sent));
    if (sent.abi_version != IMB_ABI_VERSION || sent.struct_size != input_size)
        return kIOReturnBadArgument;
    std::memset(output, 0, output_size);
    kern_return_t result = IOConnectCallStructMethod(connection_, selector,
        input, input_size, output, &output_size);
    if (result != kIOReturnSuccess) {
        // A failed delivery may invalidate server-side sessions. Closing the
        // connection makes that state loss explicit and prevents stale reuse.
        IOServiceClose(connection_);
        connection_ = IO_OBJECT_NULL;
        return result;
    }
    IMBReply received{};
    if (output_size == expectedOutput) std::memcpy(&received, output, sizeof(received));
    if (output_size != expectedOutput || received.header.abi_version != IMB_ABI_VERSION ||
        received.header.struct_size != expectedOutput || received.header.request_id != sent.request_id ||
        received.reserved != 0 || received.status > IMB_STATUS_WRONG_STATE) {
        std::memset(output, 0, expectedOutput);
        IOServiceClose(connection_);
        connection_ = IO_OBJECT_NULL;
        return kIOReturnIOError;
    }
    return kIOReturnSuccess;
}
}
