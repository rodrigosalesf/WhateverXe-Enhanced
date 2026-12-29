#include "aci/plugin/xe_managed_rows.h"
#include <assert.h>
#include <stdio.h>
#include <pthread.h>
#include <stdlib.h>

static _Atomic int ready, start;
static void *run(void *unused) {
    (void)unused;
    atomic_fetch_add(&ready,1);
    while(!atomic_load(&start)) sched_yield();
    for(unsigned i=0;i<10000;i++) {
        size_t charge=xe_rows_pitch( (i%2?4736*1180:4736*863),4096 );
        if (xe_rows_reserve(charge)) {
            assert(atomic_load(&xe_rows_live)<=XE_ROWS_TOTAL);
            if(!(i%100)) sched_yield();
            xe_rows_release((void*)charge,0);
        }
    }
    return NULL;
}
int main(void) {
    assert(!xe_rows_pitch(SIZE_MAX,256));
    assert(!xe_rows_pitch(0,256));
    assert(xe_rows_pitch(4720,256)==4864 && xe_rows_pitch(4720,64)==4736);
    assert(!xe_rows_reserve(0) && !xe_rows_reserve(XE_ROWS_ONE+1));
    assert(xe_rows_reserve(XE_ROWS_ONE) && xe_rows_reserve(XE_ROWS_ONE));
    assert(!xe_rows_reserve(1));
    xe_rows_release((void*)(uintptr_t)XE_ROWS_ONE,1);
    xe_rows_release((void*)(uintptr_t)XE_ROWS_ONE,0);
    assert(atomic_load(&xe_rows_live)==0);
    pthread_t workers[8];
    for(int i=0;i<8;i++) assert(!pthread_create(&workers[i],NULL,run,NULL));
    while(atomic_load(&ready)!=8) sched_yield();
    atomic_store(&start,1);
    for(int i=0;i<8;i++) assert(!pthread_join(workers[i],NULL));
    assert(atomic_load(&xe_rows_live)==0 && atomic_load(&xe_rows_peak)==XE_ROWS_TOTAL);
    const size_t w=4720,h=1180,p=4736;
    unsigned char *dst=calloc(h,p), *src=calloc(h,w);
    assert(dst && src);
    memset(src,0x21,w*h); memset(dst,0xAB,p*h);
    assert(xe_rows_refresh(dst,src,p,w,w,h,0)==w*h);
    assert(xe_rows_refresh(dst,src,p,w,w,h,1)==0);
    for(size_t k=0;k<h;k+=37) {
        src[k*w+w-1]++;
        assert(xe_rows_refresh(dst,src,p,w,w,h,1)==w);
        assert(xe_rows_refresh(dst,src,p,w,w,h,1)==0);
    }
    for(size_t k=0;k<h;k++) {
        assert(!memcmp(dst+k*p,src+k*w,w));
        for(size_t j=w;j<p;j++) assert(dst[k*p+j]==0xAB);
    }
    free(dst);free(src);
    printf("budget attempts=80000 threads=8 peak=%zu remaining=%zu sparse_and_padding=OK\n",
        atomic_load(&xe_rows_peak),atomic_load(&xe_rows_live));
}
