/* The program itself: opens the devices, then goes round: fingers, keys, pages, frames, background work. Between two frames it sleeps in poll() until something happens. */
#include "ui.h"
#include "loop.h"
#include "sys.h"
#include "apps.h"
#include "shell.h"
#include "back.h"
#include "song.h"
struct pfd{ int fd; short ev,re; };
/* ---- fingers: everything the driver has is taken at once; one position per frame, for the time of the frame ---- */
struct iev{ long s,us; u16 type,code; int val; }; struct smp{ int x,y; i64 t; };
static struct{ int fd,x,y,got,frame,drop,down,per,button; u32 check; struct smp h[4]; int nh; struct{ int k; struct smp s; } q[32]; int n; int ex,ey,on; i64 et; } tc;
enum{ K_DOWN,K_MOVE,K_UP };
static i64 wall(void){ long t[2]; S2(4078,t,0); return t[0]*1000000LL+t[1]; }
static void push(int k,i64 t){ struct smp s={tc.x,tc.y,t}; if(k==K_MOVE){ if(tc.nh&&t-tc.h[tc.nh-1].t<1000){ tc.h[tc.nh-1].x=s.x; tc.h[tc.nh-1].y=s.y; } else { if(tc.nh){ int d=(int)(t-tc.h[tc.nh-1].t); if(d<60000) tc.per+=(d-tc.per)/8; } if(tc.nh==4){ memmove(tc.h,tc.h+1,3*sizeof s); tc.nh=3; } tc.h[tc.nh++]=s; } if(tc.n&&tc.q[tc.n-1].k==K_MOVE){ tc.q[tc.n-1].s=s; return; } }
    else if(k==K_DOWN){ tc.h[0]=s; tc.nh=1; } if(tc.n==32){ if(k==K_MOVE) return; memmove(tc.q,tc.q+2,30*sizeof tc.q[0]); tc.n=30; } tc.q[tc.n].k=k; tc.q[tc.n++].s=s; }
/* while the screen is off, and shortly after it has come on: the touch chip has just been started and may tell nonsense, or the end of a touch was never told.
 * A finger that is still there afterwards counts from then on, at the place where it is */
static int lit=1; static u32 lit_t; static int deaf(void){ return !lit||(int)(msnow()-lit_t)<160; }
static void lit_pass(void){ int v=s_screen(); if(v==lit) return; lit=v; lit_t=msnow(); tc.down=tc.on=tc.n=tc.nh=tc.got=0; tc.frame=tc.drop=0; ui_off(); }
/* Lost input must never turn into a tap on a newly indexed row. */
static void cancel_contact(void){
    tc.down=tc.on=tc.n=tc.nh=tc.frame=tc.got=tc.drop=0;
    ui_cancel_touch();
}
static int panel_pressed(void){
    u8 key[96]={0};
    if((int)S3(4054,tc.fd,0x40604518u,key)<0) return -1; /* EVIOCGKEY */
    return (key[330/8]>>(330%8))&1;
}
static void event(const struct iev*e,i64 now){
    if(e->type==0 && e->code==3){ /* SYN_DROPPED */
        cancel_contact();
        tc.drop=1;
        return;
    }
    if(tc.drop){
        /* Discard through the next SYN_REPORT, including partial coordinates. */
        if(e->type==0 && !e->code) tc.drop=0;
        return;
    }
    if(e->type==3 && !tc.frame){
        if(e->code==0||e->code==53){ tc.x=e->val; tc.got|=1; }
        else if(e->code==1||e->code==54){ tc.y=e->val; tc.got|=2; }
    }else if(e->type==1 && e->code==330){
        tc.button=1;
        tc.got|=e->val?8:4;
    }else if(e->type==0 && e->code==2) tc.frame=1;
    else if(e->type==0 && !e->code){
        int got=tc.got;
        tc.got=tc.frame=0;
        if(deaf() || !got) return;
        i64 t=e->s*1000000LL+e->us;
        if(t>now||now-t>500000) t=now;
        if(got&4){
            if(tc.down) push(K_UP,t);
            tc.down=0;
        }else{
            /* evdev only emits a new BTN_TOUCH press on a state change. */
            if(tc.down && (got&8)) cancel_contact();
            push(tc.down?K_MOVE:K_DOWN,t);
            tc.down=1;
            tc.check=msnow()+300;
        }
    }
}
static void drain(void){
    static struct iev b[64];
    if(tc.fd<=0) return;
    struct pfd p={tc.fd,1,0};
    for(int k=0;k<8;k++){
        p.re=0;
        if((int)S3(4188,&p,1,0)<=0||!(p.re&1)) break;
        int r=k_read(tc.fd,b,sizeof b);
        if(r<(int)sizeof *b) break;
        i64 now=wall();
        for(int i=0;i<r/(int)sizeof *b;i++) event(b+i,now);
    }
    /* A missing release must not hold the library refresh indefinitely.
     * Check the actual key state, never cancel a stationary long press. */
    if(tc.button && tc.down && !tc.n && !tc.got && (int)(msnow()-tc.check)>=0){
        tc.check=msnow()+300;
        if(panel_pressed()==0) cancel_contact();
    }
}
static void where(i64 t,int*x,int*y){ int n=tc.nh; const struct smp*l=&tc.h[n-1]; *x=l->x; *y=l->y; if(n<2) return; const struct smp*a=l-1,*b=l; if(t<l->t){ while(a>tc.h&&t<a->t){ a--; b--; } if(t<a->t) t=a->t; } else { if(t-l->t>20000+tc.per) return; if(t-l->t>8000) t=l->t+8000; } int d=(int)(b->t-a->t),u=(int)(t-a->t); if(d<2000||d>60000) return; *x=CLAMP(a->x+(b->x-a->x)*u/d,0,359); *y=CLAMP(a->y+(b->y-a->y)*u/d,0,479); }
int touch_idle(void){ return !tc.on&&!tc.down&&!tc.n; }
static void out(int k,int x,int y,i64 t){ tc.on=k!=K_UP; if(k!=K_UP){ tc.ex=x; tc.ey=y; } tc.et=t; ui_touch(k,tc.ex,tc.ey,t); }
/* 1: something was told */
static int fingers(void){ if(tc.n||tc.down) s_awake(); i64 now=wall(); if(now<tc.et) tc.et=0; int since=(int)MIN(now-tc.et,1000000LL);
    /* Deliver completed gestures before sleeping in poll again. Only a
     * final move for a still-active contact needs interpolation. */
    int used=0;
    while(used<tc.n){
        int k=tc.q[used].k;
        if(k==K_MOVE && used+1==tc.n && tc.down) break;
        struct smp s=tc.q[used++].s;
        if(k==K_DOWN) out(k,s.x,s.y,s.t);
        else if(tc.on && (k==K_UP||s.x!=tc.ex||s.y!=tc.ey)) out(k,s.x,s.y,s.t);
    }
    if(used){
        tc.n-=used;
        memmove(tc.q,tc.q+used,tc.n*sizeof tc.q[0]);
    }
    if(!tc.on){ if(tc.n&&!tc.down) tc.n=0; return 0; } if(!tc.nh) return 0; if(since<11000) return 0; int lag=CLAMP(tc.per-6000,5000,30000),x,y; where(now-lag,&x,&y); if(now-lag>=tc.h[tc.nh-1].t) tc.n=0; if(x==tc.ex&&y==tc.ey) return 0; out(K_MOVE,x,y,now-lag); return 1; }
