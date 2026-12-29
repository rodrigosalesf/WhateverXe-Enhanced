#pragma once
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <IOKit/IOKitLib.h>
#import <objc/message.h>
#import <objc/runtime.h>
#include <dlfcn.h>

static BOOL isAcerIGPU(io_registry_entry_t entry) {
    CFTypeRef value = IORegistryEntryCreateCFProperty(entry, CFSTR("compatible"), kCFAllocatorDefault, 0);
    if (!value) return NO;
    BOOL found = NO;
    if (CFGetTypeID(value) == CFDataGetTypeID()) {
        const char *data = (const char *)CFDataGetBytePtr(value);
        size_t length = (size_t)CFDataGetLength(value);
        while (length) {
            size_t count = strnlen(data, length);
            if (count == sizeof("pci8086,46a3") - 1 && !memcmp(data, "pci8086,46a3", count)) {
                found = YES;
                break;
            }
            if (count == length) break;
            data += count + 1;
            length -= count + 1;
        }
    }
    CFRelease(value);
    return found;
}

static id<MTLDevice> openXeGfx(const char *path) {
    char expected[PATH_MAX], actual[PATH_MAX];
    if (!realpath(path, expected) || !dlopen(expected, RTLD_NOW | RTLD_LOCAL)) {
        fprintf(stderr, "Cannot load %s\n", path);
        return nil;
    }
    Class cls = NSClassFromString(@"XeMTLDevice");
    SEL init = NSSelectorFromString(@"initWithAcceleratorPort:");
    Method method = class_getInstanceMethod(cls, init);
    Dl_info info;
    if (!method || !dladdr((void *)method_getImplementation(method), &info) ||
        !realpath(info.dli_fname, actual) || strcmp(expected, actual)) {
        fprintf(stderr, "XeMTLDevice did not resolve to %s\n", expected);
        return nil;
    }

    io_iterator_t services = 0;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("NMXAccel"), &services)) return nil;
    id<MTLDevice> result = nil;
    for (io_service_t accelerator; !result && (accelerator = IOIteratorNext(services)); IOObjectRelease(accelerator)) {
        io_registry_entry_t entry = accelerator;
        IOObjectRetain(entry);
        while (entry && !IOObjectConformsTo(entry, "IOPCIDevice")) {
            io_registry_entry_t parent = 0;
            IORegistryEntryGetParentEntry(entry, kIOServicePlane, &parent);
            IOObjectRelease(entry);
            entry = parent;
        }
        const BOOL matches = entry && isAcerIGPU(entry);
        if (entry) IOObjectRelease(entry);
        uint64_t registryID = 0;
        if (!matches || IORegistryEntryGetRegistryEntryID(accelerator, &registryID)) continue;
        result = ((id(*)(id, SEL, mach_port_t))objc_msgSend)([cls alloc], init, accelerator);
        if (result.registryID != registryID) result = nil;
    }
    IOObjectRelease(services);
    if (result) printf("pci=8086:46a3 registry=0x%llx class=%s plugin=%s\n",
                       (unsigned long long)result.registryID, object_getClassName(result), actual);
    return result;
}
