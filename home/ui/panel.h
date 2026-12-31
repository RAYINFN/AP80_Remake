#pragma once
#include <stdint.h>

/* Phase estimate from the last observed queued -> transmitting edge.
 * Never poll solely for a time sample. Discard old observations after
 * eight scans. The initial period comes from AP80 panel measurements. */
struct panel_clock { uint32_t edge, period; int valid; };
static inline void panel_edge(struct panel_clock *p,uint32_t now){
    uint32_t dt=now-p->edge;
    if(!p->valid || dt>8*17000u) p->period=16644;
    else {
        unsigned cycles=(dt+8300)/16644;
        if(!cycles) return;
        unsigned observed=dt/cycles;
        if(observed<16000 || observed>17300) return;
        p->period=(7*p->period+observed+4)/8;
    }
    p->edge=now;
    p->valid=1;
}
static inline int scan_left(const struct panel_clock *p,uint32_t now){
    uint32_t age=now-p->edge;
    if(!p->valid || age>8*p->period) return 0;
    return p->period-age%p->period;
}
/* Start just ahead of the next scan. At most 1 ms of phase correction
 * per frame, never defer an already overdue frame. */
static inline uint32_t panel_due(const struct panel_clock *p,uint32_t now,uint32_t due){
    int left=scan_left(p,now), budget=(int32_t)(due-now);
    if(!left || budget<=0 || budget>17000) return due;
    int shift=left-800-budget, half=p->period/2;
    while(shift < -half) shift+=p->period;
    if(shift>half) shift-=p->period;
    return due+(shift>1000?1000:shift< -1000?-1000:shift);
}
static inline int queue_sleep(const struct panel_clock *p,uint32_t now){
    int left=scan_left(p,now);
    return left>2600 && left<15000 ? 1200 : 400;
}
