/* Real poll and monotonic timer, with synthetic render times. This tests
 * the pacing policy only. It does not exercise a display controller. */
#include "../cadence.h"
#include <poll.h>
#include <time.h>
#include <stdio.h>
#include <assert.h>

static uint32_t micros(void){
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint32_t)t.tv_sec*1000000u+t.tv_nsec/1000;
}

int main(void){
    struct cadence c={0};
    uint32_t start=micros(), prev=start;
    int over=0;
    for(int i=0;i<300;i++){
        frame_start(&c,prev);
        struct timespec cost={0,(2+i%12)*1000000L};
        assert(!nanosleep(&cost,NULL));
        int wait;
        while((wait=frame_wait(&c,micros()))>0)
            assert(poll(NULL,0,wait)==0);
        uint32_t now=micros();
        over+=now-prev>20000;
        prev=now;
    }
    printf("300 paced intervals: %.2f Hz, %d intervals >20 ms\n",
           300000000.0/(prev-start),over);
}
