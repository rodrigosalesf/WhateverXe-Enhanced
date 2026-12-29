#import "LabDevice.h"
#include "aci/plugin/xe_row_probe.h"
#include <unistd.h>
@protocol XeTiledBuffer <MTLBuffer>
- (id<MTLTexture>)newTiledTextureWithDescriptor:(MTLTextureDescriptor *)d offset:(NSUInteger)offset bytesPerRow:(NSUInteger)pitch;
@end
#define CHECK(expr) do { if (!(expr)) {fprintf(stderr,"line=%d failed=%s\n",__LINE__,#expr);exit(80);} } while(0)
enum { W=1180,H=1180,P=4720,D=4864,L=P*H,N=4 };
static XeRowRead readRows;
static void (*trim)(void);
static XeRowStats stats(void) { XeRowStats s={0}; CHECK(!readRows(&s,sizeof s)); return s; }
static id<XeTiledBuffer> src(id<MTLDevice> dev,int h) {
    id<XeTiledBuffer> b=(id)[dev newBufferWithLength:h*P options:MTLResourceStorageModeShared];
    CHECK(b && b.contents); memset(b.contents,17,h*P); return b;
}
static id<MTLTexture> view(id<XeTiledBuffer> b,int h) {
    MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:W height:h mipmapped:NO];
    d.storageMode=MTLStorageModeManaged; d.usage=MTLTextureUsageShaderRead;
    id<MTLTexture> t=[b newTiledTextureWithDescriptor:d offset:0 bytesPerRow:P];
    CHECK(t && d.storageMode==MTLStorageModeManaged && t.storageMode==MTLStorageModeShared);
    return t;
}
static void drained(void) {
    for(int i=0;i<200 && stats().live;i++) usleep(5000);
    CHECK(stats().live==0);
}
static void budget(id<MTLDevice> dev) {
    CHECK(stats().live==0);
    @autoreleasepool {
        id<XeTiledBuffer> b=src(dev,H);
        NSMutableArray *held=[NSMutableArray array];
        for(int i=0;i<4;i++) {
            id<MTLTexture> t=view(b,H); [held addObject:t];
            CHECK((t.buffer==b)==(i<3)); CHECK(stats().live<=16*1024*1024);
        }
        XeRowStats v=stats();
        CHECK(held.count==4 && v.extended==3 && v.budgetRejected==1 && v.snapshots==1);
        printf("budget live=%llu peak=%llu accepted=%llu fallback=%llu\n",v.live,v.peak,v.extended,v.snapshots);
        [held removeAllObjects];
    }
    drained();
    @autoreleasepool {
        id<XeTiledBuffer> b=src(dev,1772);
        id<MTLTexture> t=view(b,1771); CHECK(t.buffer==b && stats().live==8*1024*1024);
        id<MTLTexture> bigger=view(b,1772); CHECK(!bigger.buffer && stats().sizeRejected==1);
        printf("height1771=accepted height1772=snapshot size_rejections=%llu\n",stats().sizeRejected);
    }
    drained();
    @autoreleasepool {
        id<XeTiledBuffer> b=src(dev,H);
        trim(); // The loaded provider's own cache cooldown. No system-wide pressure.
        id<MTLTexture> t=view(b,H);
        CHECK(!t.buffer && stats().pressureRejected==1 && !stats().live);
        puts("aci_trim_cooldown=snapshot");
    }
    usleep(2100000);
    for(int k=0;k<5;k++) {
        __weak id weakB=nil, weakT=nil;
        @autoreleasepool {
            id<XeTiledBuffer> b=src(dev,H);
            id<MTLTexture> t=view(b,H);
            CHECK(t.buffer==b && stats().live>0);
            weakB=b; weakT=t;
        }
        drained();
        CHECK(!weakB && !weakT);
    }
    printf("release_cycles=5 recent_live=%llu peak=%llu\n",stats().live,stats().peak);
}
static id<MTLCommandBuffer> encode(id<MTLCommandQueue> q,id<MTLTexture> t,id<MTLBuffer> out,
                                  id<MTLSharedEvent> event,uint64_t wait) {
    id<MTLCommandBuffer> c=[q commandBuffer]; CHECK(c);
    if(event) [c encodeWaitForEvent:event value:wait];
    id<MTLBlitCommandEncoder> bl=[c blitCommandEncoder]; CHECK(bl);
    [bl copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(W,H,1)
              toBuffer:out destinationOffset:0 destinationBytesPerRow:D destinationBytesPerImage:D*H];
    [bl endEncoding]; return c;
}
static void verify(id<MTLCommandBuffer> c,id<MTLBuffer> out,const unsigned char *expected) {
    [c waitUntilCompleted]; CHECK(c.status==MTLCommandBufferStatusCompleted);
    for(int y=0;y<H;y++) CHECK(!memcmp((unsigned char*)out.contents+y*D,expected+y*P,P));
}
static void concurrent(id<MTLDevice> dev) {
    @autoreleasepool {
        id<MTLCommandQueue> q[2]={[dev newCommandQueue],[dev newCommandQueue]}; CHECK(q[0] && q[1] && q[0]!=q[1]);
        id<MTLSharedEvent> gate=[dev newSharedEvent]; CHECK(gate);
        id<XeTiledBuffer> b=src(dev,H); id<MTLTexture> t=view(b,H); CHECK(t.buffer==b);
        id<MTLBuffer> out[N];
        for(int i=0;i<N;i++) { out[i]=[dev newBufferWithLength:D*H options:MTLResourceStorageModeShared]; CHECK(out[i].contents); }
        unsigned char *expected=malloc(L); CHECK(expected);
        unsigned pending=0;
        for(unsigned epoch=1;epoch<=6;epoch++) @autoreleasepool {
            memset(expected,epoch*23,L); memcpy(b.contents,expected,L);
            id<MTLCommandBuffer> c[N];
            for(int i=0;i<N;i++) {
                c[i]=encode(q[i%2],t,out[i],gate,epoch); [c[i] commit];
            }
            for(int i=0;i<N;i++){ CHECK(c[i].status<MTLCommandBufferStatusCompleted); ++pending; }
            gate.signaledValue=epoch;
            for(int i=N-1;i>=0;i--) verify(c[i],out[i],expected);
            CHECK(!memcmp(b.contents,expected,L));
        }
        free(expected);
        XeRowStats v=stats();
        printf("queues=2 pending_at_gate=%u completed=24 checked_pixels=%d refreshes=%llu bytes=%llu unchanged=%llu cpu_ns=%llu\n",
               pending,W*H*24,v.targetChecks,v.targetCopied,v.unchanged,v.targetCPU);
        CHECK(v.targetChecks==24 && v.targetCopied==6*L && v.unchanged==18);
    }
    drained();
}
static void bench(id<MTLDevice> dev) {
    @autoreleasepool {
        id<MTLCommandQueue> q=[dev newCommandQueue]; CHECK(q);
        id<XeTiledBuffer> b=src(dev,H); id<MTLTexture> t=view(b,H); CHECK(t.buffer==b);
        id<MTLBuffer> out=[dev newBufferWithLength:D*H options:MTLResourceStorageModeShared]; CHECK(out.contents);
        unsigned char *expected=malloc(L); CHECK(expected); memset(expected,17,L);
        for(int i=0;i<4;i++) { id<MTLCommandBuffer> c=encode(q,t,out,nil,0); [c commit]; verify(c,out,expected); }
        const char *types[]={"constant","one-row","full"};
        for(unsigned round=0;round<24;round++) for(unsigned j=0;j<3;j++) @autoreleasepool {
            unsigned k=(round+j)%3; unsigned char v=40+round;
            if(k==2) memset(expected,v,L);
            if(k==1) expected[((round*139)%H)*P+P-1]^=0x80;
            if(k) memcpy(b.contents,expected,L);
            id<MTLCommandBuffer> c=encode(q,t,out,nil,0);
            XeRowStats before=stats();
            uint64_t a=clock_gettime_nsec_np(CLOCK_UPTIME_RAW); [c commit];
            uint64_t committed=clock_gettime_nsec_np(CLOCK_UPTIME_RAW); [c waitUntilCompleted];
            uint64_t end=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            XeRowStats after=stats();
            verify(c,out,expected); CHECK(!memcmp(b.contents,expected,L));
            uint64_t copied=after.targetCopied-before.targetCopied;
            CHECK(after.targetChecks==before.targetChecks+1 && copied==(k==2?L:(k==1?P:0)));
            CHECK(after.checkedBytes-before.checkedBytes==L);
            printf("sample round=%u pattern=%s bytes=%llu cpu_ns=%llu commit_ns=%llu complete_ns=%llu gpu_ns=%.0f\n",
                round,k==0?types[0]:types[k],copied,after.targetCPU-before.targetCPU,committed-a,end-a,
                (c.GPUStartTime>0 && c.GPUEndTime>c.GPUStartTime)?(c.GPUEndTime-c.GPUStartTime)*1e9:-1.);
        }
        free(expected);
        XeRowStats v=stats();
        printf("summary checks=%llu copied=%llu scanned=%llu unchanged=%llu initial=%llu live=%llu peak=%llu\n",
               v.targetChecks,v.targetCopied,v.checkedBytes,v.unchanged,v.fills,v.live,v.peak);
    }
    drained();
}
int main(int argc,char **argv) {
    @autoreleasepool {
        CHECK(argc==3); setvbuf(stdout,NULL,_IOLBF,0);
        id<MTLDevice> dev=openXeGfx(argv[1]); CHECK(dev);
        void *lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL); CHECK(lib);
        readRows=(XeRowRead)dlsym(lib,"xe_rows_read_v2"); trim=(void(*)(void))dlsym(lib,"xe_aci_trim_v1");
        CHECK(readRows && trim && readRows(NULL,0)==-1);
        if(!strcmp(argv[2],"budget")) budget(dev);
        else if(!strcmp(argv[2],"concurrent")) concurrent(dev);
        else if(!strcmp(argv[2],"bench")) bench(dev);
        else return 79;
        puts("PASS"); return 0;
    }
}
