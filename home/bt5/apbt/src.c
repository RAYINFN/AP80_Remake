/* From the player to headphones. The player's samples come over /tmp/bt_pcm: a head of three words (magic, rate, pairs) and that many pairs of 32 bit samples, 24 of them used.
 * They are brought to the rate of the codec, coded, and sent as fast as they are played, not faster. The writer waits on the socket: that is what gives the player its speed. */
#include "ap.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <libswresample/swresample.h>
#include <libavutil/channel_layout.h>
static struct{ int fd,codec,rate,q,mtu,ok,gen; u8 cfg[16]; } S={ .fd=-1 }; static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv; static volatile int want_,rate_,late_,quit_; static volatile float gain_=1; volatile u32 src_pk,src_by; int src_wake=-1;
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
static void poke(void){ if(src_wake>=0){ ssize_t r=write(src_wake,"s",1); (void)r; } }
/* the stream is open and started / it is not any more: when this returns the socket is not in use */
void src_ready(int fd,int codec,int rate,int q,const u8*cfg,int mtu){ pthread_mutex_lock(&mu); S.fd=fd; S.codec=codec; S.rate=rate; S.q=q; S.mtu=mtu; memcpy(S.cfg,cfg,16); S.ok=1; S.gen++; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); }
void src_gone(void){ pthread_mutex_lock(&mu); S.ok=0; S.fd=-1; S.gen++; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); }
int src_want(int*rate){ if(rate) *rate=rate_; return want_; }      /* is there music to send, and at what rate */
void src_gain(int v){ gain_=v<=0?0:powf(10,-(100-(v>100?100:v))*.5f/20); }      /* half a dB for each step, like the chip */
void src_quality(int q){ pthread_mutex_lock(&mu); S.q=q; S.gen++; pthread_mutex_unlock(&mu); }
/* one packet: when its time has come */
#define LEAD .08      /* so much is always on its way before its time: the picture on the screen may take the processor for a moment */
static double due; static int rt_; static int egen; static int out(const u8*p,int n,int smp){ double t=now(); if(due<t-.25||due>t+.25) due=t; double w=due-t-LEAD; if(w>0) usleep(w*1e6); due+=(double)smp/rt_; for(int i=0;i<200;i++){ pthread_mutex_lock(&mu); if(!S.ok||S.gen!=egen){ pthread_mutex_unlock(&mu); return -1; } int f=S.fd,r=send(f,p,n,MSG_DONTWAIT|MSG_NOSIGNAL),e=errno; pthread_mutex_unlock(&mu); if(r>=0){ src_pk++; src_by+=n; return 0; } if(e!=EAGAIN&&e!=ENOBUFS) return -1; if(!i) late_++; struct pollfd q={f,POLLOUT}; poll(&q,1,20); usleep(2000); } return -1; }
/* The PCM header and payload normally arrive in one sendmsg. Only poll
 * when the next read would block. A partial record must never be skipped. */
