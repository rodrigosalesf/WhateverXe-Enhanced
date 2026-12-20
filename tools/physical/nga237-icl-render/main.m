#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <mach-o/dyld.h>
#import <objc/runtime.h>
#import <simd/simd.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { Side = 16, BytesPerRow = 256 };

typedef struct {
    simd_float4 bounds;
    simd_float4 color;
} Rectangle;

typedef struct {
    uint8_t channels[4];
} Pixel;

_Static_assert(sizeof(Rectangle) == 32, "Metal rectangle record layout");
_Static_assert(sizeof(Pixel) == 4, "RGBA8Unorm layout");

static const Pixel red = {{255, 0, 0, 255}};
static const Pixel green = {{0, 255, 0, 255}};
static const Pixel blue = {{0, 0, 255, 255}};
static const Pixel black = {{0, 0, 0, 255}};

static int fail(const char *phase, NSError *error) {
    const char *description = error.localizedDescription.UTF8String;
    fprintf(stderr, "FAIL phase=%s domain=%s code=%ld detail=%s\n", phase,
            error.domain.UTF8String ?: "-", (long)error.code, description ?: "unavailable");
    return 1;
}

static BOOL isCandidate(id<MTLDevice> device) {
    const char *driver = class_getImageName(object_getClass(device));
    BOOL front = NO;
    for (uint32_t i = 0; i < _dyld_image_count(); ++i) {
        const char *image = _dyld_get_image_name(i);
        if (image && strstr(image, "/NootedYellowICLMTLDriver.bundle/Contents/MacOS/NootedYellowICLMTLDriver")) {
            front = YES;
            break;
        }
    }
    printf("driver=%s icl_translation_front=%d\n", driver ?: "unknown", front);
    return front && driver &&
        strstr(driver, "/AppleIntelICLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelICLGraphicsMTLDriver");
}

static BOOL submit(id<MTLCommandQueue> queue, id<MTLRenderPipelineState> pipeline,
                   id<MTLIndirectCommandBuffer> icb, NSRange range, id<MTLBuffer> geometry,
                   Pixel left, Pixel right, const char *phase) {
    id<MTLDevice> device = queue.device;
    MTLTextureDescriptor *textureDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:Side height:Side mipmapped:NO];
    textureDesc.usage = MTLTextureUsageRenderTarget;
    textureDesc.storageMode = MTLStorageModePrivate;
    id<MTLTexture> texture = [device newTextureWithDescriptor:textureDesc];
    id<MTLBuffer> readback = [device newBufferWithLength:BytesPerRow * Side options:MTLResourceStorageModeShared];
    id<MTLCommandBuffer> command = [queue commandBuffer];
    if (!texture || !readback || !command) {
        fail(phase, nil);
        return NO;
    }
    memset(readback.contents, 0xB7, readback.length);

    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = texture;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    id<MTLRenderCommandEncoder> render = [command renderCommandEncoderWithDescriptor:pass];
    if (!render) {
        fail(phase, nil);
        return NO;
    }
    [render setRenderPipelineState:pipeline];
    if (icb) {
        [render useResource:geometry usage:MTLResourceUsageRead stages:MTLRenderStageVertex];
        [render executeCommandsInBuffer:icb withRange:range];
    } else {
        // Only the separately requested direct-control mode can enter this arm.
        for (NSUInteger slot = 0; slot < 2; ++slot) {
            [render setVertexBuffer:geometry offset:slot * sizeof(Rectangle) atIndex:0];
            [render drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
        }
    }
    [render endEncoding];

    id<MTLBlitCommandEncoder> blit = [command blitCommandEncoder];
    if (!blit) {
        fail(phase, nil);
        return NO;
    }
    [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
        sourceSize:MTLSizeMake(Side, Side, 1) toBuffer:readback destinationOffset:0
        destinationBytesPerRow:BytesPerRow destinationBytesPerImage:0];
    [blit endEncoding];

    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [command addCompletedHandler:^(id<MTLCommandBuffer> completed) {
        (void)completed;
        dispatch_semaphore_signal(done);
    }];
    [command commit];
    if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC)) ||
        command.status != MTLCommandBufferStatusCompleted) {
        fail(phase, command.error);
        return NO;
    }

    const uint8_t *bytes = readback.contents;
    for (size_t y = 0; y < Side; ++y) {
        for (size_t x = 0; x < Side; ++x) {
            const Pixel expected = x < Side / 2 ? left : right;
            const uint8_t *pixel = bytes + BytesPerRow * y + sizeof(Pixel) * x;
            if (memcmp(pixel, &expected, sizeof(Pixel))) {
                fprintf(stderr, "FAIL phase=%s x=%zu y=%zu rgba=%u,%u,%u,%u expected=%u,%u,%u,%u\n",
                    phase, x, y, pixel[0], pixel[1], pixel[2], pixel[3],
                    expected.channels[0], expected.channels[1], expected.channels[2], expected.channels[3]);
                return NO;
            }
        }
    }
    printf("PASS phase=%s pixels=%d\n", phase, Side * Side);
    return YES;
}

static void record(id<MTLIndirectCommandBuffer> icb, NSUInteger slot, id<MTLBuffer> geometry, NSUInteger index) {
    id<MTLIndirectRenderCommand> command = [icb indirectRenderCommandAtIndex:slot];
    [command setVertexBuffer:geometry offset:index * sizeof(Rectangle) atIndex:0];
    [command drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6 instanceCount:1 baseInstance:0];
}

