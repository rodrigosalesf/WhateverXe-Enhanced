#include "LabDevice.h"

@protocol XeTiledBuffer <MTLBuffer>
- (id<MTLTexture>)newTiledTextureWithDescriptor:(MTLTextureDescriptor *)d
                                         offset:(NSUInteger)offset bytesPerRow:(NSUInteger)bpr;
@end

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "check failed on line %u: %s\n", __LINE__, #test); return 1; } ++checks; } while(0)
int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 2) return 79;
        id<MTLDevice> dev = openXeGfx(argv[1]);
        if (!dev) return 83;
        unsigned checks = 0;
        MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                   width:10 height:10 mipmapped:NO];
        d.storageMode = MTLStorageModeManaged;
        d.usage = MTLTextureUsageShaderRead;
        id<XeTiledBuffer> buf = (id)[dev newBufferWithLength:4096 options:MTLResourceStorageModeShared];
        CHECK(buf && buf.contents);
        memset(buf.contents,0x57,4096);
        // Public linear views still require the old contract. Test the exact final
        // legal row, a short final row, oversized offset and an overflowing sum.
        CHECK(![buf newTextureWithDescriptor:d offset:0 bytesPerRow:48]);
        for (NSUInteger off = 16; off <= 3616; off += 3600) {
            id<MTLTexture> tex = [buf newTiledTextureWithDescriptor:d offset:off bytesPerRow:48];
            CHECK(tex && tex.buffer == buf && tex.bufferBytesPerRow == 48 && tex.bufferOffset == off);
            CHECK(tex.storageMode == MTLStorageModeShared && d.storageMode == MTLStorageModeManaged);
            CHECK(tex.usage == MTLTextureUsageShaderRead);
        }
        CHECK(![buf newTiledTextureWithDescriptor:d offset:3628 bytesPerRow:48]);
        CHECK(![buf newTiledTextureWithDescriptor:d offset:4096 bytesPerRow:48]);
        CHECK(![buf newTiledTextureWithDescriptor:d offset:NSUIntegerMax-15 bytesPerRow:48]);
        CHECK(![buf newTiledTextureWithDescriptor:d offset:0 bytesPerRow:36]);
        CHECK(![buf newTiledTextureWithDescriptor:d offset:0 bytesPerRow:NSUIntegerMax-3]);
        d.height=86;
        CHECK(![buf newTiledTextureWithDescriptor:d offset:0 bytesPerRow:48]);
        d.height=10;
        d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
        id<MTLTexture> writable = [buf newTiledTextureWithDescriptor:d offset:0 bytesPerRow:48];
        CHECK(writable.buffer != buf);
        d.usage = MTLTextureUsageShaderRead;
        // An offset outside the staged representation keeps the original copy fallback.
        id<MTLTexture> odd = [buf newTiledTextureWithDescriptor:d offset:1 bytesPerRow:48];
        CHECK(odd && odd.buffer != buf && odd.storageMode == MTLStorageModeShared);
        d.mipmapLevelCount=2;
        id<MTLTexture> mip = [buf newTiledTextureWithDescriptor:d offset:0 bytesPerRow:48];
        CHECK(mip && mip.buffer != buf && mip.mipmapLevelCount==2);
        d.mipmapLevelCount=1;
        void *host = NULL;
        CHECK(posix_memalign(&host,4096,4096)==0);
        memset(host,0x58,4096);
        id<XeTiledBuffer> nc = (id)[dev newBufferWithBytesNoCopy:host length:471 options:MTLResourceStorageModeShared
                                            deallocator:^(void *ptr,NSUInteger length){ (void)length;free(ptr); }];
        if (nc) CHECK(![nc newTiledTextureWithDescriptor:d offset:0 bytesPerRow:48]);
        else { free(host); puts("short NoCopy allocation refused"); }
        for (int i=0; i<20; ++i) {
            __weak id src=nil, view=nil;
            @autoreleasepool {
                id<XeTiledBuffer> b=(id)[dev newBufferWithLength:4096 options:MTLResourceStorageModeShared];
                id<MTLTexture> v=[b newTiledTextureWithDescriptor:d offset:16 bytesPerRow:48];
                CHECK(v && v.buffer == b);
                src=b; view=v;
            }
            CHECK(!src && !view);
        }
        for (unsigned i=0;i<4096;++i) if (((uint8_t *)buf.contents)[i]!=0x57) return 2;
        printf("BOUNDS_OK checks=%u source_unchanged=4096 release_pairs=20\n",checks);
        return 0;
    }
}