static int full(int fd,void*buf,int n,int ms){
    int done=0;
    while(done<n){
        int r=recv(fd,(char*)buf+done,n-done,MSG_DONTWAIT);
        if(r>0){ done+=r; continue; }
        if(!r) return -1;
        if(errno==EINTR) continue;
        if(errno!=EAGAIN&&errno!=EWOULDBLOCK) return -1;
        struct pollfd p={fd,POLLIN,0};
        r=poll(&p,1,done?2000:ms);
        if(!r) return done?-1:-2;
        if(r<0&&errno!=EINTR) return -1;
    }
    return done;
}
static void*run(void*x){ setpriority(PRIO_PROCESS,syscall(SYS_gettid),-2); struct sockaddr_un a={AF_UNIX,"/tmp/bt_pcm"}; unlink(a.sun_path); int l=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0); if(l<0||bind(l,(void*)&a,sizeof a)<0||listen(l,2)<0){ say("bt_pcm: %s\n",strerror(errno)); return 0; }
    static int32_t in[2*4096],o[2*(4096*4+64)]; int f=-1; SwrContext*sw=0; int sr=0,dr=0,open_=0; double tq=0; int lt=0; for(;;){ if(f<0){ f=accept4(l,0,0,SOCK_CLOEXEC); if(f<0){ usleep(100000); continue; } } struct pollfd p={l,POLLIN}; if(poll(&p,1,0)==1){ int g=accept4(l,0,0,SOCK_CLOEXEC); if(g>=0){ close(f); f=g; } }      /* the newest one counts */
        u32 h[3]; int r=full(f,h,12,want_?1500:-1); if(r==-2){ want_=0; poke(); continue; } if(r<0||h[0]!=0x4d435042||h[1]<8000||h[1]>384000||h[2]>4096||(h[2]&&full(f,in,h[2]*8,2000)<0)){ close(f); f=-1; if(want_){ want_=0; poke(); } continue; } if(!h[2]) continue;
        if(!want_||rate_!=(int)h[1]){ rate_=h[1]; want_=1; poke(); } pthread_mutex_lock(&mu); static int miss=-1; if(!S.ok&&miss!=S.gen){ struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts); ts.tv_sec+=2; while(!S.ok) if(pthread_cond_timedwait(&cv,&mu,&ts)){ miss=S.gen; break; } } int ok=S.ok,gen=S.gen,cd=S.codec,rt=S.rate,q=S.q,mt=S.mtu; u8 cfg[16]; memcpy(cfg,S.cfg,16); pthread_mutex_unlock(&mu);
        if(!ok){ open_=0; double w=(double)h[2]/h[1]; usleep(w*1e6); continue; }      /* nobody takes it: the music goes on without sound */
        if(!open_||gen!=egen){ egen=gen; rt_=rt; late_=lt=0; tq=now(); if(benc_open(cd,rt,q,cfg,mt,out)<0){ say("编码器打不开：%s %d Hz\n",cname[cd],rt); open_=0; usleep(200000); continue; } open_=1; sr=0; due=0; say("发送：%s %d Hz，来源 %d Hz\n",cname[cd],rt,h[1]); }
        if(sr!=(int)h[1]||dr!=rt){ swr_free(&sw); sr=h[1]; dr=rt; if(sr!=dr){ AVChannelLayout st=AV_CHANNEL_LAYOUT_STEREO; if(swr_alloc_set_opts2(&sw,&st,AV_SAMPLE_FMT_S32,dr,&st,AV_SAMPLE_FMT_S32,sr,0,0)<0||swr_init(sw)<0) swr_free(&sw); } }
        int n=h[2]; float g=gain_; if(g!=1) for(int i=0;i<2*n;i++) in[i]=(int32_t)(in[i]*g); const int32_t*s=in; if(sw){ for(int i=0;i<2*n;i++) in[i]=in[i]*256; u8*op=(u8*)o; const u8*ip=(u8*)in; n=swr_convert(sw,&op,4096*4+64,&ip,n); if(n<0) n=0; for(int i=0;i<2*n;i++) o[i]>>=8; s=o; }
        /* small pieces: a packet waits for its own time, not for the whole block */
        for(int i=0;i<n;i+=512) if(benc(s+2*i,n-i<512?n-i:512)<0){ if(S.gen==egen){ poke(); usleep(100000); } break; }
        /* LDAC gives way when the radio cannot keep up, and comes back after a while */
        if(cd==C_LDAC&&q<0){ double t=now(); if(late_-lt>8&&t-tq>.5){ if(benc_q()<2){ benc_ldac(benc_q()+1); if(verbose) say("LDAC：降低码率（%d）\n",benc_q()); } lt=late_; tq=t; } else if(t-tq>12){ if(late_-lt<2&&benc_q()>0) benc_ldac(benc_q()-1); lt=late_; tq=t; } } } return 0; }
void src_init(int wake){ src_wake=wake; pthread_condattr_t c; pthread_condattr_init(&c); pthread_condattr_setclock(&c,CLOCK_MONOTONIC); pthread_cond_init(&cv,&c); pthread_t t; pthread_create(&t,0,run,0); }
