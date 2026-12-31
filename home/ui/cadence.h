#pragma once
#include <stdint.h>

/* Absolute deadlines on the wrapping monotonic microsecond clock.
 * 16666 + 16667 + 16667 = 50000 us. Do not accumulate poll rounding. */
struct cadence { uint32_t due; int phase, active; };

static inline int frame_wait(const struct cadence *c,uint32_t now){
    if(!c->active) return 0;
    int32_t left=(int32_t)(c->due-now);
    return left>0 ? left/1000 : 0;
}

static inline void frame_start(struct cadence *c,uint32_t now){
    int32_t late=(int32_t)(now-c->due);
    /* Rebase after a stall or an explicitly forced input frame. */
    if(!c->active || late>=16667 || late<=-1000){
        c->due=now;
        c->phase=0;
    }
    c->due+=16666+(c->phase!=0);
    if(++c->phase==3) c->phase=0;
    c->active=1;
}
