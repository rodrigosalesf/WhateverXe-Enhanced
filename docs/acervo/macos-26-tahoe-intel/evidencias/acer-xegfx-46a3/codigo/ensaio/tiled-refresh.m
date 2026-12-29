#import "LabDevice.h"
#include <time.h>
#include <sys/sysctl.h>
#include <stdint.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

@protocol XeTiledBuffer <MTLBuffer>
- (id<MTLTexture>)newTiledTextureWithDescriptor:(MTLTextureDescriptor *)d offset:(NSUInteger)offset bytesPerRow:(NSUInteger)pitch;
@end
#define REQUIRE(expr) do { if (!(expr)) {fprintf(stderr, "line=%d failed=%s\n", __LINE__, #expr); return 80;} } while(0)
static uint64_t ns(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
static void engines(const char *phase) {
    char buf[512]={0}; size_t len=sizeof buf;
    if (!sysctlbyname("debug.xegfx_busy",buf,&len,NULL,0)) printf("busy_%s %s\n",phase,buf);
}
static size_t number(const char *arg, size_t limit) {
    char *end=NULL;
    unsigned long long v=strtoull(arg,&end,10);
    if (!arg[0] || *end || v>limit) exit(79);
    return (size_t)v;
}
static void fill(unsigned char *start, size_t width, size_t height, size_t pitch, unsigned tag) {
    for (size_t y=0;y<height;y++) {
        unsigned char *p=start+y*pitch;
        for(size_t x=0;x<width;x++,p+=4){
            p[0]=(uint8_t)(13*x+y+71*tag);
            p[1]=(uint8_t)(x+21*y+53*tag);
            p[2]=(uint8_t)((x>>3)+(y>>4)+67*tag);
            p[3]=(uint8_t)(x+3*y+97*tag);
        }
    }
}
static id<MTLRenderPipelineState> pipeline(id<MTLDevice> dev) {
    NSString *src=@"#include <metal_stdlib>\nusing namespace metal;\n"
      "vertex float4 r2vs(uint i [[vertex_id]]) {float2 v[3]={float2(-1,-1),float2(3,-1),float2(-1,3)};return float4(v[i],0,1);}\n"
      "fragment float4 r2fs(float4 p [[position]],texture2d<float,access::read> input [[texture(0)]]){return input.read(uint2(p.xy));}\n";
    NSError *error=nil;
    id<MTLLibrary> lib=[dev newLibraryWithSource:src options:nil error:&error];
    if(!lib){fprintf(stderr,"library %s\n",error.description.UTF8String); return nil;}
    MTLRenderPipelineDescriptor *desc=[MTLRenderPipelineDescriptor new];
    desc.vertexFunction=[lib newFunctionWithName:@"r2vs"];
    desc.fragmentFunction=[lib newFunctionWithName:@"r2fs"];
    desc.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> p=[dev newRenderPipelineStateWithDescriptor:desc error:&error];
    if(!p) fprintf(stderr,"pipeline %s\n",error.description.UTF8String);
    return p;
}

static int run(id<MTLDevice> dev,size_t w,size_t h,size_t pitch,size_t off,BOOL render,BOOL managed,BOOL gpuWrite) {
    size_t raw=0,all=0,outLen=0;
    REQUIRE(w && h && pitch>=4*w && !(pitch%4) && !(off%4));
    const size_t dst=(w*4+255)&~(size_t)255;
    REQUIRE(!__builtin_mul_overflow(pitch,h,&raw) && !__builtin_add_overflow(raw,off+64,&all));
    if(getenv("XE_EXACT_ALLOCATION")) {
        REQUIRE(w==1180 && h==1180 && pitch==4720 && off==0 && all<=5570560);
        all=5570560; // R1 WindowServer log, including 960 unused bytes.
    }
    printf("allocation=%zu\n", all);
    REQUIRE(!__builtin_mul_overflow(dst,h,&outLen) && all<=32*1024*1024 && outLen<=32*1024*1024);
    id<XeTiledBuffer> source=(id)[dev newBufferWithLength:all options:MTLResourceStorageModeShared];
    id<MTLCommandQueue> queue=[dev newCommandQueue];
    id<MTLCommandQueue> writer=gpuWrite?[dev newCommandQueue]:nil;
    id<MTLBuffer> upload=gpuWrite?[dev newBufferWithLength:all options:MTLResourceStorageModeShared]:nil;
    id<MTLBuffer> out=[dev newBufferWithLength:outLen+64 options:MTLResourceStorageModeShared];
    REQUIRE(out.contents && source.contents && source.storageMode==MTLStorageModeShared && queue);
    REQUIRE(!gpuWrite || (writer && upload.contents));
    REQUIRE([source respondsToSelector:@selector(newTiledTextureWithDescriptor:offset:bytesPerRow:)]);
    NSMutableData *expectedData=[NSMutableData dataWithLength:all];
    NSMutableData *firstData=[NSMutableData dataWithLength:all];
    unsigned char *expected=expectedData.mutableBytes, *first=firstData.mutableBytes;
    REQUIRE(expected && first);
    memset(first,0xA5,all);
    fill(first+off,w,h,pitch,0);
    memcpy(expected,first,all);
    memcpy(source.contents,first,all);
    MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:w height:h mipmapped:NO];
    d.storageMode=managed?MTLStorageModeManaged:MTLStorageModeShared;
    d.usage=MTLTextureUsageShaderRead;
    uint64_t start=ns();
    id<MTLTexture> tex=[source newTiledTextureWithDescriptor:d offset:off bytesPerRow:pitch];
    uint64_t creation=ns()-start;
    REQUIRE(tex && tex.width==w && tex.height==h && tex.pixelFormat==d.pixelFormat && tex.mipmapLevelCount==1);
    REQUIRE(d.storageMode==(managed?MTLStorageModeManaged:MTLStorageModeShared));
    BOOL logical=tex.buffer==source && tex.rootResource==source && tex.bufferBytesPerRow==pitch && tex.bufferOffset==off;
    printf("view w=%zu h=%zu pitch=%zu dst=%zu offset=%zu mode=%s storage=%lu buffer=%s logical=%d create_ns=%llu method=%s writer=%s\n",
        w,h,pitch,dst,off,managed?"Managed":"Shared",(unsigned long)tex.storageMode,
        tex.buffer==source?"source":(tex.buffer?"standin":"none"), logical,creation,render?"shader":"blit",gpuWrite?"gpu":"cpu");
    id<MTLRenderPipelineState> p=nil; id<MTLTexture> target=nil;
    if (render) {
        p=pipeline(dev);
        MTLTextureDescriptor *td=[d copy]; td.storageMode=MTLStorageModePrivate; td.usage=MTLTextureUsageRenderTarget;
        target=[dev newTextureWithDescriptor:td]; REQUIRE(p && target);
    }
    size_t wrongTotal=0, staleTotal=0;
    for(unsigned step=0;step<=3;step++) @autoreleasepool {
        if(step) {
            fill(expected+off,w,h,pitch,step);
            if(gpuWrite) {
                memcpy(upload.contents,expected,all);
                id<MTLCommandBuffer> wc=[writer commandBuffer]; id<MTLBlitCommandEncoder> enc=[wc blitCommandEncoder];
                REQUIRE(wc && enc);
                [enc copyFromBuffer:upload sourceOffset:0 toBuffer:source destinationOffset:0 size:all];
                [enc endEncoding]; [wc commit]; [wc waitUntilCompleted];
                REQUIRE(wc.status==MTLCommandBufferStatusCompleted && !memcmp(source.contents,expected,all));
            } else memcpy(source.contents,expected,all);
        }
        memset(out.contents,0xCC,outLen+64);
        id<MTLCommandBuffer> cb=[queue commandBuffer]; REQUIRE(cb);
        if (render) {
            MTLRenderPassDescriptor *rp=[MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture=target;
            rp.colorAttachments[0].loadAction=MTLLoadActionClear;
            rp.colorAttachments[0].storeAction=MTLStoreActionStore;
            id<MTLRenderCommandEncoder> re=[cb renderCommandEncoderWithDescriptor:rp]; REQUIRE(re);
            [re setRenderPipelineState:p]; [re setFragmentTexture:tex atIndex:0];
            [re drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3]; [re endEncoding];
        }
        id<MTLBlitCommandEncoder> bl=[cb blitCommandEncoder]; REQUIRE(bl);
        [bl copyFromTexture:(render?target:tex) sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
            sourceSize:MTLSizeMake(w,h,1) toBuffer:out destinationOffset:0 destinationBytesPerRow:dst destinationBytesPerImage:outLen];
        [bl endEncoding];
        uint64_t t0=ns(); [cb commit]; uint64_t t1=ns(); [cb waitUntilCompleted]; uint64_t t2=ns();
        REQUIRE(cb.status==MTLCommandBufferStatusCompleted);
        size_t wrong=0,stale=0,pad=0;
        const unsigned char *got=out.contents;
        for(size_t y=0;y<h;y++) {
            for(size_t x=0;x<w;x++) {
                size_t i=off+y*pitch+4*x; const unsigned char *v=got+y*dst+4*x;
                if(memcmp(v,expected+i,4)){wrong++; if(step && !memcmp(v,first+i,4)) stale++;}
            }
            for(size_t k=w*4;k<dst;k++) pad+=got[y*dst+k]!=0xCC;
        }
        for(size_t k=0;k<64;k++) pad+=got[outLen+k]!=0xCC;
        int mutation=memcmp(source.contents,expected,all)!=0;
        double gpu=(cb.GPUStartTime>0 && cb.GPUEndTime>cb.GPUStartTime)?1e6*(cb.GPUEndTime-cb.GPUStartTime):-1;
        printf("frame step=%u wrong=%zu stale=%zu pad=%zu source_mutated=%d commit_us=%.3f wait_us=%.3f gpu_us=%.3f\n",
            step,wrong,stale,pad,mutation,(t1-t0)/1e3,(t2-t1)/1e3,gpu);
        REQUIRE(!pad && !mutation && (step || !wrong));
        wrongTotal+=wrong; staleTotal+=stale;
    }
    printf("result checked=%zu wrong=%zu stale=%zu\n",3*w*h,wrongTotal,staleTotal);
    return wrongTotal?1:0;
}

int main(int argc,char **argv) {
    @autoreleasepool {
        if(argc!=9) return 79;
        setvbuf(stdout,NULL,_IOLBF,0);
        id<MTLDevice> dev=openXeGfx(argv[1]); REQUIRE(dev);
        printf("gates rows=%s r2=%s\n",getenv("NVMTL_XE_READONLY_ROW_PITCH")?:"-",getenv("NVMTL_XE_MANAGED_R2")?:"-");
        engines("before");
        int rc=run(dev,number(argv[2],8192),number(argv[3],8192),number(argv[4],65536),number(argv[5],4096),
                   number(argv[6],1),number(argv[7],1),number(argv[8],1));
        engines("after"); return rc;
    }
}
