// Reuse gpu-order.m's exact blit and completion checks. No screen interaction.
#define main order_main
#import "gpu-order.m"
#undef main
#include <time.h>
static uint64_t now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
static uint64_t cpu(void) { return clock_gettime_nsec_np(CLOCK_PROCESS_CPUTIME_ID); }
static void runProfile(id<MTLDevice> dev,int pitch, int writes) {
    NSUInteger n=(pitch*H+4095)&~(NSUInteger)4095;
    id<TileBuffer> buf=(id)[dev newBufferWithLength:n options:MTLResourceStorageModeShared];
    id<MTLBuffer> input=[dev newBufferWithLength:n options:MTLResourceStorageModeShared];
    id<MTLBuffer> out=[dev newBufferWithLength:DST*H options:MTLResourceStorageModeShared];
    id<MTLCommandQueue> q=[dev newCommandQueue]; NEED(buf.contents && input.contents && out.contents && q);
    memset(input.contents,0x25,n); memcpy(buf.contents,input.contents,n); memset(out.contents,0xCC,out.length);
    MTLTextureDescriptor *td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:W height:H mipmapped:NO];
    td.storageMode=MTLStorageModeManaged; td.usage=MTLTextureUsageShaderRead;
    uint64_t created=now();
    id<MTLTexture> t=[buf newTiledTextureWithDescriptor:td offset:0 bytesPerRow:pitch];
    NEED(t);
    printf("view pitch=%d writes=%d source=%d create_ns=%llu\n",pitch,writes,t.buffer==buf,now()-created);
    for(int i=-3;i<22;i++) @autoreleasepool {
        if(writes) memset(input.contents,(unsigned char)(i+18),n);
        id<MTLCommandBuffer> c=[q commandBuffer]; NEED(c);
        if(writes) copyIn(c,input,buf);
        extract(c,t,out);
        uint64_t a=cpu(),begin=now();
        [c commit]; complete(c);
        uint64_t finish=now(),delta=cpu()-a;
        double reported=c.GPUEndTime>c.GPUStartTime && c.GPUStartTime>0 ? (c.GPUEndTime-c.GPUStartTime)*1e9 : -1;
        NEED(!memcmp(buf.contents,input.contents,n));
        unsigned char *dest=out.contents, *src=input.contents;
        for(size_t y=0;y<H;y++) NEED(!memcmp(dest+y*DST,src+y*pitch,ROW));
        if(i>=0) printf("sample pos=%d process_ns=%llu wall_ns=%llu reportedGPU_ns=%.0f\n",i,delta,finish-begin,reported);
    }
    puts("PASS");
}
int main(int argc,char **argv) {
    @autoreleasepool {
        NEED(argc==4);setvbuf(stdout,NULL,_IOLBF,0);
        id<MTLDevice> d=openXeGfx(argv[1]);NEED(d);
        int pitch=atoi(argv[2]);NEED(pitch==4720 || pitch==4736);
        runProfile(d,pitch,atoi(argv[3]));
    }
    return 0;
}