/* ---- the devices ---- the touch panel is the one that tells places; the others have keys */
#define NKEY 8
static struct{ int fd; int remote; } kd[NKEY]; static int nk; static void devs_open(void){ for(int i=0;i<10;i++){ char p[40],nm[64]; snprintf(p,40,"/dev/input/event%d",i); int f=k_open(p,0x80|0x80000,0); if(f<0) continue; u32 bits=0; memset(nm,0,64); S3(4054,f,0x40044520,&bits); S3(4054,f,0x40404506,nm); u32 ab[2]={0,0}; if(bits&8) S3(4054,f,0x40084523,ab); if((ab[1]&1u<<21||!strncmp(nm,"ft6",3))&&!tc.fd){ tc.fd=f; tc.per=12000; continue; } if((bits&6)&&nk<NKEY){ kd[nk].fd=f; kd[nk++].remote=strcmp(nm,"gpio-keys")&&strncmp(nm,"sa-ring",7); } else k_close(f); }
    if(!tc.fd&&scr_sim){ S3(4014,"/tmp/ev0",0010666,0); S3(4014,"/tmp/ev1",0010666,0); tc.fd=k_open("/tmp/ev0",2|0x80|0x80000,0); tc.per=12000; int f=k_open("/tmp/ev1",2|0x80|0x80000,0); if(f>=0){ kd[nk].fd=f; kd[nk++].remote=0; } } }
static void keys(void){ struct iev b[16]; for(int i=0;i<nk;i++){ int r; while((r=k_read(kd[i].fd,b,sizeof b))>=16) for(int k=0;k<r/16;k++) if(b[k].type==1){ int d=(int)(wall()/1000-(b[k].s*1000LL+b[k].us/1000)); key_event(b[k].code,b[k].val,kd[i].remote,kd[i].fd,msnow()-(d>0&&d<3000?d:0)); } } }
/* what came while the device slept is old */
void input_flush(void){ struct iev b[32]; for(int i=0;i<nk;i++) while(k_read(kd[i].fd,b,sizeof b)>=16); if(tc.fd>0) while(k_read(tc.fd,b,sizeof b)>=16); tc.down=tc.n=tc.nh=tc.got=0; }
int input_waiting(void){ struct pfd q[NKEY]; for(int i=0;i<nk;i++) q[i]=(struct pfd){kd[i].fd,1,0}; return nk&&(int)S3(4188,q,nk,0)>0; }
/* ---- the loop ---- */
int main(int c,char**v){ scr_init(); boot_begin(); devs_open(); sys_init(); ui_init(); ui_lang(); ui_look(); for(;;){ u32 t0=msnow(); keys(); drain(); sys_pass(); lit_pass(); song_pass(); first_pass(); fingers();
        /* A negative UI deadline means no timer. Input still wakes poll immediately. */
        int w=250;
        if(s_screen()){
            if(!ui_pending() || !ui_wait()) ui_frame();
            /* Keep the fast path for audio, device transitions and pending commands.
             * On an empty, idle player poll still wakes immediately for input. */
            int idle = !N.has && !N.play && !poll_soon && apd_up() &&
                       !bt_get() && !con_busy() && !radio_on();
            int left=(idle ? 200 : 100)-(int)(msnow()-t0);
            w=ui_wait();
            if(w<0||w>left) w=MAX(0,left);
        }
        int k=key_wait();
        if(k>=0&&k<w) w=k;
        struct pfd q[NKEY+1]; int n=0; for(int i=0;i<nk;i++) q[n++]=(struct pfd){kd[i].fd,1,0}; if(tc.fd>0&&s_screen()) q[n++]=(struct pfd){tc.fd,1,0}; S3(4188,q,n,w); } }
