// kern_xe_bridge_service.hpp - IOUserClient transport for the WhateverXeBridge owner contract.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// The kernel side of the owner contract: one IOService subclass that owns the owner state
// machine, and one IOUserClient subclass per connection carrying a single fixed-size
// request in and a single fixed-size response out.
//
// Transport rules:
//   * One selector, two records, both no larger than io_struct_inband_t (4096 bytes). XNU
//     copies an in-band structure argument into kernel memory before dispatch, so every
//     byte the service acts on is a snapshot the caller can no longer change. An argument
//     larger than that arrives as a descriptor over the caller's own pages, which is
//     exactly what this contract refuses: structureInputDescriptor and
//     structureOutputDescriptor are rejected instead of being read.
//   * The connection's session handle is bound here and overwrites the request's client
//     field, so a connection can only ever act on the session it opened. A second OwnerOpen
//     on a live connection is refused rather than orphaning the first session.
//   * One request in flight at a time, serialised by an IOLock. The owner contract is
//     documented as single-threaded and neither record is ever built on the stack: the
//     per-function frame budget in DEBUG does not allow a record-sized frame.
//   * No MMIO, no register, no mapping, no engine. The transport reaches the owner state
//     machine and nothing else, and the loopback backend it binds reports
//     hardwareDispatch = 0 by construction.
//   * Lifecycle is explicit: the service is initialised and attached to its provider before
//     registerService(), and every connection is attached and started before it is handed
//     back, so the registry and the IOConnect side agree on which objects exist.
//
// Registered only from WexBridgeKernel::publishReadOnly(), which kern_xe.cpp calls behind
// -wexbridge. Without that boot argument nothing here is allocated or published.

#ifndef KERN_XE_BRIDGE_SERVICE_HPP
#define KERN_XE_BRIDGE_SERVICE_HPP

#include <stdint.h>
#include <AvailabilityMacros.h>
#include <kern/clock.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>

#include "../WhateverXeBridge/Core/WexBridgeOwnerService.hpp"

namespace WexBridgeKernel {

// The single selector the owner contract exposes: one record in, one record out.
constexpr uint32_t WexBridgeOwnerSelector = 0;
// The only connection type the service accepts.
constexpr uint32_t WexBridgeConnectionType = 0;

// Monotonic nanoseconds for the owner's tick/fence bookkeeping.
inline uint64_t wexBridgeNowNs() {
    uint64_t ticks = 0;
    uint64_t nanos = 0;
    clock_get_uptime(&ticks);
    absolutetime_to_nanoseconds(ticks, &nanos);
    return nanos;
}

// Owner storage for resource-backed handles. IOMallocZero keeps the bytes the loopback
// backend copies from defined, which is what the host contract test asserts with calloc.
// IOLock is a sleeping lock, so blocking inside allocate/release is allowed.
inline void *wexBridgeAllocate(void *context, uint64_t bytes) {
    (void)context;
    if (!bytes || bytes > WexBridge::OwnerMaxBlockBytes) return nullptr;
    return IOMallocZero(static_cast<vm_size_t>(bytes));
}

inline void wexBridgeRelease(void *context, void *pointer, uint64_t bytes) {
    (void)context;
    if (pointer) IOFree(pointer, static_cast<vm_size_t>(bytes));
}

// The one backend the kernel binds today. hardwareDispatch stays 0: a bounded copy inside
// owner storage proves the contract, it is not hardware execution.
static const WexBridge::OwnerBackend kWexBridgeLoopback = {
    "loopback", 0u, WexBridge::ownerLoopbackExecute, wexBridgeAllocate, wexBridgeRelease,
    nullptr  // no in-kernel surface import yet: the transport refuses it with NotSupported
};

class WexBridgeService;

// ---------------------------------------------------------------------------------------------
// Per-connection state
// ---------------------------------------------------------------------------------------------

class WexBridgeUserClient : public IOUserClient {
    OSDeclareDefaultStructors(WexBridgeUserClient);

public:
    // Bound by WexBridgeService::newUserClient so the connection knows which owner session
    // it owns; initWithTask alone cannot carry that.
    bool initWithService(WexBridgeService *service, task_t owningTask, void *securityToken,
                         UInt32 type);
    virtual void free() APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientClose(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn clientDied(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *arguments,
                                    IOExternalMethodDispatch *dispatch = nullptr,
                                    OSObject *target = nullptr, void *reference = nullptr)
        APPLE_KEXT_OVERRIDE;

private:
    WexBridgeService *mService {nullptr};  // retained for the connection's lifetime
    uint32_t mSession {0};                 // owner session handle, 0 until OwnerOpen succeeds
};

// ---------------------------------------------------------------------------------------------
// Service
// ---------------------------------------------------------------------------------------------

class WexBridgeService : public IOService {
    OSDeclareDefaultStructors(WexBridgeService);

public:
    // Allocates the serialisation lock and initialises the owner state machine with the
    // loopback backend. Must succeed before registerService(); until then every entry
    // point refuses with kIOReturnNotReady.
    WexBridge::Status startOwner(const WexBridge::DeviceInfo &info, bool enabled);
    // The bridge the registry publication describes. Only valid after startOwner().
    WexBridge::Bridge &bridge() { return mOwner.bridge; }

