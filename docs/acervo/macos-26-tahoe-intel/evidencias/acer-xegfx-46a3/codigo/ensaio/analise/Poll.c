#include <sys/sysctl.h>
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <pthread.h>
#include <unistd.h>
#include <mach/mach_time.h>
#include <stdlib.h>
static uint64_t get(void) {
    uint64_t val=0;
    size_t n=sizeof(val);
    if(sysctlbyname("debug.xeaccel_iop_xe_flip_ok",&val,&n,NULL,0)!=0) exit(3);
    return val;
}
int main(int argc, char **argv) {
    if(argc==1){
        mach_timebase_info_data_t tb;
        mach_timebase_info(&tb);
        uint64_t c=mach_continuous_time(), a=mach_absolute_time();
        printf("continuous_minus_absolute_ms=%.6f\n",((double)c-(double)a)*tb.numer/tb.denom/1e6);
        return 0;
    }
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE,0);
    FILE *f=fopen(argv[1],"wx");
    if(!f) return 4;
    uint64_t prev=get(), start=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    fprintf(f,"uptime_ns,flip_count\n%llu,%llu\n",start,prev);
    while(1) {
        uint64_t cur=get(), now=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        if(cur!=prev) fprintf(f,"%llu,%llu\n",now,cur);
        prev=cur;
        if(now-start>8600000000ULL) break;
        usleep(800);
    }
    return fclose(f)!=0;
}
