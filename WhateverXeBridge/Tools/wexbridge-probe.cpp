// wexbridge-probe.cpp - read-only IOKit discovery for the WhateverXeBridge evidence package.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 WhateverXe-Enhanced contributors
//
// Enumerates the IORegistry with public read-only APIs: display-class PCI functions, their
// vendor/device/revision/subsystem ids, IOAccelerator properties (including MetalPluginName),
// and any WexBridge* keys published on the registry root by the kernel hook. It reads
// kern.bootargs only to list the leading "-flag" tokens (values are dropped) and never writes
// nvram, loads/unloads kexts, opens device nodes or maps MMIO. Output is JSON on stdout.

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <sys/sysctl.h>

static std::string jsonEscape(const std::string &in) {
    std::string out;
    for (unsigned char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

static std::string cfString(CFStringRef s) {
    if (!s) return std::string();
    CFIndex len = CFStringGetLength(s);
    CFIndex max = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    std::vector<char> buf(static_cast<size_t>(max), 0);
    if (!CFStringGetCString(s, buf.data(), max, kCFStringEncodingUTF8)) return std::string();
    return std::string(buf.data());
}

static CFTypeRef property(io_registry_entry_t entry, const char *key) {
    CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    if (!name) return nullptr;
    CFTypeRef value = IORegistryEntryCreateCFProperty(entry, name, kCFAllocatorDefault, 0);
    CFRelease(name);
    return value;
}

static std::string pathOf(io_registry_entry_t entry) {
    io_string_t path {};
    if (IORegistryEntryGetPath(entry, kIOServicePlane, path) != KERN_SUCCESS) return std::string();
    return std::string(path);
}

static uint64_t dataToU64(CFTypeRef ref) {
    if (!ref) return 0;
    if (CFGetTypeID(ref) != CFDataGetTypeID()) return 0;
    CFDataRef data = static_cast<CFDataRef>(ref);
    CFIndex len = CFDataGetLength(data);
    const UInt8 *bytes = CFDataGetBytePtr(data);
    uint64_t v = 0;
    for (CFIndex i = 0; i < len && i < 8; ++i) v |= uint64_t(bytes[i]) << (8 * i);
    return v;
}

static std::string dataHex(CFTypeRef ref) {
    if (!ref) return std::string();
    if (CFGetTypeID(ref) != CFDataGetTypeID()) return std::string();
    CFDataRef data = static_cast<CFDataRef>(ref);
    CFIndex len = CFDataGetLength(data);
    const UInt8 *bytes = CFDataGetBytePtr(data);
    std::string out;
    char buf[4];
    for (CFIndex i = 0; i < len; ++i) {
        std::snprintf(buf, sizeof(buf), "%02x", bytes[i]);
        out += buf;
    }
    return out;
}

static std::string jsonValue(CFTypeRef ref) {
    if (!ref) return "null";
    CFTypeID t = CFGetTypeID(ref);
    if (t == CFStringGetTypeID()) return "\"" + jsonEscape(cfString(static_cast<CFStringRef>(ref))) + "\"";
    if (t == CFBooleanGetTypeID()) return CFBooleanGetValue(static_cast<CFBooleanRef>(ref)) ? "true" : "false";
    if (t == CFNumberGetTypeID()) {
        long long v = 0;
        if (CFNumberGetValue(static_cast<CFNumberRef>(ref), kCFNumberLongLongType, &v)) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%lld", v);
            return std::string(buf);
        }
        return "0";
    }
    if (t == CFDataGetTypeID()) return "\"" + dataHex(ref) + "\"";
    return "\"<unsupported-cf-type>\"";
}

static bool sysctlString(const char *name, std::string &out) {
    size_t size = 0;
    if (sysctlbyname(name, nullptr, &size, nullptr, 0) != 0 || size == 0) return false;
    std::vector<char> buf(size + 1, 0);
    if (sysctlbyname(name, buf.data(), &size, nullptr, 0) != 0) return false;
    out.assign(buf.data());
    while (!out.empty() && (out.back() == '\0' || out.back() == '\n')) out.pop_back();
    return true;
}

int main() {
    const char *bridgeKeys[] = {
        "WexBridgeIdentifier", "WexBridgeAbiVersion", "WexBridgeState", "WexBridgeStatusCode",
        "WexBridgeEvidenceClass", "WexBridgeHardwareDispatch", "WexBridgeSubmissionBackend",
        "WexBridgeTransport",
        "WexBridgePciVendorId", "WexBridgePciDeviceId", "WexBridgePciRevision",
        "WexBridgePciSubsystem", "WexBridgeFamily", "WexBridgeDisplay", "WexBridgeGt",
        "WexBridgeBar0Bytes", "WexBridgeFeatures", "WexBridgeEngines",
        "WexBridgeDecodeCodecs", "WexBridgeEncodeCodecs", "WexBridgeSurfaceFormats",
        "WexBridgeSurfaceAlignment", "WexBridgeMaxSurfaceDimension", "WexBridgeMaxMediaDimension",
        "WexBridgeMaxClients", "WexBridgeMaxResources", "WexBridgeMaxResourcesPerClient",
        "WexBridgeMaxJobBytes", "WexBridgeRecoveryEpoch", "WexBridgeActiveClients",
        "WexBridgeRecord",
    };

    std::printf("{\n");
    std::printf("  \"probe\": \"wexbridge-probe\",\n");
    std::printf("  \"evidence_class\": \"read-only-userspace-discovery\",\n");
    std::printf("  \"hardware_dispatch\": false,\n");

    std::printf("  \"platform\": {\n");
    bool firstField = true;
    const char *sysctlKeys[] = { "hw.model", "kern.osproductversion", "kern.osversion" };
    for (const char *key : sysctlKeys) {
        std::string value;
        if (!sysctlString(key, value)) continue;
        if (!firstField) std::printf(",\n");
        std::printf("    \"%s\": \"%s\"", key, jsonEscape(value).c_str());
        firstField = false;
    }
    std::string bootArgs;
    std::vector<std::string> flags;
    if (sysctlString("kern.bootargs", bootArgs)) {
        size_t i = 0;
        while (i < bootArgs.size()) {
            while (i < bootArgs.size() && (bootArgs[i] == ' ' || bootArgs[i] == '\t')) ++i;
            size_t start = i;
            while (i < bootArgs.size() && bootArgs[i] != ' ' && bootArgs[i] != '\t') ++i;
            if (i > start) {
                std::string token = bootArgs.substr(start, i - start);
                if (!token.empty() && token[0] == '-') flags.push_back(token);
            }
        }
    }
    if (!firstField) std::printf(",\n");
    std::printf("    \"boot_arg_flags\": [");
    for (size_t i = 0; i < flags.size(); ++i)
        std::printf("%s\"%s\"", i ? ", " : "", jsonEscape(flags[i]).c_str());
    std::printf("],\n    \"wexbridge_flag_present\": %s\n",
                (std::find(flags.begin(), flags.end(), std::string("-wexbridge")) != flags.end()) ? "true" : "false");
    std::printf("  },\n");

    std::printf("  \"display_pci_devices\": [");
    bool firstPci = true;
    io_iterator_t pciIter = 0;
    CFMutableDictionaryRef pciMatch = IOServiceMatching("IOPCIDevice");
    if (pciMatch && IOServiceGetMatchingServices(kIOMainPortDefault, pciMatch, &pciIter) == KERN_SUCCESS) {
        io_service_t service = 0;
        while ((service = IOIteratorNext(pciIter)) != 0) {
            CFTypeRef vendorRef = property(service, "vendor-id");
            CFTypeRef deviceRef = property(service, "device-id");
            CFTypeRef classRef = property(service, "class-code");
            CFTypeRef revisionRef = property(service, "revision-id");
            CFTypeRef subVendorRef = property(service, "subsystem-vendor-id");
            CFTypeRef subIdRef = property(service, "subsystem-id");
            const uint64_t vendor = dataToU64(vendorRef);
            const uint64_t device = dataToU64(deviceRef);
            const uint64_t classCode = dataToU64(classRef);
            if ((classCode >> 16) == 0x03u || (vendor == 0x8086u && device != 0xFFFFFFFFu && device != 0)) {
                const bool displayClass = (classCode >> 16) == 0x03u;
                if (displayClass || firstPci) {
                    std::printf("%s\n    {\n", firstPci ? "" : ",");
                    firstPci = false;
                    std::printf("      \"path\": \"%s\",\n", jsonEscape(pathOf(service)).c_str());
                    std::printf("      \"vendor_id\": \"0x%04llx\",\n", static_cast<unsigned long long>(vendor));
                    std::printf("      \"device_id\": \"0x%04llx\",\n", static_cast<unsigned long long>(device));
                    std::printf("      \"revision\": \"0x%02llx\",\n", static_cast<unsigned long long>(dataToU64(revisionRef)));
                    std::printf("      \"subsystem_vendor\": \"0x%04llx\",\n", static_cast<unsigned long long>(dataToU64(subVendorRef)));
                    std::printf("      \"subsystem_id\": \"0x%04llx\",\n", static_cast<unsigned long long>(dataToU64(subIdRef)));
                    std::printf("      \"class_code\": \"0x%06llx\",\n", static_cast<unsigned long long>(classCode));
                    std::printf("      \"display_class\": %s\n", displayClass ? "true" : "false");
                    std::printf("    }");
                }
            }
            if (vendorRef) CFRelease(vendorRef);
            if (deviceRef) CFRelease(deviceRef);
            if (classRef) CFRelease(classRef);
            if (revisionRef) CFRelease(revisionRef);
            if (subVendorRef) CFRelease(subVendorRef);
            if (subIdRef) CFRelease(subIdRef);
            IOObjectRelease(service);
        }
        IOObjectRelease(pciIter);
    }
    std::printf("%s],\n", firstPci ? "" : "\n  ");

    std::printf("  \"accelerators\": [");
    bool firstAccel = true;
    io_iterator_t accelIter = 0;
    CFMutableDictionaryRef accelMatch = IOServiceMatching("IOAccelerator");
    if (accelMatch && IOServiceGetMatchingServices(kIOMainPortDefault, accelMatch, &accelIter) == KERN_SUCCESS) {
        io_service_t service = 0;
        while ((service = IOIteratorNext(accelIter)) != 0) {
            std::printf("%s\n    {\n", firstAccel ? "" : ",");
            firstAccel = false;
            std::printf("      \"path\": \"%s\"", jsonEscape(pathOf(service)).c_str());
            const char *keys[] = { "IOClass", "IOProviderClass", "MetalPluginName", "MetalPluginClassName", "MetalStatisticsName", "IOGLBundleName" };
            for (const char *key : keys) {
                CFTypeRef ref = property(service, key);
                if (!ref) continue;
                std::printf(",\n      \"%s\": %s", key, jsonValue(ref).c_str());
                CFRelease(ref);
            }
            std::printf("\n    }");
            IOObjectRelease(service);
        }
        IOObjectRelease(accelIter);
    }
    std::printf("%s],\n", firstAccel ? "" : "\n  ");

    std::printf("  \"wexbridge_root_properties\": {");
    bool firstRoot = true;
    io_registry_entry_t root = IORegistryGetRootEntry(kIOMainPortDefault);
    if (root) {
        for (const char *key : bridgeKeys) {
            CFTypeRef ref = property(root, key);
            if (!ref) continue;
            std::printf("%s\n    \"%s\": %s", firstRoot ? "" : ",", key, jsonValue(ref).c_str());
            firstRoot = false;
            CFRelease(ref);
        }
        IOObjectRelease(root);
    }
    std::printf("%s}\n}\n", firstRoot ? "" : "\n  ");
    return 0;
}
