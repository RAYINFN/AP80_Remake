/* The panel: two buffers in the kernel, one of them is always free for the next picture. Also the ring that turns while the system starts. */
#include "gfx.h"
#include "loop.h"
#include "panel.h"
static int fd=-1,ready,nbuf=2; static char*fbp; static u32 smem; static u32 var[40];
static volatile u32*kst; static int front=-1; volatile int shutting; volatile int fb_flips; int scr_sim;
#define GRAB 0x80044660u
#define SEND 0x80044661u
/* Without a panel (tests on another machine) the pictures go into a file: /tmp/fb.raw, and each one leaves a line in /tmp/flip.log */
static int simlog=-1,sim_cur; static int sim(u32 rq,int*a){ if(rq==GRAB){ *a=sim_cur^=1; k_write(simlog,"G\n",2); } else if(rq==SEND){ long t[2]; S2(4263,1,t); char b[40]; int n=snprintf(b,40,"F %ld.%06ld\n",t[0],t[1]/1000); k_write(simlog,b,n); static u32 l; u32 u=usnow(); if(u-l<16000){ long w[2]={0,(16000-(u-l))*1000L}; S2(4166,w,0); } l=usnow(); } return 0; }
static int fbctl(u32 rq,void*a){ return scr_sim?sim(rq,a):(int)S3(4054,fd,rq,a); }
int scr_ready(void){ return ready&&!shutting; }
static u32*buf(int i){ return (u32*)(fbp+(smem/(u32)nbuf*(u32)i&~3u)); }
int scr_front(void){ return front; }
void scr_init(void){ u8 fx[80]; memset(fx,0,80); fd=k_open("/dev/fb0",2|0x80000,0); if(fd<0){ scr_sim=1; fd=k_open("/tmp/fb.raw",2|0x100,0644); smem=SW*SH*8; S2(4093,fd,smem); simlog=k_open("/tmp/flip.log",1|0x100|0x200,0644); } else { if((int)S3(4054,fd,0x4602,fx)<0||(int)S3(4054,fd,0x4600,var)<0) return; u32 ll; memcpy(&smem,fx+20,4); memcpy(&ll,fx+44,4); nbuf=ll&&var[1]?smem/(ll*var[1]):2; if(nbuf<2) return; if(nbuf>2){ smem=ll*var[1]*2; nbuf=2; } }
    long p=rsc(4210,0,smem,3,1,fd,0); if(p<=0&&p>-4096) return; fbp=(char*)p; ready=1; int m=scr_sim?-1:k_open("/dev/mem",0,0); if(m>=0){ p=rsc(4210,0,4096,1,1,m,0x598000>>12); if(p>0||p<-4096) kst=(volatile u32*)(p+0x4a0); k_close(m); } }
/* states in the kernel: 0 free, 1 being drawn, 2 queued, 3 being sent. Never more than one picture in the queue: it would be sent out of turn */
static struct panel_clock panel;
static int trace=-1, bt_audio;
static u32 trace_begin,sample_start, frame_at, grab_at, draw_at;
static struct {
    u32 frames, errors, quick, waits, edges, over, prep, grab, draw, queue, send, peak;
} stats;

void scr_frame_start(u32 now,int bt){
    frame_at=now;
    bt_audio=bt;
    if(panel.valid && !scan_left(&panel,now)) panel.valid=0;
}
u32 scr_deadline(u32 due){
    return panel.valid ? panel_due(&panel,usnow(),due) : due;
}
static void queue_empty(void){
    if(!kst) return;
    u32 last=0;
    int queued=-1;
    for(int i=0;i<80;i++){
        u32 a=kst[0],b=kst[1];
        if(a>3||b>3){ kst=0; panel.valid=0; return; }
        if(a!=2&&b!=2){
            if(queued>=0 && (queued?b:a)==3){
                u32 end=usnow();
                if(end-last<=1500){
                    panel_edge(&panel,last+(end-last)/2);
                    stats.edges++;
                }
            }
            return;
        }
        last=usnow();
        if(!i) stats.waits++;
        queued=a==2?0:1;
        int delay=queue_sleep(&panel,last);
        if(delay==1200 && i<78) i+=2; else delay=400;
        long t[2]={0,delay*1000};
        S2(4166,t,0);
    }
}
static volatile int booting,bquit;
static void quick_init(void);
static void trace_init(void){
    struct kst s;
    if(!scr_sim && k_stat("/mnt/sd_0/fps_test.txt",&s)<0) return;
    trace=k_open("/tmp/frame_stats.txt",1|0x100|0x200|0x80000,0644);
    trace_begin=sample_start=usnow();
}
int scr_begin(int*index,u32**base){ if(!scr_ready()) return 0; { static int once; if(!once){ once=1; quick_init(); trace_init(); } } if(booting){ bquit=1; for(int i=0;i<300&&booting;i++) nap(2); booting=0; front=-1; r_forget(); }
    if(trace>=0) grab_at=usnow();
    int i=0;
    if(fbctl(GRAB,&i)<0||i<0||i>1){ stats.errors++; return 0; }
    if(trace>=0) draw_at=usnow();
    *index=i; *base=buf(i); front=i; return 1; }
