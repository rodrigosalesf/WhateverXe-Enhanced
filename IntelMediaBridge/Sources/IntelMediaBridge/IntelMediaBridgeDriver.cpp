// SPDX-License-Identifier: BSD-3-Clause
#include <DriverKit/IOLib.h>
#include <os/log.h>
#include "IntelMediaBridgeDriver.h"
#include "IntelMediaBridgeUserClient.h"
#include "BundleIdentifiers.h"

struct IntelMediaBridgeDriver_IVars {
    bool accepting;
};

bool IntelMediaBridgeDriver::init() {
    if (!super::init()) return false;
    ivars = IONewZero(IntelMediaBridgeDriver_IVars, 1);
    return ivars != nullptr;
}

kern_return_t IntelMediaBridgeDriver::Start_Impl(IOService *provider) {
    kern_return_t result = Start(provider, SUPERDISPATCH);
    if (result != kIOReturnSuccess) return result;
    result = SetName(IMB_REGISTRY_NAME);
    if (result == kIOReturnSuccess) result = RegisterService();
    if (result != kIOReturnSuccess) {
        Stop(provider, SUPERDISPATCH);
        return result;
    }
    ivars->accepting = true;
    os_log(OS_LOG_DEFAULT,
        "IntelMediaBridge event=service_start abi=1 gpu_backend=unavailable reason=no_cooperative_owner");
    return kIOReturnSuccess;
}

kern_return_t IntelMediaBridgeDriver::Stop_Impl(IOService *provider) {
    ivars->accepting = false;
    // IOService tears down its user clients, whose Stop resets every session.
    os_log(OS_LOG_DEFAULT, "IntelMediaBridge event=service_stop");
    return Stop(provider, SUPERDISPATCH);
}

kern_return_t IntelMediaBridgeDriver::NewUserClient_Impl(uint32_t type,
                                                       IOUserClient **userClient) {
    if (!userClient) return kIOReturnBadArgument;
    *userClient = nullptr;
    if (type != 0) return kIOReturnUnsupported;
    if (!ivars || !ivars->accepting) return kIOReturnNotReady;
    IOService *created = nullptr;
    const kern_return_t result = Create(this, "UserClientProperties", &created);
    if (result != kIOReturnSuccess) return result;
    IntelMediaBridgeUserClient *client = OSDynamicCast(IntelMediaBridgeUserClient, created);
    if (!client) {
        if (created) created->release();
        return kIOReturnError;
    }
    *userClient = client; // Ownership is transferred to the IOServiceOpen caller.
    return kIOReturnSuccess;
}

void IntelMediaBridgeDriver::free() {
    if (ivars) IOSafeDeleteNULL(ivars, IntelMediaBridgeDriver_IVars, 1);
    super::free();
}
