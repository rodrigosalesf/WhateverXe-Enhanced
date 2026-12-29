#import "../LabDevice.h"

@protocol XeTiledBuffer <MTLBuffer>
- (id<MTLTexture>)newTiledTextureWithDescriptor:(MTLTextureDescriptor *)d
                                         offset:(NSUInteger)offset bytesPerRow:(NSUInteger)bpr;
@end

// Query only the public getters on the returned texture. The deprecated
// rootResource result is compared by identity without calling methods on it.
static int metadata(id<MTLDevice> device, MTLStorageMode mode) {
    id<XeTiledBuffer> source = (id)[device newBufferWithLength:4096 options:MTLResourceStorageModeShared];
    if (!source || ![source respondsToSelector:@selector(newTiledTextureWithDescriptor:offset:bytesPerRow:)])
        return 84;
    MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                  width:10 height:10 mipmapped:NO];
    desc.storageMode = mode;
    desc.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> tex = [source newTiledTextureWithDescriptor:desc offset:0 bytesPerRow:48];
    if (!tex) return 85;

    id<MTLBuffer> buffer = tex.buffer;
    id<MTLResource> root = tex.rootResource;
    const NSUInteger offset = tex.bufferOffset, stride = tex.bufferBytesPerRow, levels = tex.mipmapLevelCount;
    const BOOL logical = buffer == source && offset == 0 && stride == 48 && levels == 1;
    const BOOL consistent = logical && root == source;
    printf("case=%s src=%lu requested=%lu returned=%lu buffer_is_original=%d root_is_original=%d "
           "root_is_nil=%d root_equals_buffer=%d offset=%lu stride=%lu mips=%lu "
           "logical_fields_match=%d identity_consistent=%d\n",
           mode == MTLStorageModeManaged ? "Managed" : "Shared",
           (unsigned long)source.storageMode, (unsigned long)desc.storageMode, (unsigned long)tex.storageMode,
           buffer == source, root == source, root == nil, root == buffer, (unsigned long)offset,
           (unsigned long)stride, (unsigned long)levels, logical, consistent);
    return consistent ? 0 : 1;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 2) return 79;
        id<MTLDevice> device = openXeGfx(argv[1]);
        if (!device) return 83;
        if (![@(getenv("NVMTL_XE_READONLY_ROW_PITCH") ?: "") isEqualToString:@"1"]) return 86;
        puts("gate=1 BGRA8Unorm 10x10 src_length=4096 usage=ShaderRead offset=0 stride=48 mips=1");
        int managed = metadata(device, MTLStorageModeManaged);
        int shared = metadata(device, MTLStorageModeShared);
        printf("Managed=%d Shared=%d (0=consistent 1=metadata_difference >=79=error)\n",managed,shared);
        return MAX(managed,shared);
    }
}
