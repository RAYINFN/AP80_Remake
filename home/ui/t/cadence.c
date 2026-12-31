#include "../cadence.h"
#include <assert.h>
#include <stdio.h>

/* Virtual clock with a 1 ms poll granularity. Render cost includes any
 * wait for a free display buffer. Start close to a microsecond wrap. */
int main(void){
    struct cadence c={0};
    uint32_t start=UINT32_MAX-50000, now=start;
    assert(frame_wait(&c,now)==0);
    for(unsigned i=1;i<=60000;i++){
        frame_start(&c,now);
        assert(c.due-start==(uint32_t)((uint64_t)i*1000000/60));
        now+=2000+(i*7919u)%14000;
        int wait=frame_wait(&c,now);
        if(wait>=2){
            now+=1000; /* early input wake */
            assert(frame_wait(&c,now)==wait-1);
            wait--;
        }
        now+=wait*1000;
        assert(c.due-now<1000);
    }
    assert(now-start>999999000u && now-start<=1000000000u);
    printf("60000 virtual intervals in %u us\n",now-start);
    frame_start(&c,now);
    now+=40000;
    assert(!frame_wait(&c,now));
    frame_start(&c,now);
    assert(c.due-now==16666);
    frame_start(&c,now+2000);
    assert(c.due-now==18666);
    puts("OK: wrap, early input, stall recovery and forced redraw");
}
