#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <objc/runtime.h>
#import <dlfcn.h>

// Resolve the effective method of a real receiver. Private entries are inspected, never invoked.
static void reportOwner(id receiver, NSString *selectorName) {
    Method method = class_getInstanceMethod(object_getClass(receiver), NSSelectorFromString(selectorName));
    Dl_info image = {0};
    const void *entry = method ? (const void *)method_getImplementation(method) : NULL;
    if (!entry || !dladdr(entry, &image) || !image.dli_fbase || !image.dli_fname) {
        printf("owner receiver=%s selector=%s unresolved\n", object_getClassName(receiver), selectorName.UTF8String);
        return;
    }
    const char *basename = strrchr(image.dli_fname, '/');
    printf("owner receiver=%s selector=%s image=%s offset=0x%llx\n", object_getClassName(receiver),
           selectorName.UTF8String, basename ? basename + 1 : image.dli_fname,
           (unsigned long long)((uintptr_t)entry - (uintptr_t)image.dli_fbase));
}

static void reportICBOwners(id<MTLDevice> device) {
    reportOwner(device, @"newIndirectCommandBufferWithDescriptor:maxCommandCount:options:");
    reportOwner(device, @"newIndirectCommandBufferWithDescriptor:maxCount:options:");
    reportOwner(device, @"newIndirectRenderCommandEncoderWithBuffer:");
    reportOwner(device, @"newIndirectComputeCommandEncoderWithBuffer:");
    id<MTLCommandQueue> queue = [device newCommandQueue];
    id<MTLCommandBuffer> command = [queue commandBuffer];
    id<MTLComputeCommandEncoder> compute = [command computeCommandEncoder];
    if (compute) {
        reportOwner(compute, @"executeCommandsInBuffer:withRange:");
        reportOwner(compute, @"executeCommandsInBuffer:indirectBuffer:indirectBufferOffset:");
        [compute endEncoding];
    }

    MTLTextureDescriptor *texture = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:1 height:1 mipmapped:NO];
    texture.usage = MTLTextureUsageRenderTarget;
    texture.storageMode = MTLStorageModePrivate;
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = [device newTextureWithDescriptor:texture];
    if (!pass.colorAttachments[0].texture) return;
    id<MTLRenderCommandEncoder> render = [command renderCommandEncoderWithDescriptor:pass];
    if (render) {
        reportOwner(render, @"executeCommandsInBuffer:withRange:");
        reportOwner(render, @"executeCommandsInBuffer:indirectBuffer:indirectBufferOffset:");
        [render endEncoding];
    }
}

static void archiveTargets(id<MTLDevice> device, NSString *archiveCandidate) {
    SEL selector = NSSelectorFromString(@"targetDeviceArchitecture");
    Method method = class_getInstanceMethod(object_getClass(device), selector);
    if (!method || strcmp(method_getTypeEncoding(method), "@16@0:8") != 0) {
        printf("targetDeviceArchitecture ABI unavailable\n");
        return;
    }
    id (*getTarget)(id, SEL) = (void *)method_getImplementation(method);
    id target = getTarget(device, selector);
    printf("targetDeviceArchitecture=%s\n", target ? class_getName(object_getClass(target)) : "nil");
    for (NSString *mode in @[@"empty-descriptor", @"open-file"]) {
        MTLBinaryArchiveDescriptor *descriptor = [MTLBinaryArchiveDescriptor new];
        if (![mode isEqualToString:@"empty-descriptor"]) {
            descriptor.url = [NSURL fileURLWithPath:archiveCandidate];
        }
        NSError *error = nil;
        id<MTLBinaryArchive> archive = [device newBinaryArchiveWithDescriptor:descriptor error:&error];
        printf("archive %s result=%s domain=%s code=%ld\n", mode.UTF8String,
               archive ? "created" : "nil", error.domain.UTF8String ?: "-",
               (long)error.code);
    }
}

