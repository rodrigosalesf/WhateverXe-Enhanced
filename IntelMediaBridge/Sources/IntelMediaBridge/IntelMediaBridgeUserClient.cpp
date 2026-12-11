// SPDX-License-Identifier: BSD-3-Clause
#include <DriverKit/IOLib.h>
#include <DriverKit/OSData.h>
#include <IntelMediaHAL/Service.hpp>
#include <atomic>
#include <new>
#include <stdint.h>
#include <os/log.h>
#include "IntelMediaBridgeUserClient.h"

namespace {
constexpr uint32_t kMaximumClients = 64;
std::atomic<uint32_t> nextNamespace{1};
std::atomic<uint32_t> liveClients{0};

uint32_t reserveNamespace() noexcept {
    uint32_t value = nextNamespace.load(std::memory_order_relaxed);
    while (value != UINT32_MAX) {
        if (nextNamespace.compare_exchange_weak(value, value + 1,
                std::memory_order_relaxed, std::memory_order_relaxed)) return value;
    }
    // Saturation prevents IDs from ever being reused within this driver process.
    return 0;
}

bool reserveClient() noexcept {
    uint32_t count = liveClients.load(std::memory_order_relaxed);
    while (count < kMaximumClients) {
        if (liveClients.compare_exchange_weak(count, count + 1,
                std::memory_order_relaxed, std::memory_order_relaxed)) return true;
    }
    return false;
}
}

struct IntelMediaBridgeUserClient_IVars {
    imb::hal::Service *service;
    bool counted;
    bool running;
};

bool IntelMediaBridgeUserClient::init() {
    if (!super::init()) return false;
    ivars = IONewZero(IntelMediaBridgeUserClient_IVars, 1);
    return ivars != nullptr;
}

kern_return_t IntelMediaBridgeUserClient::Start_Impl(IOService *provider) {
    const kern_return_t result = Start(provider, SUPERDISPATCH);
    if (result != kIOReturnSuccess) return result;
    if (!reserveClient()) {
        Stop(provider, SUPERDISPATCH);
        return kIOReturnNoResources;
    }
    ivars->counted = true;
    const uint32_t clientNamespace = reserveNamespace();
    if (clientNamespace == 0) {
        liveClients.fetch_sub(1, std::memory_order_relaxed);
        ivars->counted = false;
        Stop(provider, SUPERDISPATCH);
        return kIOReturnNoResources;
    }
    ivars->service = new (std::nothrow) imb::hal::Service(clientNamespace);
    if (!ivars->service) {
        liveClients.fetch_sub(1, std::memory_order_relaxed);
        ivars->counted = false;
        Stop(provider, SUPERDISPATCH);
        return kIOReturnNoMemory;
    }
    // No auxiliary queue is installed. ExternalMethod, Start and Stop execute
    // on this IOUserClient's default serial DriverKit queue. Different clients
    // own different Service instances; there is no cross-client session lookup.
    ivars->running = true;
    return kIOReturnSuccess;
}

kern_return_t IntelMediaBridgeUserClient::ExternalMethod(uint64_t selector,
    IOUserClientMethodArguments *arguments,
    const IOUserClientMethodDispatch *dispatch, OSObject *target, void *reference) {
    (void)dispatch;
    (void)target;
    (void)reference;
    if (!ivars || !ivars->running || !ivars->service) return kIOReturnNotReady;
    if (selector >= IMB_SELECTOR_COUNT) return kIOReturnUnsupported;
    if (!arguments || arguments->completion || arguments->scalarInputCount != 0 ||
        arguments->scalarOutputCount != 0 || arguments->structureInputDescriptor ||
        arguments->structureOutputDescriptor || !arguments->structureInput)
        return kIOReturnBadArgument;

    const uint32_t method = static_cast<uint32_t>(selector);
    const size_t inputSize = imb::hal::Service::inputSize(method);
    const size_t expectedOutput = imb::hal::Service::outputSize(method);
    if (inputSize == 0 || expectedOutput == 0 ||
        expectedOutput > IMB_MAX_RESPONSE_BYTES ||
        arguments->structureInput->getLength() != inputSize ||
        arguments->structureOutputMaximumSize != expectedOutput)
        return kIOReturnBadArgument;

    // Inline structures remain below the 4096-byte descriptor threshold.
    // There is intentionally no arbitrary address or memory-descriptor API.
    alignas(8) uint8_t response[IMB_MAX_RESPONSE_BYTES]{};
    size_t outputSize = expectedOutput;
    if (!ivars->service->dispatch(method,
            arguments->structureInput->getBytesNoCopy(), inputSize,
            response, &outputSize) || outputSize != expectedOutput)
        return kIOReturnBadArgument;
    OSData *data = OSData::withBytes(response, outputSize);
    if (!data) {
        // No successful state transition may become an invisible leaked
        // session when its reply cannot be delivered. Reset invalidates all
        // session handles; the client must reopen after transport failure.
        ivars->service->reset();
        return kIOReturnNoMemory;
    }
    arguments->structureOutput = data; // Released by DriverKit after delivery.
    return kIOReturnSuccess; // ABI reply.status is distinct from transport status.
}

kern_return_t IntelMediaBridgeUserClient::Stop_Impl(IOService *provider) {
    if (ivars) {
        ivars->running = false;
        if (ivars->service) ivars->service->reset();
    }
    return Stop(provider, SUPERDISPATCH);
}

void IntelMediaBridgeUserClient::free() {
    if (ivars) {
        delete ivars->service;
        ivars->service = nullptr;
        if (ivars->counted) liveClients.fetch_sub(1, std::memory_order_relaxed);
        IOSafeDeleteNULL(ivars, IntelMediaBridgeUserClient_IVars, 1);
    }
    super::free();
}
