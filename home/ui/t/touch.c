/* Replay evdev frames without touching real hardware. */
#define main player_main
#include "../loop.c"
#undef main
#include <assert.h>

static u32 now=1000;
static int held,downs,ups,moves,cancels;
u32 msnow(void){ return now; }
long rsc(long nr,long a,long b,long c,long d,long e,long f){
    switch(nr){
    case 4078: ((long*)a)[0]=now/1000; ((long*)a)[1]=(now%1000)*1000; return 0;
    case 4188: return 0;
    case 4054:
        assert(b==(long)0x40604518u);
        ((u8*)c)[330/8]=held<<(330%8);
        return 96;
    default: assert(0);
    }
    return -1;
}
void s_awake(void){}
void ui_cancel_touch(void){ cancels++; }
void ui_touch(int k,int x,int y,i64 t){
    if(k==K_DOWN) downs++;
    else if(k==K_UP) ups++;
    else moves++;
}
static void send(int type,int code,int value){
    struct iev ev={now/1000,now%1000*1000,type,code,value};
    event(&ev,wall());
}
static void press(void){
    send(1,330,1); send(3,53,21); send(3,54,76); send(0,0,0);
}
static void release(void){
    send(1,330,0); send(0,0,0);
}
int main(void){
    tc.fd=5;
    tc.per=12000;
    press();
    now+=20;
    send(3,53,56); send(0,0,0);
    release();
    fingers();
    assert(touch_idle() && downs==1 && moves==1 && ups==1);
    press(); fingers();
    assert(!touch_idle());
    send(0,3,0); send(3,53,101); release(); fingers();
    assert(touch_idle() && cancels==1 && ups==1);
    press(); fingers();
    held=1;
    now+=350;
    drain();
    assert(!touch_idle() && cancels==1);
    held=0;
    now+=350;
    drain();
    assert(touch_idle() && cancels==2 && ups==1);
    press(); fingers();
    press(); release(); fingers();
    assert(touch_idle() && cancels==3 && downs==5 && ups==2);
    puts("OK: pending release, SYN_DROPPED, held finger and lost release");
}
