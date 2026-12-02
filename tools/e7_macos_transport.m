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

static IOSurfaceRef createSurface(void) {
    size_t row = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, Width * PixelBytes + 16);
    if (row < Width * PixelBytes + 16 || row > MaxAllocation / Height) return NULL;
    size_t allocation = IOSurfaceAlignProperty(kIOSurfaceAllocSize, row * Height);
    if (!validLayout(Width, Height, row, allocation)) return NULL;
    NSDictionary *properties = @{
        (__bridge NSString *)kIOSurfaceWidth: @(Width),
        (__bridge NSString *)kIOSurfaceHeight: @(Height),
        (__bridge NSString *)kIOSurfaceBytesPerElement: @(PixelBytes),
        (__bridge NSString *)kIOSurfaceBytesPerRow: @(row),
        (__bridge NSString *)kIOSurfaceAllocSize: @(allocation),
        (__bridge NSString *)kIOSurfacePixelFormat: @(0x42475241u)
    };
    return IOSurfaceCreate((__bridge CFDictionaryRef)properties);
}

static bool surfaceRoundtrip(void) {
    IOSurfaceRef original = createSurface();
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

// The texture wrapper owns the underlying surface through the public Metal API.
// Managed storage on Intel is intentionally not treated as coherent GPU memory.
// No command queue, GPU copy, replaceRegion or getBytes is used in this test.
static MTLStorageMode textureStorageMode(void) {
#if defined(__arm64__)
    return MTLStorageModeShared;
#else
    return MTLStorageModeManaged;
#endif
}

static MTLTextureDescriptor *surfaceDescriptor(void) {
    MTLTextureDescriptor *descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
        width:Width height:Height mipmapped:NO];
    descriptor.storageMode = textureStorageMode();
    descriptor.usage = MTLTextureUsageShaderRead;
    return descriptor;
}

static bool descriptorValid(MTLTextureDescriptor *descriptor, IOSurfaceRef surface,
                            NSUInteger plane) {
    return descriptor && surface && surfaceLayout(surface) && plane == 0 &&
           descriptor.textureType == MTLTextureType2D &&
           descriptor.pixelFormat == MTLPixelFormatBGRA8Unorm &&
           descriptor.width == Width && descriptor.height == Height &&
           descriptor.depth == 1 && descriptor.arrayLength == 1 &&
           descriptor.mipmapLevelCount == 1 && descriptor.sampleCount == 1 &&
           descriptor.storageMode == textureStorageMode() &&
           descriptor.usage == MTLTextureUsageShaderRead;
}

static bool descriptorControls(void) {
    IOSurfaceRef surface = createSurface();
    if (!surface) return false;
    MTLTextureDescriptor *d = surfaceDescriptor();
    bool ok = descriptorValid(d, surface, 0) &&
              !descriptorValid(d, surface, 1) &&
              !descriptorValid(d, NULL, 0) &&
              !descriptorValid(nil, surface, 0);
    d.width = Width + 1;
    ok = ok && !descriptorValid(d, surface, 0);
    d.width = Width;
    d.pixelFormat = MTLPixelFormatRGBA8Unorm;
    ok = ok && !descriptorValid(d, surface, 0);
    d.pixelFormat = MTLPixelFormatBGRA8Unorm;
    d.storageMode = MTLStorageModePrivate;
    ok = ok && !descriptorValid(d, surface, 0);
    d.storageMode = textureStorageMode();
    d.usage = MTLTextureUsageRenderTarget;
    ok = ok && !descriptorValid(d, surface, 0);
    CFRelease(surface);
    return ok;
}

static id<MTLTexture> wrapSurface(id<MTLDevice> device, IOSurfaceRef surface,
                                  MTLTextureDescriptor *descriptor, NSUInteger plane) {
    if (!device || !descriptorValid(descriptor, surface, plane)) return nil;
    return [device newTextureWithDescriptor:descriptor iosurface:surface plane:plane];
}

