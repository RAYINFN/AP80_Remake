/* Exercise the actual queue loop with a virtual monotonic clock and two
 * simulated LCD state words. No device memory or kernel access. */
#include "../screen.c"
#include <assert.h>
static u32 tick, words[2], calls, duration;
u32 usnow(void){ return tick; }
long rsc(long op,long a,long b,long c,long d,long e,long f){
    assert(op==4166);
    long *t=(long*)a;
    tick+=t[1]/1000;
    calls++;
    if((int32_t)(tick-duration)>=0) words[1]=3;
    return 0;
}
int main(void){
    kst=words;
    assert(scr_deadline(12345)==12345);
    words[1]=2;
    duration=8000;
    queue_empty();
    assert(calls==20 && panel.valid && panel.edge==7800);
    /* Reproduce measured panel periods and occasional missed observations. */
    u32 phases[]={16645,16639,16645};
    for(int i=0;i<300;i++){
        u32 edge=panel.edge+phases[i%3]*(1+i%3);
        panel_edge(&panel,edge);
        assert(panel.edge==edge && panel.period>=16639 && panel.period<=16645);
        for(int off=0;off<16644;off+=139){
            u32 now=edge+off, due=now+5000;
            int delta=panel_due(&panel,now,due)-due;
            assert(delta>=-1000 && delta<=1000);
            assert(panel_due(&panel,now,now-100)==now-100);
        }
    }
    tick=panel.edge+8500;
    duration=panel.edge+16644;
    words[1]=2;
    calls=0;
    queue_empty();
    assert(tick>=duration && tick-duration<=400 && calls<20);
    printf("Simulated 8.14 ms queue wait: %u wakeups\n",calls);
    u32 old=panel.edge;
    panel_edge(&panel,old+19000);
    assert(panel.edge==old);
    scr_frame_start(old+200000,0);
    assert(!panel.valid);
    panel_edge(&panel,UINT32_MAX-8000);
    assert(scan_left(&panel,1000)==16644-9001);
    tick=1000;
    calls=0;
    duration=tick+50000;
    words[1]=2;
    queue_empty();
    assert(tick==33000 && calls<=80);
    words[1]=8;
    queue_empty();
    assert(!kst && !panel.valid);
    puts("OK: phase bounds, missed scans, wrap, timeout and invalid state");
}
