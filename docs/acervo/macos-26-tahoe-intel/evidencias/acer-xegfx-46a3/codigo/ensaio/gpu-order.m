// Observe the same byte pattern through native and repacked read-only views.
// All producer and consumer work is encoded through public Metal command encoders.
#import "LabDevice.h"
#include <stdlib.h>
#include <string.h>
@protocol TileBuffer <MTLBuffer>
- (id<MTLTexture>)newTiledTextureWithDescriptor:(MTLTextureDescriptor *)d
                                         offset:(NSUInteger)offset bytesPerRow:(NSUInteger)stride;
@end
#define NEED(ok) do { if(!(ok)){ fprintf(stderr,"failed line %d: %s\n",__LINE__,#ok); exit(72); } }while(0)
enum { W=1180, H=1180, ROW=4*W, DST=4864, EPOCHS=4 };
static void copyIn(id<MTLCommandBuffer> cb,id<MTLBuffer> input,id<MTLBuffer> b) {
    id<MTLBlitCommandEncoder> encoder=[cb blitCommandEncoder]; NEED(encoder);
    [encoder copyFromBuffer:input sourceOffset:0 toBuffer:b destinationOffset:0 size:b.length];
    [encoder endEncoding];
}
static void extract(id<MTLCommandBuffer> cb,id<MTLTexture> t,id<MTLBuffer> out) {
    id<MTLBlitCommandEncoder> enc=[cb blitCommandEncoder]; NEED(enc);
    [enc copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
              sourceSize:MTLSizeMake(W,H,1) toBuffer:out destinationOffset:0
   destinationBytesPerRow:DST destinationBytesPerImage:DST*H];
    [enc endEncoding];
}
static void complete(id<MTLCommandBuffer> c) {
    [c waitUntilCompleted]; NEED(c.status==MTLCommandBufferStatusCompleted);
}
static int run(id<MTLDevice> d,int pitch,NSString *mode) {
    BOOL separate=[mode isEqualToString:@"event"] || [mode isEqualToString:@"done"];
    BOOL same=[mode isEqualToString:@"inline"] || [mode isEqualToString:@"split"];
    BOOL ordered=[mode isEqualToString:@"split"] || [mode isEqualToString:@"event"];
    NEED(separate || same || [mode isEqualToString:@"queue"]);
    NEED(pitch==4720 || pitch==4736);
    NSUInteger n=(pitch*H+4095)&~(NSUInteger)4095;
    id<MTLCommandQueue> write=[d newCommandQueue], read=separate?[d newCommandQueue]:write;
    NEED(write && read && (!separate || write!=read));
    id<MTLSharedEvent> evt=ordered?[d newSharedEvent]:nil;
    NEED(!ordered || evt);
    id<TileBuffer> src=(id)[d newBufferWithLength:n options:MTLResourceStorageModeShared];
    id<MTLBuffer> input=[d newBufferWithLength:n options:MTLResourceStorageModeShared];
    id<MTLBuffer> out=[d newBufferWithLength:DST*H+64 options:MTLResourceStorageModeShared];
    NEED(src.contents && input.contents && out.contents);
    memset(src.contents,0x21,n);
    MTLTextureDescriptor *desc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:W height:H mipmapped:NO];
    desc.storageMode=MTLStorageModeManaged; desc.usage=MTLTextureUsageShaderRead;
    id<MTLTexture> t=[src newTiledTextureWithDescriptor:desc offset:0 bytesPerRow:pitch];
    NEED(t);
    printf("order type=%s pitch=%d source=%d storage=%ld allocation=%lu\n",mode.UTF8String,pitch,t.buffer==src,(long)t.storageMode,(unsigned long)n);
    uint64_t wrong=0,first=0,previous=0;
    for(int epoch=1;epoch<=EPOCHS;epoch++) @autoreleasepool {
        unsigned char value=0x21+epoch*17;
        memset(input.contents,value,n);
        memset(out.contents,0xa3,out.length);
        id<MTLCommandBuffer> producer=[write commandBuffer];
        NEED(producer); copyIn(producer,input,src);
        if(ordered) [producer encodeSignalEvent:evt value:epoch];
        if(!same) {
            [producer commit];
            if([mode isEqualToString:@"done"]) complete(producer);
        }
        id<MTLCommandBuffer> consumer=same?producer:[read commandBuffer];
        NEED(consumer);
        if(ordered) [consumer encodeWaitForEvent:evt value:epoch];
        extract(consumer,t,out);
        [consumer commit]; complete(consumer);
        if(!same) complete(producer);
        NEED(!memcmp(src.contents,input.contents,n));
        if(ordered) NEED(evt.signaledValue>=(uint64_t)epoch);
        const unsigned char *ptr=out.contents;
        uint64_t errors=0;
        for(size_t y=0;y<H;y++){
            for(size_t x=0;x<ROW;x++){
                unsigned char c=ptr[y*DST+x];
                if(c!=value){errors++; if(c==0x21)first++; if(c==value-17)previous++;}
            }
            for(size_t x=ROW;x<DST;x++) NEED(ptr[y*DST+x]==0xa3);
        }
        for(size_t i=DST*H;i<out.length;i++) NEED(ptr[i]==0xa3);
        wrong+=errors; printf("epoch=%d different_bytes=%llu guards=OK source=OK\n",epoch,errors);
    }
    printf("result bytes=%llu wrong=%llu initial=%llu previous=%llu\n",(uint64_t)ROW*H*EPOCHS,wrong,first,previous);
    return wrong?1:0;
}
int main(int argc,char **argv) {
    @autoreleasepool {
        NEED(argc==4); setvbuf(stdout,NULL,_IOLBF,0);
        id<MTLDevice> d=openXeGfx(argv[1]); NEED(d);
        return run(d,atoi(argv[2]),[NSString stringWithUTF8String:argv[3]]);
    }
}