static bool textureMatches(id<MTLTexture> texture, id<MTLDevice> device,
                           IOSurfaceID identity) {
    if (!texture || !device || !identity) return false;
    IOSurfaceRef backing = texture.iosurface;
    return backing && IOSurfaceGetID(backing) == identity &&
           surfaceLayout(backing) && texture.device.registryID == device.registryID &&
           texture.iosurfacePlane == 0 && texture.width == Width &&
           texture.height == Height && texture.depth == 1 &&
           texture.textureType == MTLTextureType2D &&
           texture.pixelFormat == MTLPixelFormatBGRA8Unorm &&
           texture.mipmapLevelCount == 1 && texture.arrayLength == 1 &&
           texture.sampleCount == 1 && texture.storageMode == textureStorageMode() &&
           (texture.usage & MTLTextureUsageShaderRead) != 0;
}

static bool textureRoundtrip(id<MTLDevice> device) {
    IOSurfaceRef original = createSurface();
    IOSurfaceRef independent = createSurface();
    if (!original || !independent) {
        if (original) CFRelease(original);
        if (independent) CFRelease(independent);
        return false;
    }
    IOSurfaceID identity = IOSurfaceGetID(original);
    IOSurfaceID other = IOSurfaceGetID(independent);
    bool initialized = identity != 0 && other != 0 && identity != other &&
                       writeSurface(original) && writeSurface(independent);
    // Explicit lifetime extends through the borrowed IOSurface property checks.
    __attribute__((objc_precise_lifetime)) id<MTLTexture> first = nil;
    __attribute__((objc_precise_lifetime)) id<MTLTexture> alias = nil;
    __attribute__((objc_precise_lifetime)) id<MTLTexture> control = nil;
    if (initialized) {
        first = wrapSurface(device, original, surfaceDescriptor(), 0);
        alias = wrapSurface(device, original, surfaceDescriptor(), 0);
        control = wrapSurface(device, independent, surfaceDescriptor(), 0);
    }
    bool ok = initialized && first != alias &&
              textureMatches(first, device, identity) &&
              textureMatches(alias, device, identity) &&
              textureMatches(control, device, other) &&
              !textureMatches(control, device, identity);
    CFRelease(original);
    CFRelease(independent);
    // No exporter CF ownership remains. Drop the first wrapper; the second
    // must keep the original surface alive. This proves CPU handle retention,
    // not GPU-visible aliasing or fence completion.
    first = nil;
    return ok && textureMatches(alias, device, identity) &&
           textureMatches(control, device, other) &&
           readSurface(alias.iosurface) && readSurface(control.iosurface);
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
static id<MTLDevice> selectDevice(uint64_t registryID) {
    id<MTLDevice> selected = nil;
    for (id<MTLDevice> dev in MTLCopyAllDevices()) {
        if (dev.registryID != registryID) continue;
        if (selected) return nil;
        selected = dev;
    }
    return selected;
}

static int inspect(id<MTLDevice> device) {
    if (!device || !device.registryID) return 3;
    uint64_t registryID = device.registryID;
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
            if (!descriptorControls()) return 1;
            puts("TEXTURE_DESCRIPTOR_CONTROLS_PASS");
            return 0;
        }
        if (argc == 2 && strcmp(argv[1], "--reference-texture-test") == 0) {
            NSArray<id<MTLDevice>> *devices = MTLCopyAllDevices();
            if (devices.count != 1 || !devices[0].registryID) {
                puts("REFERENCE_TEXTURE_NOT_RUN; NO_UNAMBIGUOUS_METAL_DEVICE");
                return 77;
            }
            if (!textureRoundtrip(devices[0])) {
                fputs("reference texture backing/lifetime FAIL\n", stderr);
                return 1;
            }
            puts("REFERENCE_TEXTURE_BACKING_PASS; 64/64 CPU pixels; NO_GPU_SUBMISSION");
            return 0;
        }
        uint64_t idValue = 0;
        if (argc != 3 ||
            (strcmp(argv[1], "--registry-id") != 0 && strcmp(argv[1], "--wrap-46a3") != 0) ||
            !parseID(argv[2], &idValue)) return 2;
        id<MTLDevice> selected = selectDevice(idValue);
        int result = inspect(selected);
        if (result != 0) {
            fputs("exact 46A3 registry ancestry not established; refused\n", stderr);
            return result;
        }
        if (strcmp(argv[1], "--registry-id") == 0) return 0;
        if (!textureRoundtrip(selected)) {
            fputs("46A3 texture backing/lifetime FAIL\n", stderr);
            return 1;
        }
        puts("EXACT_46A3_TEXTURE_BACKING_PASS; 64/64 CPU pixels; NO_GPU_SUBMISSION");
        return 0;
    }
}
