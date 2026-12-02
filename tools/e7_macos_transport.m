// SPDX-License-Identifier: BSD-3-Clause
// Standalone macOS public-API transport foundation. No accelerator user-client
// open, private selectors, GPU submission, kernel hooks or capability claims.
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#import <IOSurface/IOSurface.h>
#import <Metal/Metal.h>
#include <mach/mach.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { Width = 8, Height = 4, PixelBytes = 4, MaxAllocation = 1024 * 1024 };

static bool validLayout(size_t width, size_t height, size_t row, size_t allocation) {
    return width == Width && height == Height &&
           row >= Width * PixelBytes && row <= MaxAllocation / Height &&
           allocation >= row * Height && allocation <= MaxAllocation;
}

static uint8_t expectedByte(size_t x, size_t y, size_t channel) {
    // BGRA8, asymmetric integer pattern; tests row addressing and channel order.
    const uint8_t channels[] = {(uint8_t)(x * 17 + y), (uint8_t)(y * 43 + x),
                                (uint8_t)(x * 9 + y * 7), 255};
    return channels[channel];
}

static bool verifyBytes(const uint8_t *base, size_t row, size_t length) {
    if (!base || !validLayout(Width, Height, row, length)) return false;
    for (size_t y = 0; y < Height; ++y) {
        for (size_t x = 0; x < Width; ++x)
            for (size_t c = 0; c < PixelBytes; ++c)
                if (base[y * row + x * PixelBytes + c] != expectedByte(x, y, c))
                    return false;
        for (size_t offset = Width * PixelBytes; offset < row; ++offset)
            if (base[y * row + offset] != 0xA5) return false;
    }
    return true;
}

static void fillBytes(uint8_t *base, size_t row) {
    for (size_t y = 0; y < Height; ++y) {
        memset(base + y * row, 0xA5, row);
        for (size_t x = 0; x < Width; ++x)
            for (size_t c = 0; c < PixelBytes; ++c)
                base[y * row + x * PixelBytes + c] = expectedByte(x, y, c);
    }
}

static bool layoutControls(void) {
    uint8_t bytes[64 * Height];
    fillBytes(bytes, 64);
    if (!verifyBytes(bytes, 64, sizeof(bytes))) return false;
    bytes[0] ^= 1;
    if (verifyBytes(bytes, 64, sizeof(bytes))) return false;
    bytes[0] ^= 1;
    bytes[Width * PixelBytes] ^= 1;
    if (verifyBytes(bytes, 64, sizeof(bytes))) return false;
    return !verifyBytes(NULL, 64, sizeof(bytes)) &&
           !verifyBytes(bytes, 64, sizeof(bytes) - 1) &&
           !validLayout(0, Height, 64, sizeof(bytes)) &&
           !validLayout(Width, Height, 31, sizeof(bytes)) &&
           !validLayout(Width, Height, SIZE_MAX, SIZE_MAX);
}

static bool surfaceLayout(IOSurfaceRef surface) {
    return IOSurfaceGetPlaneCount(surface) == 0 &&
           IOSurfaceGetBytesPerElement(surface) == PixelBytes &&
           IOSurfaceGetPixelFormat(surface) == 0x42475241u && // 'BGRA'
           validLayout(IOSurfaceGetWidth(surface), IOSurfaceGetHeight(surface),
                       IOSurfaceGetBytesPerRow(surface), IOSurfaceGetAllocSize(surface));
}

// Caller owns both handles. CPU-only: a successful IOSurface unlock is NOT
// an accelerator completion fence. No pointer survives either lock interval.
static bool writeSurface(IOSurfaceRef surface) {
    if (!surfaceLayout(surface)) return false;
    if (IOSurfaceLock(surface, 0, NULL) != KERN_SUCCESS) return false;
    uint8_t *base = IOSurfaceGetBaseAddress(surface);
    if (base) fillBytes(base, IOSurfaceGetBytesPerRow(surface));
    kern_return_t status = IOSurfaceUnlock(surface, 0, NULL);
    return base != NULL && status == KERN_SUCCESS;
}

static bool readSurface(IOSurfaceRef surface) {
    if (!surfaceLayout(surface)) return false;
    if (IOSurfaceLock(surface, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS) return false;
    bool ok = verifyBytes(IOSurfaceGetBaseAddress(surface),
                          IOSurfaceGetBytesPerRow(surface), IOSurfaceGetAllocSize(surface));
    kern_return_t status = IOSurfaceUnlock(surface, kIOSurfaceLockReadOnly, NULL);
    return ok && status == KERN_SUCCESS;
}

static bool surfaceRoundtrip(void) {
    size_t row = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, Width * PixelBytes + 16);
    if (row < Width * PixelBytes + 16 || row > MaxAllocation / Height) return false;
    size_t allocation = IOSurfaceAlignProperty(kIOSurfaceAllocSize, row * Height);
    if (!validLayout(Width, Height, row, allocation)) return false;
    NSDictionary *properties = @{
        (__bridge NSString *)kIOSurfaceWidth: @(Width),
        (__bridge NSString *)kIOSurfaceHeight: @(Height),
        (__bridge NSString *)kIOSurfaceBytesPerElement: @(PixelBytes),
        (__bridge NSString *)kIOSurfaceBytesPerRow: @(row),
        (__bridge NSString *)kIOSurfaceAllocSize: @(allocation),
        (__bridge NSString *)kIOSurfacePixelFormat: @(0x42475241u)
    };
    IOSurfaceRef original = IOSurfaceCreate((__bridge CFDictionaryRef)properties);
    if (!original) return false;
    bool ok = false;
    if (writeSurface(original)) {
        mach_port_t port = IOSurfaceCreateMachPort(original);
        if (MACH_PORT_VALID(port)) {
            IOSurfaceRef imported = IOSurfaceLookupFromMachPort(port);
            kern_return_t released = mach_port_deallocate(mach_task_self(), port);
            if (imported) {
                bool same = IOSurfaceGetID(original) == IOSurfaceGetID(imported);
                // Drop exporter before verifying the imported handle's lifetime.
                CFRelease(original);
                original = NULL;
                ok = released == KERN_SUCCESS && same && readSurface(imported);
                CFRelease(imported);
            }
        }
    }
    if (original) CFRelease(original);
    return ok;
}

