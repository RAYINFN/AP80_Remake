#include <assert.h>
#include <stdio.h>
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>

static int denied,fallback;
static int try_rr(pthread_t t,int policy,const struct sched_param *p){
    assert(pthread_equal(t,pthread_self()));
    assert(policy==SCHED_RR && p->sched_priority==20);
    return denied;
}
static int try_nice(int scope,int pid,int value){
    assert(scope==PRIO_PROCESS && pid==0 && value==-12);
    fallback++;
    return 0;
}
#define pthread_setschedparam try_rr
#define setpriority try_nice
#include "../audio_sched.h"

int main(void){
    pcm_priority();
    assert(!fallback);
    denied=1;
    pcm_priority();
    assert(fallback==1);
    assert(decoder_nice(0,0,0)==-5);
    assert(decoder_nice(32768,0,-5)==-2);
    const int rates[]={8000,44100,48000,88200,96000,176400,192000};
    for(unsigned i=0;i<sizeof rates/sizeof *rates;i++){
        int r=rates[i];
        assert(decoder_nice(r/5-1,r,-2)==-5);
        assert(decoder_nice(r/5,r,-2)==-2);
        assert(decoder_nice(r/2-1,r,-5)==-5);
        assert(decoder_nice(r/2,r,-5)==-2);
        assert(refill_frames(r)==(r>=96000?16384:8192));
        assert((1<<18)-65536-refill_frames(r)>r/2);
    }
    puts("OK: real-time fallback, decoder hysteresis and refill margin");
}