    virtual void free() APPLE_KEXT_OVERRIDE;
    virtual IOReturn newUserClient(task_t owningTask, void *securityID, UInt32 type,
                                   LIBKERN_RETURNS_RETAINED IOUserClient **handler)
        APPLE_KEXT_OVERRIDE;

    // Runs one owner-contract call under the service lock. `request` must hold exactly
    // sizeof(OwnerRequest) bytes of kernel memory; on success `response` receives
    // sizeof(OwnerResponse) bytes and *responseBytes is set to that size. `session` is the
    // connection's bound handle and is updated by a successful OwnerOpen or OwnerClose.
    IOReturn callOwner(uint32_t &session, const void *request, uint32_t requestBytes,
                       void *response, uint32_t *responseBytes);
    // Best-effort teardown for a session whose connection closed or died. Takes the
    // handle by reference so that reading it, clearing it and issuing OwnerClose all
    // happen under the same lock as callOwner; a concurrent close can never release a
    // session twice or race with an in-flight operation.
    void closeSession(uint32_t &session);

private:
    IOLock *mLock {nullptr};
    WexBridge::OwnerService mOwner {};
    WexBridge::OwnerRequest mRequest {};    // 4008 bytes: transport scratch, never on a stack
    WexBridge::OwnerResponse mResponse {};  // 4096 bytes: transport scratch, never on a stack
    bool mStarted {false};
};

OSDefineMetaClassAndStructors(WexBridgeUserClient, IOUserClient);
OSDefineMetaClassAndStructors(WexBridgeService, IOService);

// ---------------------------------------------------------------------------------------------
// WexBridgeUserClient
// ---------------------------------------------------------------------------------------------

inline bool WexBridgeUserClient::initWithService(WexBridgeService *service, task_t owningTask,
                                                 void *securityToken, UInt32 type) {
    if (!service || type != WexBridgeConnectionType) return false;
    if (!IOUserClient::initWithTask(owningTask, securityToken, type)) return false;
    mService = service;
    mService->retain();
    return true;
}

inline void WexBridgeUserClient::free() {
    // Last line of defence: a connection that never reached clientClose()/clientDied()
    // still releases its session before the object goes away.
    if (mService) mService->closeSession(mSession);
    if (mService) {
        mService->release();
        mService = nullptr;
    }
    IOUserClient::free();
}

inline IOReturn WexBridgeUserClient::clientClose(void) {
    if (mService) mService->closeSession(mSession);
    return kIOReturnSuccess;
}

inline IOReturn WexBridgeUserClient::clientDied(void) {
    // Task death reaches this path instead of clientClose(); same teardown, same lock.
    if (mService) mService->closeSession(mSession);
    return kIOReturnSuccess;
}

inline IOReturn WexBridgeUserClient::externalMethod(uint32_t selector,
                                                    IOExternalMethodArguments *arguments,
                                                    IOExternalMethodDispatch *dispatch,
                                                    OSObject *target, void *reference) {
    (void)dispatch;
    (void)target;
    (void)reference;

    if (!arguments || selector != WexBridgeOwnerSelector) return kIOReturnBadArgument;
    if (!mService) return kIOReturnNotReady;

    // Only the in-band copy is acceptable. A descriptor argument wraps pages the caller
    // still owns, so the service would be acting on memory that can change after admission.
    if (arguments->structureInputDescriptor || arguments->structureOutputDescriptor)
        return kIOReturnBadArgument;
    if (!arguments->structureInput || !arguments->structureOutput)
        return kIOReturnBadArgument;
    if (arguments->scalarInputCount != 0 || arguments->scalarOutputCount != 0)
        return kIOReturnBadArgument;

    uint32_t responseBytes = arguments->structureOutputSize;
    const IOReturn status = mService->callOwner(mSession, arguments->structureInput,
                                                arguments->structureInputSize,
                                                arguments->structureOutput, &responseBytes);
    if (status == kIOReturnSuccess) arguments->structureOutputSize = responseBytes;
    return status;
}

// ---------------------------------------------------------------------------------------------
// WexBridgeService
// ---------------------------------------------------------------------------------------------

inline WexBridge::Status WexBridgeService::startOwner(const WexBridge::DeviceInfo &info,
                                                      bool enabled) {
    if (mStarted) return WexBridge::Status::Ok;
    if (!mLock) {
        mLock = IOLockAlloc();
        if (!mLock) return WexBridge::Status::Internal;
    }
    IOLockLock(mLock);
    const WexBridge::Status status =
        WexBridge::ownerInit(mOwner, info, enabled, &kWexBridgeLoopback, nullptr, 0);
    mStarted = true;
    IOLockUnlock(mLock);
    return status;
}

inline void WexBridgeService::free() {
    if (mLock) {
        IOLockLock(mLock);
        if (mStarted) WexBridge::ownerShutdown(mOwner);
        mStarted = false;
        IOLockUnlock(mLock);
        IOLockFree(mLock);
        mLock = nullptr;
    }
    IOService::free();
}

inline IOReturn WexBridgeService::newUserClient(task_t owningTask, void *securityID, UInt32 type,
                                                IOUserClient **handler) {
    if (!handler) return kIOReturnBadArgument;
    *handler = nullptr;
    if (!mLock || !mStarted) return kIOReturnNotReady;
    if (type != WexBridgeConnectionType) return kIOReturnUnsupported;
    // A connection can allocate owner storage and drive the shared bridge state machine, so
    // it is not offered to every task that finds the service. The check runs on the caller's
    // own thread with the token IOKit passed in, and an unprivileged caller gets a refusal
    // instead of a client object.
    if (IOUserClient::clientHasPrivilege(securityID, kIOClientPrivilegeAdministrator) !=
        kIOReturnSuccess)
        return kIOReturnNotPrivileged;

    WexBridgeUserClient *client = new WexBridgeUserClient;
    if (!client) return kIOReturnNoMemory;
    if (!client->initWithService(this, owningTask, securityID, type)) {
        client->release();
        return kIOReturnUnsupported;
    }
    // A connection only exists once the user client is attached to this service and started;
    // the IOConnect side closes and detaches through that provider link, and clientClose()/
    // clientDied() are only reached for a client that was actually started.
    if (!client->attach(this)) {
        client->release();
        return kIOReturnError;
    }
    if (!client->start(this)) {
        client->detach(this);
        client->release();
        return kIOReturnError;
    }
    *handler = client;
    return kIOReturnSuccess;
}

inline IOReturn WexBridgeService::callOwner(uint32_t &session, const void *request,
                                            uint32_t requestBytes, void *response,
                                            uint32_t *responseBytes) {
    if (!mLock || !mStarted) return kIOReturnNotReady;
    if (!request || !response || !responseBytes) return kIOReturnBadArgument;
    if (requestBytes != sizeof(WexBridge::OwnerRequest)) return kIOReturnBadArgument;
    if (*responseBytes < sizeof(WexBridge::OwnerResponse)) return kIOReturnNoSpace;

    IOLockLock(mLock);

    // One copy in, one copy out, both kernel to kernel. Nothing the caller owns is read
    // again after this point.
    const uint8_t *source = static_cast<const uint8_t *>(request);
    uint8_t *destination = reinterpret_cast<uint8_t *>(&mRequest);
    for (size_t i = 0; i < sizeof(WexBridge::OwnerRequest); ++i) destination[i] = source[i];

    const uint32_t op = mRequest.op;
    IOReturn transport = kIOReturnSuccess;
    if (op == WexBridge::OwnerOpen) {
        // One session per connection: a second open would orphan the first one.
        if (session) transport = kIOReturnExclusiveAccess;
        else mRequest.client = 0;
    } else if (session) {
        // The bound handle wins, so a connection can never name another session.
        mRequest.client = session;
    } else if (op == WexBridge::OwnerQuery) {
        // Discovery needs no session; the core ignores the field for it.
        mRequest.client = 0;
    } else {
        transport = kIOReturnNotOpen;
    }

    if (transport == kIOReturnSuccess) {
        (void)WexBridge::ownerHandle(mOwner, mRequest, mResponse, wexBridgeNowNs());

        const int32_t ok = static_cast<int32_t>(WexBridge::Status::Ok);
        if (mResponse.status == ok) {
            if (op == WexBridge::OwnerOpen) session = mResponse.handle;
            else if (op == WexBridge::OwnerClose) session = 0;
        }

        const uint8_t *record = reinterpret_cast<const uint8_t *>(&mResponse);
        uint8_t *out = static_cast<uint8_t *>(response);
        for (size_t i = 0; i < sizeof(WexBridge::OwnerResponse); ++i) out[i] = record[i];
        *responseBytes = static_cast<uint32_t>(sizeof(WexBridge::OwnerResponse));
    }

    IOLockUnlock(mLock);
    return transport;
}

inline void WexBridgeService::closeSession(uint32_t &session) {
    if (!mLock) {
        session = 0;
        return;
    }
    IOLockLock(mLock);
    const uint32_t handle = session;
    session = 0;
    if (handle && mStarted) {
        // Built in place: a by-value record would give this frame a record-sized stack budget.
        WexBridge::ownerMakeRequestInto(mRequest, WexBridge::OwnerClose, handle);
        (void)WexBridge::ownerHandle(mOwner, mRequest, mResponse, wexBridgeNowNs());
    }
    IOLockUnlock(mLock);
}

} // namespace WexBridgeKernel

#endif // KERN_XE_BRIDGE_SERVICE_HPP
