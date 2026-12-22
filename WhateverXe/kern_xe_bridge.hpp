// kern_xe_bridge.hpp - read-only kernel publication hook for WhateverXeBridge.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// Enabled only by the explicit boot argument -wexbridge. When absent (default) no state
// is allocated, no registry property is written and no code path changes. When present
// the hook builds the bridge's DeviceCapabilities from the physical PCI identity that
// WhateverXe already owns and publishes a versioned, read-only record on the IORegistry
// root for userspace diagnostics.
//
// Guarantees:
//   * runs once, after the owner has read the BAR length;
//   * performs no MMIO access, no engine submission, no memory mapping, no rebalance;
//   * never alters the accelerator start result or any existing registry property;
//   * refuses to activate on an identity the bridge does not know how to describe.

#ifndef KERN_XE_BRIDGE_HPP
#define KERN_XE_BRIDGE_HPP

#include <stdint.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/IORegistryEntry.h>

#include "../WhateverXeBridge/Core/WexBridgeCore.hpp"
#include "kern_xelp_devices.hpp"

namespace WexBridgeKernel {

namespace WB = WexBridge;

static WB::Bridge gBridge;
static bool gBridgePublished = false;

static inline uint32_t mapFamily(XELP::Family f) {
    switch (f) {
        case XELP::Family::TigerLake: return WB::FamilyTigerLake;
        case XELP::Family::AlderLakeN: return WB::FamilyAlderLakeN;
        case XELP::Family::RocketLake: return WB::FamilyRocketLake;
        case XELP::Family::AlderLakeS: return WB::FamilyAlderLakeS;
        case XELP::Family::AlderLakeP: return WB::FamilyAlderLakeP;
        case XELP::Family::RaptorLakeS: return WB::FamilyRaptorLakeS;
        case XELP::Family::RaptorLakeP: return WB::FamilyRaptorLakeP;
        default: return WB::FamilyUnknown;
    }
}

static inline uint32_t mapDisplay(XELP::Display d) {
    switch (d) {
        case XELP::Display::XeD: return WB::DisplayXeD;
        case XELP::Display::XeLPD: return WB::DisplayXeLPD;
        default: return WB::DisplayUnknown;
    }
}

static inline uint32_t mapGt(XELP::GT g) {
    switch (g) {
        case XELP::GT::TGLGT2: return WB::GtTglGt2;
        case XELP::GT::TGLG4: return WB::GtTglG4;
        case XELP::GT::ADLNSmall: return WB::GtAdlnSmall;
        case XELP::GT::ADLSSmall: return WB::GtAdlsSmall;
        case XELP::GT::TGLGT1: return WB::GtTglGt1;
        case XELP::GT::ADLPMobile: return WB::GtAdlpMobile;
        default: return WB::GtUnknown;
    }
}

static inline uint64_t packU32Pair(uint32_t lo, uint32_t hi) {
    return (uint64_t(hi) << 32) | uint64_t(lo);
}

// Called from XE::wrapTGLAcceleratorStart after the owner recorded BAR0. `pci` is a
// physical provider (never spoofed); `bar0Bytes` is the owner's observed BAR0 length.
static inline void publishReadOnly(IOPCIDevice *pci, uint64_t bar0Bytes) {
    if (gBridgePublished || !pci) return;
    gBridgePublished = true;

    const uint32_t identity = pci->configRead32(0);
    WB::DeviceInfo dev {};
    dev.vendorId = identity & 0xFFFFu;
    dev.deviceId = (identity >> 16) & 0xFFFFu;
    dev.revision = pci->configRead8(8);
    const uint32_t subsystem = pci->configRead32(0x2C);
    dev.subsystemVendor = subsystem & 0xFFFFu;
    dev.subsystemId = (subsystem >> 16) & 0xFFFFu;
    dev.bar0Bytes = bar0Bytes;

    XELP::DeviceEntry entry {};
    if (const XELP::DeviceEntry *found = XELP::deviceEntry((dev.deviceId << 16) | dev.vendorId)) {
        entry = *found;
        dev.family = mapFamily(entry.family);
        dev.display = mapDisplay(entry.display);
        dev.gt = mapGt(entry.backend);
    }

    const WB::Status st = WB::initBridge(gBridge, dev, true, 0);
    WB::Bridge &b = gBridge;

    auto root = IORegistryEntry::getRegistryRoot();
    if (!root) return;

    // Identity and contract version. AbiVersion is a packed 64-bit word so userspace can
    // reject a mismatched kernel side without parsing strings.
    root->setProperty("WexBridgeIdentifier", WB::BridgeIdentifier);
    root->setProperty("WexBridgeAbiVersion",
        packU32Pair((uint32_t(WB::AbiMajor) << 16) | uint32_t(WB::AbiMinor), uint32_t(WB::AbiPatch)), 64);
    root->setProperty("WexBridgeState", WB::bridgeStateName(b.state));
    root->setProperty("WexBridgeEvidenceClass", "kernel-publication");
    root->setProperty("WexBridgeHardwareDispatch", false);
    root->setProperty("WexBridgeSubmissionBackend", "none");

    // Physical identity observed by the owner (read-only publication; not used for probing).
    root->setProperty("WexBridgePciVendorId", dev.vendorId, 32);
    root->setProperty("WexBridgePciDeviceId", dev.deviceId, 32);
    root->setProperty("WexBridgePciRevision", dev.revision, 32);
    root->setProperty("WexBridgePciSubsystem", packU32Pair(dev.subsystemVendor, dev.subsystemId), 64);
    root->setProperty("WexBridgeFamily", dev.family, 32);
    root->setProperty("WexBridgeDisplay", dev.display, 32);
    root->setProperty("WexBridgeGt", dev.gt, 32);
    root->setProperty("WexBridgeBar0Bytes", dev.bar0Bytes, 64);
    root->setProperty("WexBridgeStatusCode", static_cast<uint32_t>(st), 32);

    if (st != WB::Status::Ok) {
        SYSLOG("igfx", "WexBridge kernel publication refused: state=%s status=%s",
               WB::bridgeStateName(b.state), WB::statusName(st));
        return;
    }

    const WB::DeviceCapabilities &c = b.caps;
    root->setProperty("WexBridgeFeatures", c.features, 64);
    root->setProperty("WexBridgeEngines", c.engines, 32);
    root->setProperty("WexBridgeDecodeCodecs", c.decodeCodecs, 64);
    root->setProperty("WexBridgeEncodeCodecs", c.encodeCodecs, 64);
    root->setProperty("WexBridgeSurfaceFormats", c.surfaceFormats, 32);
    root->setProperty("WexBridgeSurfaceAlignment", c.surfaceAlignment, 32);
    root->setProperty("WexBridgeMaxSurfaceDimension", c.maxSurfaceDimension, 32);
    root->setProperty("WexBridgeMaxMediaDimension", c.maxMediaDimension, 32);
    root->setProperty("WexBridgeMaxClients", b.limits.maxClients, 32);
    root->setProperty("WexBridgeMaxResources", b.limits.maxResources, 32);
    root->setProperty("WexBridgeMaxResourcesPerClient", b.limits.maxResourcesPerClient, 32);
    root->setProperty("WexBridgeMaxJobBytes", b.limits.maxJobBytes, 32);
    root->setProperty("WexBridgeRecoveryEpoch", b.recoveryEpoch, 32);
    root->setProperty("WexBridgeActiveClients", b.activeClients, 32);

    // Fixed binary record for tooling that prefers a stable layout over individual keys.
    struct PublishedRecord {
        uint32_t magic;
        uint32_t major, minor, patch;
        uint32_t state, family, display, gt;
        uint32_t engines, surfaceFormats, surfaceAlignment;
        uint32_t maxSurfaceDimension, maxMediaDimension;
        uint64_t features, decodeCodecs, encodeCodecs;
        uint32_t vendorId, deviceId, revision, subsystemVendor, subsystemId;
        uint64_t bar0Bytes;
        uint32_t hardwareDispatch, reserved;
    };
    PublishedRecord rec {};
    rec.magic = WB::AbiMagic;
    rec.major = WB::AbiMajor; rec.minor = WB::AbiMinor; rec.patch = WB::AbiPatch;
    rec.state = b.state; rec.family = c.family; rec.display = c.display; rec.gt = c.gt;
    rec.engines = c.engines; rec.surfaceFormats = c.surfaceFormats; rec.surfaceAlignment = c.surfaceAlignment;
    rec.maxSurfaceDimension = c.maxSurfaceDimension; rec.maxMediaDimension = c.maxMediaDimension;
    rec.features = c.features; rec.decodeCodecs = c.decodeCodecs; rec.encodeCodecs = c.encodeCodecs;
    rec.vendorId = dev.vendorId; rec.deviceId = dev.deviceId; rec.revision = dev.revision;
    rec.subsystemVendor = dev.subsystemVendor; rec.subsystemId = dev.subsystemId;
    rec.bar0Bytes = dev.bar0Bytes; rec.hardwareDispatch = 0; rec.reserved = 0;
    root->setProperty("WexBridgeRecord", &rec, sizeof(rec));

    SYSLOG("igfx", "WexBridge kernel publication active: family=%u display=%u gt=%u engines=0x%x bar0=%llu",
           c.family, c.display, c.gt, c.engines, dev.bar0Bytes);
}

} // namespace WexBridgeKernel

#endif // KERN_XE_BRIDGE_HPP
