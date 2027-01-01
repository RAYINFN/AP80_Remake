#pragma once
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>

/* Only the thread delivering samples to the sink may run real-time.
 * On Linux pid 0 here denotes the calling thread, not the whole daemon. */
static inline void pcm_priority(void){
    struct sched_param sp={.sched_priority=20};
    if(pthread_setschedparam(pthread_self(),SCHED_RR,&sp)!=0)
        setpriority(PRIO_PROCESS,0,-12);
}

/* Enter recovery below 200 ms, leave at 500 ms. Before the first
 * segment is active, use a conservative fixed startup watermark. */
static inline int decoder_nice(unsigned frames,int rate,int previous){
    if(rate<=0) return frames<32768 ? -5 : -2;
    if(frames<(unsigned)rate/5) return -5;
    if(frames>=(unsigned)rate/2) return -2;
    return previous;
}

/* Applied only when the decoder already filled the ring. */
static inline int refill_frames(int rate){
    return (rate>=96000 ? 8 : 4)*2048;
}