/* lcdctl has taught the kernel to write back both caches when the call that sends a picture carries this number */
#define SENDQ ((void*)0x46415354)
#define STUB (0x0c000000|0x13d28>>2)
int scr_q; static char*quick;
u32*scr_quick(int i,u32*o){ if(!quick) return o; scr_q=1; return (u32*)(quick+(smem/(u32)nbuf*(u32)i&~3u)); }
int scr_isquick(void){ return quick!=0; }
static void quick_init(void){ if(scr_sim) return; int m=k_open("/dev/mem",2,0); if(m<0) return; long p=rsc(4210,0,4096,1,1,m,0x206000>>12); int ok=0; if(p>0||p<-4096){ ok=*(volatile u32*)(p+0xb7c)==STUB; S2(4091,(void*)p,4096); }
    u8 x[80]; memset(x,0,80); u32 pa=0,len=0; if(ok&&(int)S3(4054,fd,0x4602,x)>=0){ memcpy(&pa,x+16,4); memcpy(&len,x+20,4); if(len>=smem&&len<0x400000&&pa>=0x100000&&pa+len<=0x4000000&&!(pa&4095)&&!(smem/2&31)){ p=rsc(4210,0,(len+4095)&~4095u,3,1,m,pa>>12); if(p>0||p<-4096) quick=(char*)p; } } k_close(m); }
/* Buffer timings in RAM. Write at most one line per second during the
 * optional SD test, never from a separate profiling thread. */
static void record_flip(u32 drawn,u32 queued,u32 end){
    u32 total=end-frame_at;
    stats.frames++;
    stats.quick+=scr_q!=0;
    stats.prep+=grab_at-frame_at;
    stats.grab+=draw_at-grab_at;
    stats.draw+=drawn-draw_at;
    stats.queue+=queued-drawn;
    stats.send+=end-queued;
    stats.over+=total>16644;
    if(total>stats.peak) stats.peak=total;
    frame_at=end;
    if(end-sample_start<1000000) return;
    char line[384];
    u32 n=stats.frames;
    int len=snprintf(line,sizeof line,
        "UI t_ms=%u span_ms=%u frames=%u bt=%d quick=%u waits=%u edges=%u errors=%u "
        "prep_us=%u grab_us=%u draw_us=%u queue_us=%u send_us=%u peak_us=%u over=%u\n",
        end/1000,(end-sample_start)/1000,n,bt_audio,stats.quick,stats.waits,stats.edges,
        stats.errors,stats.prep/n,stats.grab/n,stats.draw/n,stats.queue/n,stats.send/n,stats.peak,stats.over);
    if(len>0 && len<(int)sizeof line) k_write(trace,line,len);
    memset(&stats,0,sizeof stats);
    sample_start=end;
    if(end-trace_begin>95000000){ k_close(trace); trace=-1; }
}
void scr_flip(void){
    u32 drawn=trace>=0?usnow():0;
    queue_empty();
    u32 queued=trace>=0?usnow():0;
    if(fbctl(SEND,scr_q?SENDQ:0)<0){ stats.errors++; panel.valid=0; front=-1; r_forget(); }
    else fb_flips++;
    if(trace>=0) record_flip(drawn,queued,usnow());
    scr_q=0;
}
/* the panel sleeps and wakes; what it shows afterwards is not known */
void scr_power(int on){ panel.valid=0; if(scr_sim||!ready) return; int v=!on; S3(4054,fd,0x80044620u,&v); if(on) S3(4054,fd,0x4606,var); r_forget(); }
static void*ring(void*x){ enum{ S=72 }; static u8 cov[S][S],ang[S][S]; for(int y=0;y<S;y++) for(int k=0;k<S;k++){ float dx=k+.5f-S/2,dy=y+.5f-S/2,d=__builtin_sqrtf(dx*dx+dy*dy),a=d>29?3.2f-d+29:3.2f-29+d; cov[y][k]=(u8)(CLAMP(a,0,1)*255); float ax=dx<0?-dx:dx,ay=dy<0?-dy:dy,q=ax<ay?ax/ay:ay/ax,t=q*(.7854f+.273f*(1-q)); if(ax>ay) t=1.5708f-t; if(dy>0) t=3.1416f-t; if(dx<0) t=6.2832f-t; ang[y][k]=(u8)(int)(t*40.743f); }
    u32 t0=msnow(); for(int n=0;!bquit;n++){ int i=0; if(fbctl(GRAB,&i)<0){ nap(16); continue; } if(i<0||i>1) i=0; int t=(int)(msnow()-t0),dim=t<250?t*256/250:256,ph=(t*1000/16*256/59375)&255; u32*o=buf(i); if(n<2) for(int k=0;k<SW*SH;k++) o[k]=0xff000000;
        for(int y=0;y<S;y++) for(int k=0;k<S;k++) if(cov[y][k]){ int v=MAX(255-((ph-ang[y][k])&255)*255/215,26)*cov[y][k]/255*dim>>8; o[(long)SH*(SW-1-(180-S/2+k))+240-S/2+y]=0xff000000|v<<16|v<<8|v; } fbctl(SEND,0); nap(9); } booting=0; return x; }
void boot_begin(void){ if(!ready||booting) return; booting=1; bquit=0; if(spawn(ring,0)) booting=0; }
int booting_(void){ return booting; }