static int run(id<MTLDevice> device, NSURL *shader, BOOL control, BOOL diagnose) {
    if (!isCandidate(device) && !control && !diagnose) {
        fprintf(stderr, "BLOCKED phase=runtime-admission required=NootedYellow-ICL-front+AppleIntelICL-device\n");
        return 77;
    }
    id<MTLCommandQueue> first = [device newCommandQueue];
    id<MTLCommandQueue> second = [device newCommandQueue];
    const Rectangle rectangles[] = {
        {{-1, -1, 0, 1}, {1, 0, 0, 1}},
        {{0, -1, 1, 1}, {0, 1, 0, 1}},
        {{0, -1, 1, 1}, {0, 0, 1, 1}}
    };
    id<MTLBuffer> geometry = [device newBufferWithBytes:rectangles length:sizeof(rectangles) options:MTLResourceStorageModeShared];
    if (!first || !second || !geometry) {
        return fail("setup", nil);
    }

    NSError *error = nil;
    id<MTLLibrary> library = [device newLibraryWithURL:shader error:&error];
    if (!library) {
        return fail("shader-library", error);
    }
    MTLRenderPipelineDescriptor *request = [MTLRenderPipelineDescriptor new];
    request.vertexFunction = [library newFunctionWithName:@"wexICBVertex"];
    request.fragmentFunction = [library newFunctionWithName:@"wexICBFragment"];
    if (!request.vertexFunction || !request.fragmentFunction) {
        return fail("shader-entry-points", nil);
    }
    request.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
    request.supportIndirectCommandBuffers = !control;
    id<MTLRenderPipelineState> pipeline = [device newRenderPipelineStateWithDescriptor:request error:&error];
    if (!control && pipeline && !pipeline.supportIndirectCommandBuffers) {
        error = [NSError errorWithDomain:@"WexRenderICB" code:1
                                userInfo:@{NSLocalizedDescriptionKey: @"Metal did not return an ICB-compatible pipeline"}];
        pipeline = nil;
    }
    if (control && !pipeline) {
        return fail("direct-pipeline", error);
    }
    if (!control) {
        if (pipeline) {
            printf("PASS phase=native-pipeline supportIndirectCommandBuffers=true\n");
        } else {
            fail("native-pipeline", error);
        }
    }
    id<MTLIndirectCommandBuffer> icb = nil;
    if (!control) {
        MTLIndirectCommandBufferDescriptor *descriptor = [MTLIndirectCommandBufferDescriptor new];
        descriptor.commandTypes = MTLIndirectCommandTypeDraw;
        descriptor.inheritPipelineState = YES;
        descriptor.inheritBuffers = NO;
        descriptor.maxVertexBufferBindCount = 1;
        descriptor.maxFragmentBufferBindCount = 0;
        icb = [device newIndirectCommandBufferWithDescriptor:descriptor maxCommandCount:2 options:MTLResourceStorageModeShared];
        if (!icb || icb.size != 2 || icb.device != device) {
            fail("native-allocation", nil);
            icb = nil;
        } else {
            printf("PASS phase=native-allocation capacity=2\n");
        }
        if (!pipeline || !icb) {
            fprintf(stderr, "BLOCKED phase=native-readback reset=not-reached\n");
            return 1;
        }
    }
    if (control) {
        return submit(first, pipeline, nil, NSMakeRange(0, 2), geometry, red, green, "direct-control") ? 0 : 1;
    }

    [icb resetWithRange:NSMakeRange(0, 2)];
    record(icb, 0, geometry, 0);
    record(icb, 1, geometry, 1);
    if (!submit(first, pipeline, icb, NSMakeRange(0, 2), geometry, red, green, "native-both") ||
        !submit(second, pipeline, icb, NSMakeRange(1, 1), geometry, black, green, "native-range")) {
        return 1;
    }
    [icb resetWithRange:NSMakeRange(1, 1)];
    if (!submit(second, pipeline, icb, NSMakeRange(0, 2), geometry, red, black, "native-reset")) {
        return 1;
    }
    record(icb, 1, geometry, 2);
    if (!submit(first, pipeline, icb, NSMakeRange(0, 2), geometry, red, blue, "native-rerecord")) {
        return 1;
    }
    printf("PASS %s registry=0x%" PRIx64 " native_render_pixels=%d reset=verified rerecord=verified\n",
        diagnose ? "diagnostic-runtime" : "isolated-icl-runtime", device.registryID, 4 * Side * Side);
    return 0;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        if (argc < 3 || argc > 4) {
            fprintf(stderr, "usage: %s 0xREGISTRY Render.metallib [--control|--diagnose]\n", argv[0]);
            return 64;
        }
        BOOL control = argc == 4 && strcmp(argv[3], "--control") == 0;
        BOOL diagnose = argc == 4 && strcmp(argv[3], "--diagnose") == 0;
        if (argc == 4 && !control && !diagnose) {
            return 64;
        }
        const char *idText = argv[1];
        if (strncmp(idText, "0x", 2) || !idText[2] || idText[2] == '+' || idText[2] == '-') {
            return 64;
        }
        for (const char *ch = idText + 2; *ch; ++ch) {
            if (!((*ch >= '0' && *ch <= '9') || (*ch >= 'a' && *ch <= 'f') || (*ch >= 'A' && *ch <= 'F'))) {
                return 64;
            }
        }
        errno = 0;
        uint64_t registry = strtoull(idText + 2, NULL, 16);
        if (errno || !registry) {
            return 64;
        }
        for (id<MTLDevice> device in MTLCopyAllDevices()) {
            if (device.registryID == registry) {
                NSString *path = [[NSFileManager defaultManager] stringWithFileSystemRepresentation:argv[2] length:strlen(argv[2])];
                return run(device, [NSURL fileURLWithPath:path], control, diagnose);
            }
        }
        return fail("registry-device", nil);
    }
}