static bool parseID(const char *input, uint64_t *result) {
    if (!input || !*input || !result) return false;
    uint64_t value = 0;
    size_t count = 0;
    for (const unsigned char *p = (const unsigned char *)input; *p; ++p) {
        if (++count > 20 || *p < '0' || *p > '9') return false;
        unsigned digit = *p - '0';
        if (value > (UINT64_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    if (!value) return false;
    *result = value;
    return true;
}

static bool pciWord(io_registry_entry_t entry, CFStringRef key, uint32_t *word) {
    CFTypeRef value = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    if (!value) return false;
    bool ok = CFGetTypeID(value) == CFDataGetTypeID() &&
              CFDataGetLength((CFDataRef)value) == 4;
    if (ok) {
        const UInt8 *bytes = CFDataGetBytePtr((CFDataRef)value);
        *word = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
                ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    }
    CFRelease(value);
    return ok;
}

// IORegistry matching consumes the dictionary. Require exactly one service
// and a single-parent chain; stop on ambiguity, malformed properties or cycles.
static int inspect(uint64_t registryID) {
    unsigned metalMatches = 0;
    for (id<MTLDevice> dev in MTLCopyAllDevices())
        if (dev.registryID == registryID) ++metalMatches;
    if (metalMatches != 1) return 3;
    CFMutableDictionaryRef match = IORegistryEntryIDMatching(registryID);
    if (!match) return 3;
    io_iterator_t iterator = IO_OBJECT_NULL;
    if (IOServiceGetMatchingServices(MACH_PORT_NULL, match, &iterator) != KERN_SUCCESS ||
        !iterator) return 3;
    io_registry_entry_t entry = IOIteratorNext(iterator);
    io_registry_entry_t duplicate = IOIteratorNext(iterator);
    IOObjectRelease(iterator);
    if (!entry || duplicate) {
        if (entry) IOObjectRelease(entry);
        if (duplicate) IOObjectRelease(duplicate);
        return 3;
    }
    uint64_t seen[32] = {0};
    int result = 3;
    for (size_t depth = 0; entry && depth < 32; ++depth) {
        uint64_t actual = 0;
        if (IORegistryEntryGetRegistryEntryID(entry, &actual) != KERN_SUCCESS ||
            !actual || (depth == 0 && actual != registryID)) break;
        bool cycle = false;
        for (size_t i = 0; i < depth; ++i) if (seen[i] == actual) cycle = true;
        if (cycle) break;
        seen[depth] = actual;
        if (IOObjectConformsTo(entry, "IOPCIDevice")) {
            uint32_t vendor = 0, device = 0;
            if (pciWord(entry, CFSTR("vendor-id"), &vendor) &&
                pciWord(entry, CFSTR("device-id"), &device) &&
                vendor == 0x8086u && device == 0x46A3u) {
                printf("{\"schema\":1,\"pci_vendor\":\"8086\",\"pci_device\":\"46a3\","
                       "\"ancestor_depth\":%zu,\"registry_match\":true,"
                       "\"user_client_opened\":false,\"gpu_submission\":false,"
                       "\"native_transport_qualified\":false}\n", depth);
                result = 0;
            }
            break;
        }
        io_iterator_t parents = IO_OBJECT_NULL;
        if (IORegistryEntryGetParentIterator(entry, kIOServicePlane, &parents) != KERN_SUCCESS ||
            !parents) break;
        io_registry_entry_t parent = IOIteratorNext(parents);
        io_registry_entry_t other = IOIteratorNext(parents);
        IOObjectRelease(parents);
        IOObjectRelease(entry);
        entry = IO_OBJECT_NULL;
        if (other) {
            IOObjectRelease(other);
            if (parent) IOObjectRelease(parent);
            break;
        }
        entry = parent;
    }
    if (entry) IOObjectRelease(entry);
    return result;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        if (argc == 2 && strcmp(argv[1], "--self-test") == 0) {
            uint64_t parsed = 0;
            if (!layoutControls() || !parseID("18446744073709551615", &parsed) ||
                parsed != UINT64_MAX || parseID("18446744073709551616", &parsed) ||
                parseID("0", &parsed) || parseID("-1", &parsed) ||
                parseID("12x", &parsed) || parseID("", &parsed)) {
                fputs("host layout/identity controls FAIL\n", stderr);
                return 1;
            }
            puts("HOST_LAYOUT_IDENTITY_PASS");
            if (!surfaceRoundtrip()) {
                fputs("IOSurface handle/lifetime/readback FAIL\n", stderr);
                return 1;
            }
            puts("IOSURFACE_CPU_ROUNDTRIP_PASS; 32/32 pixels; row guards PASS; NO_GPU_SUBMISSION");
            return 0;
        }
        uint64_t idValue = 0;
        if (argc != 3 || strcmp(argv[1], "--registry-id") != 0 ||
            !parseID(argv[2], &idValue)) return 2;
        int result = inspect(idValue);
        if (result != 0) fputs("exact 46A3 registry ancestry not established; refused\n", stderr);
        return result;
    }
}
