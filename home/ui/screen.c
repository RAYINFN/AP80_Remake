/* The panel: two buffers in the kernel, one of them is always free for the next picture. Also the ring that turns while the player starts. */
#include "gfx.h"
#include "loop.h"
#define XRES (*(int*)0xb6e490)
#define YRES (*(int*)0xb6e494)
#define READY (*(int*)0x116e530)
#define NBUF (*(int*)0x116e534)
#define FBFD (*(int*)0x116e538)
#define FBP (*(char**)0x116e548)
#define SMEM (*(u32*)0x116e560)
static volatile u32*kst; static int front=-1; volatile int shutting; volatile int fb_flips;
extern int shim_ioctl(int,unsigned long,void*) __attribute__((weak));     /* only in the emulator */
int kioctl(int fd,unsigned long rq,void*arg){ return shim_ioctl?shim_ioctl(fd,rq,arg):(int)S3(4054,fd,rq,arg); }
int scr_ready(void){ return READY&&!shutting; }
static u32*buf(int i){ return (u32*)(FBP+((NBUF>0?SMEM/(u32)NBUF:0)*(u32)i&~3u)); }
int scr_front(void){ return front; }
void scr_init(void){ int m=k_open("/dev/mem",0,0); if(m>=0){ long p=rsc(4210,0,4096,1,1,m,0x598000>>12); if(p>0||p<-4096) kst=(volatile u32*)(p+0x4a0); k_close(m); } }
/* states in the kernel: 0 free, 1 being drawn, 2 queued, 3 being sent. Never more than one picture in the queue: it would be sent out of turn */
static void queue_empty(void){ if(!kst) return; for(int i=0;i<80;i++){ u32 a=kst[0],b=kst[1]; if(a>3||b>3){ kst=0; return; } if(a!=2&&b!=2) return; long t[2]={0,400000}; S2(4166,t,0); } }
static volatile int booting,bquit;
int scr_begin(int*index,u32**base){ if(!scr_ready()) return 0; if(booting){ bquit=1; for(int i=0;i<300&&booting;i++) nap(2); booting=0; front=-1; r_forget(); } int i=0; if(kioctl(FBFD,0x80044660u,&i)<0||i<0||i>1) return 0; *index=i; *base=buf(i); front=i; return 1; }
void scr_flip(void){ queue_empty(); kioctl(FBFD,0x80044661u,0); fb_flips++; }
/* the player itself still calls these; nothing of it reaches the panel */
int scr_player(unsigned long rq,void*arg){ if(rq==0x80044660u) *(int*)arg=*(int*)0x116e53c; else if(rq!=0x80044661u&&(rq&0xff00)==0x4600) r_forget(); return 0; }
static void*ring(void*x){ enum{ S=72 }; static u8 cov[S][S],ang[S][S]; for(int y=0;y<S;y++) for(int k=0;k<S;k++){ float dx=k+.5f-S/2,dy=y+.5f-S/2,d=__builtin_sqrtf(dx*dx+dy*dy),a=d>29?3.2f-d+29:3.2f-29+d; cov[y][k]=(u8)(CLAMP(a,0,1)*255); float ax=dx<0?-dx:dx,ay=dy<0?-dy:dy,q=ax<ay?ax/ay:ay/ax,t=q*(.7854f+.273f*(1-q)); if(ax>ay) t=1.5708f-t; if(dy>0) t=3.1416f-t; if(dx<0) t=6.2832f-t; ang[y][k]=(u8)(int)(t*40.743f); }
    u32 t0=msnow(); for(int n=0;!bquit;n++){ int i=0; if(kioctl(FBFD,0x80044660u,&i)<0){ nap(16); continue; } if(i<0||i>1) i=0; int t=(int)(msnow()-t0),dim=t<250?t*256/250:256,ph=(t*1000/16*256/59375)&255; u32*o=buf(i); if(n<2) for(int k=0;k<SW*SH;k++) o[k]=0xff000000;
        for(int y=0;y<S;y++) for(int k=0;k<S;k++) if(cov[y][k]){ int v=MAX(255-((ph-ang[y][k])&255)*255/215,26)*cov[y][k]/255*dim>>8; o[(long)SH*(SW-1-(180-S/2+k))+240-S/2+y]=0xff000000|v<<16|v<<8|v; } kioctl(FBFD,0x80044661u,0); nap(9); } booting=0; return x; }
void boot_begin(void){ if(!READY||booting) return; booting=1; bquit=0; if(spawn(ring,0)) booting=0; }
int booting_(void){ return booting; }
