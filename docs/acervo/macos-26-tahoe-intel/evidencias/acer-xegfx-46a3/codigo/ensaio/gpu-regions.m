#include <unistd.h>
// Use the identical readback path as the ordering experiment.
#define main order_main
#import "gpu-order.m"
#undef main
enum { STEP=4740, ORIGIN=64, DIFF=16, CAP=H*STEP+4096 };
static id<MTLTexture> makeView(id<TileBuffer> src, size_t offset) {
    MTLTextureDescriptor *desc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:W height:H mipmapped:NO];
    desc.storageMode=MTLStorageModeManaged; desc.usage=MTLTextureUsageShaderRead;
    id<MTLTexture> t=[src newTiledTextureWithDescriptor:desc offset:offset bytesPerRow:STEP];
    NEED(t && t.buffer==src && t.bufferOffset==offset && t.bufferBytesPerRow==STEP);
    return t;
}
static void skipNone(id<MTLBuffer> out,unsigned char *data,size_t off){
    const unsigned char *ptr=out.contents;
    for(size_t j=0;j<H;j++){
        if(memcmp(ptr+j*DST,data+off+j*STEP,ROW)) {
            for(size_t i=0;i<ROW;i++) if(ptr[j*DST+i]!=data[off+j*STEP+i]) {
                fprintf(stderr,"mismatch off=%zu row=%zu byte=%zu actual=%u wanted=%u\n",off,j,i,ptr[j*DST+i],data[off+j*STEP+i]);
                exit(1);
            }
        }
        for(size_t x=ROW;x<DST;x++) NEED(ptr[j*DST+x]==0xCC);
    }
    for(size_t x=DST*H;x<out.length;x++) NEED(ptr[x]==0xCC);
}
static void partials(id<MTLDevice> dev) {
    id<MTLCommandQueue> q=[dev newCommandQueue];
    id<TileBuffer> src=(id)[dev newBufferWithLength:CAP options:MTLResourceStorageModeShared];
    id<MTLBuffer> upload=[dev newBufferWithLength:STEP*3 options:MTLResourceStorageModeShared];
    id<MTLBuffer> out[2];
    for(int k=0;k<2;k++) {out[k]=[dev newBufferWithLength:DST*H+64 options:MTLResourceStorageModeShared]; NEED(out[k].contents);}
    unsigned char *data=malloc(CAP);
    NEED(q && data && src.contents && upload.contents);
    for(size_t i=0;i<CAP;i++) data[i]=(unsigned char)((i*17+i/STEP)%251);
    memcpy(src.contents,data,CAP);
    const struct edit {size_t off,len; int method;} edits[]={
        {ORIGIN,4,0}, {ORIGIN+STEP*750+ROW-4,4,1}, {ORIGIN+STEP*109+ROW,4,1},
        {ORIGIN+STEP*520+ROW-8,STEP+80,0}, {ORIGIN+STEP*52+ROW+16,4,0},
        {ORIGIN+STEP*(H-1)+ROW-4,20,1}, {0,32,1}, {ORIGIN+STEP*H+32,32,0},
        {ORIGIN+STEP*80+88,256,2}, {ORIGIN+STEP*473+20,256,2}
    };
    __weak id<MTLTexture> lastA=nil,lastB=nil;
    for(int cycle=0;cycle<3;cycle++) {
        @autoreleasepool {
            id<MTLTexture> a=makeView(src,ORIGIN), b=makeView(src,ORIGIN+DIFF);
            lastA=a; lastB=b;
            MTLTextureDescriptor *td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:64 height:1 mipmapped:NO];
            td.storageMode=MTLStorageModePrivate;td.usage=MTLTextureUsageShaderRead;
            id<MTLTexture> tmp=[dev newTextureWithDescriptor:td];NEED(tmp);
            for(unsigned k=0;k<sizeof(edits)/sizeof(edits[0]);k++) @autoreleasepool {
                struct edit e=edits[k]; unsigned char val=(unsigned char)(0x86+cycle*16+k);
                NEED(e.off+e.len<=CAP && e.len<=upload.length);
                memset(upload.contents,val,upload.length); memset(data+e.off,val,e.len);
                memset(out[0].contents,0xCC,out[0].length);
                memset(out[1].contents,0xCC,out[1].length);
                id<MTLCommandBuffer> cb=[q commandBuffer]; id<MTLBlitCommandEncoder> enc=[cb blitCommandEncoder]; NEED(enc);
                if(e.method==0) [enc copyFromBuffer:upload sourceOffset:0 toBuffer:src destinationOffset:e.off size:e.len];
                else if(e.method==1) [enc fillBuffer:src range:NSMakeRange(e.off,e.len) value:val];
                else {
                    [enc copyFromBuffer:upload sourceOffset:0 sourceBytesPerRow:256 sourceBytesPerImage:256
                      sourceSize:MTLSizeMake(64,1,1) toTexture:tmp destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0,0,0)];
                    [enc copyFromTexture:tmp sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(64,1,1)
                                toBuffer:src destinationOffset:e.off destinationBytesPerRow:256 destinationBytesPerImage:256];
                }
                [enc endEncoding]; extract(cb,a,out[0]); extract(cb,b,out[1]);
                [cb commit];complete(cb);
                NEED(!memcmp(src.contents,data,CAP));
                printf("cycle=%d case=%u method=%d off=%zu bytes=%zu ",cycle,k,e.method,e.off,e.len);
                skipNone(out[0],data,ORIGIN);skipNone(out[1],data,ORIGIN+DIFF);
                puts("both_views=OK padding=OK source=OK");
            }
        }
        for(int attempt=0;attempt<150 && (lastA || lastB);attempt++) usleep(5000);
        NEED(!lastA && !lastB);
    }
    free(data);
    puts("PASS writes=30 views_read=60 pixels=83544000 release_rounds=3");
}
int main(int argc,char **argv) {
    @autoreleasepool {
        NEED(argc==2); setvbuf(stdout,NULL,_IOLBF,0);
        id<MTLDevice> dev=openXeGfx(argv[1]); NEED(dev); partials(dev);
    }
    return 0;
}