static void minimalPipelines(id<MTLDevice> device) {
    NSString *source = @"#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "kernel void emptyCS() {}\n"
        "kernel void boundCS(device uint *out [[buffer(0)]], uint id [[thread_position_in_grid]]) { out[id] = id; }\n"
        "vertex float4 bareVS(uint i [[vertex_id]]) { return float4(float(i & 1), float(i >> 1), 0.25, 1.0); }\n"
        "fragment float4 bareFS() { return float4(1,0,0,1); }\n";
    NSError *error = nil;
    id<MTLLibrary> library = [device newLibraryWithSource:source options:nil error:&error];
    if (!library) {
        printf("minimal library compilation failed domain=%s code=%ld\n", error.domain.UTF8String, (long)error.code);
        return;
    }

    for (NSNumber *flag in @[@NO, @YES]) {
        BOOL icb = flag.boolValue;
        for (NSString *name in @[@"emptyCS", @"boundCS"]) {
            for (NSNumber *aligned in @[@NO, @YES]) {
                MTLComputePipelineDescriptor *compute = [MTLComputePipelineDescriptor new];
                compute.computeFunction = [library newFunctionWithName:name];
                compute.supportIndirectCommandBuffers = icb;
                compute.threadGroupSizeIsMultipleOfThreadExecutionWidth = aligned.boolValue;
                error = nil;
                id<MTLComputePipelineState> cs = [device newComputePipelineStateWithDescriptor:compute
                    options:MTLPipelineOptionNone reflection:nil error:&error];
                printf("compute function=%s aligned=%d icb=%d result=%s domain=%s code=%ld detail=%s\n",
                       name.UTF8String, aligned.boolValue, icb, cs ? "created" : "nil",
                       error.domain.UTF8String ?: "-", (long)error.code, error.localizedDescription.UTF8String ?: "-");
            }
        }

        for (NSString *kind in @[@"color", @"depth"]) {
            MTLRenderPipelineDescriptor *render = [MTLRenderPipelineDescriptor new];
            render.vertexFunction = [library newFunctionWithName:@"bareVS"];
            render.supportIndirectCommandBuffers = icb;
            if ([kind isEqualToString:@"color"]) {
                render.fragmentFunction = [library newFunctionWithName:@"bareFS"];
                render.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
            } else {
                render.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
            }
            error = nil;
            id<MTLRenderPipelineState> rs = [device newRenderPipelineStateWithDescriptor:render error:&error];
            printf("minimal %s icb=%d result=%s domain=%s code=%ld detail=%s\n", kind.UTF8String,
                   icb, rs ? "created" : "nil", error.domain.UTF8String ?: "-", (long)error.code,
                   error.localizedDescription.UTF8String ?: "-");
        }
    }
}

static void allocateCommands(id<MTLDevice> device) {
    for (NSNumber *type in @[@(MTLIndirectCommandTypeConcurrentDispatch), @(MTLIndirectCommandTypeDraw)]) {
        BOOL compute = type.unsignedIntegerValue == MTLIndirectCommandTypeConcurrentDispatch;
        for (NSNumber *pipeline in @[@NO, @YES]) {
            for (NSNumber *buffers in @[@NO, @YES]) {
                MTLIndirectCommandBufferDescriptor *descriptor = [MTLIndirectCommandBufferDescriptor new];
                descriptor.commandTypes = type.unsignedIntegerValue;
                descriptor.inheritPipelineState = pipeline.boolValue;
                descriptor.inheritBuffers = buffers.boolValue;
                if (!descriptor.inheritBuffers) {
                    if (compute) {
                        descriptor.maxKernelBufferBindCount = 1;
                    } else {
                        descriptor.maxVertexBufferBindCount = 1;
                        descriptor.maxFragmentBufferBindCount = 1;
                    }
                }
                id<MTLIndirectCommandBuffer> commands = [device newIndirectCommandBufferWithDescriptor:descriptor
                    maxCommandCount:2 options:0];
                printf("icb-allocation kind=%s inherited-pipeline=%d inherited-buffers=%d capacity=%lu\n",
                       compute ? "compute" : "render", pipeline.boolValue, buffers.boolValue,
                       (unsigned long)commands.size);
            }
        }
    }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 3) return 2;
        BOOL icbOnly = strcmp(argv[2], "--icb-only") == 0;
        char *end = NULL;
        errno = 0;
        uint64_t registry = strtoull(argv[1], &end, 0);
        if (errno || end == argv[1] || *end || !registry || argv[1][0] == '-') return 2;
        for (id<MTLDevice> device in MTLCopyAllDevices()) {
            if (device.registryID != registry) continue;
            printf("gpu=%s registry=0x%llx mac2=%d\n", device.name.UTF8String,
                   device.registryID, [device supportsFamily:MTLGPUFamilyMac2]);
            if (icbOnly) {
                reportICBOwners(device);
            } else {
                archiveTargets(device, [NSString stringWithUTF8String:argv[2]]);
            }
            allocateCommands(device);
            minimalPipelines(device);
            return 0;
        }
        fprintf(stderr, "Metal device 0x%llx not found\n", registry);
        return 2;
    }
}
