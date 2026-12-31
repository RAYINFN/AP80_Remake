/* Session gating for the optional Bluetooth cover worker. */
#include <unistd.h>
#include <stdarg.h>
static long fake_io(long op,...);
#define syscall fake_io
#include "../apbt/avrcp.c"
#undef syscall
#include <assert.h>
int verbose;
void say(const char *fmt,...){ assert(0); }

/* Simulate a valid empty SDP result. Only AVRCP's direct syscalls
 * are intercepted. pthread scheduling and the worker itself are real. */
static int queries;
static long fake_io(long op,...){
    va_list args;
    va_start(args,op);
    long result=0;
    int arg=op==NR(188)?0:va_arg(args,int);
    switch(op){
    case NR(263): result=syscall(op,arg,va_arg(args,long *)); break;
    case NR(183): result=9; break;
    case NR(55): case NR(170): case NR(6): break;
    case NR(188): result=1; break;
    case NR(4):
        (void)va_arg(args,const void *);
        result=va_arg(args,size_t);
        queries++;
        break;
    case NR(3): {
        const u8 reply[]={7,0,1,0,3,0,0,0};
        memcpy(va_arg(args,void *),reply,sizeof reply);
        result=sizeof reply;
        break;
    }
    default: assert(0);
    }
    va_end(args);
    return result;
}

int main(void){
    A.fd=5;
    A.gen=1;
    A.up=1;
    caps=1;
    assert(cover_needed());
    cover_running=1;
    assert(!cover_needed());
    pthread_t worker;
    alarm(6);
    assert(!pthread_create(&worker,0,cover_thr,0));
    assert(!pthread_join(worker,0));
    alarm(0);
    assert(queries==1 && !cover_running && cover_exhausted==A.gen);
    for(int i=0;i<1000;i++) assert(!cover_needed());
    A.gen++;
    assert(cover_needed());
    rc_src=1;
    assert(!cover_needed());
    rc_src=0;
    A.up=0;
    assert(!cover_needed());
    puts("OK: cover worker suppressed until a new receiver session");
}
