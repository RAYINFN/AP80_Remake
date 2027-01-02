/* apd: everything of the AP80 that sounds by itself. Music files, the radio and the USB sound card come together here and go to the sound chip or, over apbt, to Bluetooth headphones.
 * It is told what to do through /tmp/apd.sock (one datagram, one command) and tells its state in /tmp/apd.st. "apd -m DIR" is the search for music (scan.c). */
#include "ap80play.h"
#include "card.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include "../audio_sched.h"
#include <signal.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#define VERSION "1.0"
#define L_VOL "Left Playback Volume"
#define R_VOL "Right Playback Volume"
#define PORT "Output Port Switch"
#define FILTER "Digital Filter"
static FILE*lg; static int serve;
static void say(const char*f,...){ va_list a; static long sz; if(!serve){ va_start(a,f); vprintf(f,a); fflush(stdout); va_end(a); } if(lg&&sz<200000){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); sz+=fprintf(lg,"%ld.%03ld ",(long)t.tv_sec,t.tv_nsec/1000000); va_start(a,f); sz+=vfprintf(lg,f,a); fflush(lg); va_end(a); } }
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
static double cpu(void){ struct rusage r; getrusage(RUSAGE_SELF,&r); return r.ru_utime.tv_sec+r.ru_stime.tv_sec+(r.ru_utime.tv_usec+r.ru_stime.tv_usec)/1e6; }
static const char*base(const char*p){ const char*s=strrchr(p,'/'); return s?s+1:p; }
static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv; static int wk[2]={-1,-1}; static void wake(void){ if(wk[1]>=0){ ssize_t r=write(wk[1],"x",1); (void)r; } }
static int wait_ms(int ms){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); t.tv_nsec+=ms%1000*1000000L; t.tv_sec+=ms/1000+t.tv_nsec/1000000000L; t.tv_nsec%=1000000000L; return pthread_cond_timedwait(&cv,&mu,&t); }

/* ---- the list ---- a file with one song in a line: path, and when it is a piece of a file, a tab, its begin, a tab and its end in ms */
static char*tx; static size_t txn; static u32*of; static int nf; static int*perm,*pinv; static int mode; enum{ M_ORDER,M_ONE,M_SHUF,M_ALL };
static u32 rnd(void){ static u32 s; if(!s){ int f=open("/dev/urandom",O_RDONLY|O_CLOEXEC); if(f<0||read(f,&s,4)!=4) s=(u32)(now()*1e6); if(f>=0) close(f); s|=1; } s^=s<<13; s^=s>>17; s^=s<<5; return s; }
static void shuffle(int head){ for(int i=0;i<nf;i++) perm[i]=i; for(int i=nf-1;i>0;i--){ int j=rnd()%(i+1),t=perm[i]; perm[i]=perm[j]; perm[j]=t; } if(head>=0) for(int i=0;i<nf;i++) if(perm[i]==head){ perm[i]=perm[0]; perm[0]=head; break; } for(int i=0;i<nf;i++) pinv[perm[i]]=i; }
static void drop_list(void){ if(tx) munmap(tx,txn+1); free(of); free(perm); free(pinv); tx=0; of=0; perm=pinv=0; nf=0; }
static int load_list(const char*p){ drop_list(); int f=open(p,O_RDONLY|O_CLOEXEC); struct stat s; if(f<0) return -1; if(fstat(f,&s)||!s.st_size){ close(f); return -1; } txn=s.st_size; tx=mmap(0,txn+1,PROT_READ|PROT_WRITE,MAP_PRIVATE,f,0); close(f); if(tx==MAP_FAILED){ tx=0; return -1; } int n=0; for(char*q=tx;q<tx+txn;){ n++; q=memchr(q,'\n',tx+txn-q); if(!q) break; q++; } of=malloc(n*4+4); perm=malloc(n*4+4); pinv=malloc(n*4+4); if(!of||!perm||!pinv){ nf=0; drop_list(); return -1; } for(char*q=tx;q<tx+txn&&nf<n;){ if(*q!='\n') of[nf++]=q-tx; q=memchr(q,'\n',tx+txn-q); if(!q) break; q++; } return nf?0:-1; }
struct item{ char p[1100]; u32 a,b; }; static int item(int k,struct item*o){ o->p[0]=0; o->a=o->b=0; if(k<0||k>=nf) return 0; const char*s=tx+of[k],*e=memchr(s,'\n',tx+txn-s),*t; if(!e) e=tx+txn; int l=e-s; if((t=memchr(s,'\t',l))){ o->a=strtoul(t+1,0,10); t=memchr(t+1,'\t',e-t-1); if(t) o->b=strtoul(t+1,0,10); l=(const char*)memchr(s,'\t',l)-s; } if(l>1090) l=1090; memcpy(o->p,s,l); o->p[l]=0; return 1; }
/* the song after k: by itself at its end, or because somebody wants it. -1: none */
static int next_of(int k,int own){ if(nf<1) return -1; if(mode==M_ONE&&own) return k; if(mode==M_SHUF){ int i=pinv[k]+1; if(i>=nf){ int l=k; shuffle(-1); if(nf>1&&perm[0]==l){ perm[0]=perm[nf-1]; perm[nf-1]=l; pinv[perm[0]]=0; pinv[l]=nf-1; } i=0; } return perm[i]; } if(k+1<nf) return k+1; return mode==M_ORDER?own?-1:0:0; }
static int prev_of(int k){ if(nf<1) return -1; if(mode==M_SHUF){ int i=pinv[k]-1; return perm[i<0?nf-1:i]; } return k>0?k-1:nf-1; }

/* ---- volume ---- the chip's register: 0 is the loudest, 0.5 dB a step, 255 is silence. The interface knows the tables */
static int vl=200,vr=200,port_=2,filt=-1; static volatile int up_; static void vol(int l,int r){ ctl_set(L_VOL,l>255?255:l); ctl_set(R_VOL,r>255?255:r); }
/* The driver takes the power from the chip whenever the card is closed and only gives it back when an output is chosen, also the same one again. The chip then starts with
 * its own volume: ours is written before the first sample */
static int chip_up(void){ int r=ctl_set(PORT,port_); usleep(20000); vol(255,255); if(filt>=0) ctl_set(FILTER,filt); return r; }
static void fade(int in,int ms){ int n=ms/8; if(n<1) n=1; for(int i=1;i<=n;i++){ int k=in?n-i:i,d=k*(k+n)*60/(2*n*n); vol(k==n?255:vl+d,k==n?255:vr+d); usleep(8000); } }

/* ---- where the sound goes ---- */
static int to_bt,bt=-1,btr; static double bt_t; static int is_up,snk_rate,snk_bt;
static int bt_open(void){ struct sockaddr_un a={AF_UNIX,"/tmp/bt_pcm"}; int f=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0),z=24576; if(f<0) return -errno; setsockopt(f,SOL_SOCKET,SO_SNDBUF,&z,4); if(connect(f,(void*)&a,sizeof a)<0){ int e=-errno; close(f); return e; } bt=f; return 0; }
/* Keep PCM socket blocks within 23.3 ms at 44.1 kHz and above.
 * The encoder still paces individual Bluetooth packets. */
static int bt_block(int rate){ return rate>=88200?2048:1024; }
static int bt_put(const int32_t*b,int n){
    int limit=bt_block(btr);
    while(n>0){ int m=n>limit?limit:n; u32 h[3]={0x4d435042,btr,m}; struct iovec v[2]={{h,12},{(void*)b,m*8}}; struct msghdr g={.msg_iov=v,.msg_iovlen=2}; ssize_t want=12+m*8,r=sendmsg(bt,&g,MSG_NOSIGNAL); if(r<0&&errno==EINTR) continue; if(r<=0) return -EPIPE; for(char*q=(char*)b+(r>=12?r-12:0);r<want;){ if(r<12) return -EPIPE; ssize_t k=send(bt,q,want-r,MSG_NOSIGNAL); if(k<0&&errno==EINTR) continue; if(k<=0) return -EPIPE; r+=k; q+=k; } b+=2*m; n-=m; } return 0; }
static void snk_close(int quick){ if(!is_up) return; if(snk_bt){ close(bt); bt=-1; } else { if(!quick&&pcm_ready()) vol(255,255); pcm_close(); ctl_set(PORT,5); } is_up=0; up_=0; }
static int snk_open(int rate,int per,int fast){ int r; if(is_up&&snk_rate==rate&&snk_bt==to_bt&&(snk_bt||!per)) return 0; snk_close(0); if(to_bt){ if((r=bt_open())<0) return r; btr=rate; bt_t=now(); } else { if((r=pcm_open(rate,per))<0) return r; if((r=chip_up())<0) say("端口：%s\n",strerror(-r)); fade(1,fast?40:160); say("声卡 %d Hz，缓冲 %d × %d\n",rate,pset.n,pset.per); } is_up=1; up_=!to_bt; snk_rate=rate; snk_bt=to_bt; return 0; }
static int snk_write(const int32_t*b,int n){ return snk_bt?bt_put(b,n):pcm_write(b,n); }
static int snk_delay(void){ return !is_up?0:snk_bt?snk_rate/5:pcm_delay(); }

/* ---- equaliser, ReplayGain, soft start ---- only used when something is switched on; otherwise the samples go through as they are */
static struct{ int on; float pre,g[10]; int gen; } EQ; static volatile float rgain=1; static int soft; struct bq{ float b0,b1,b2,a1,a2,x[2][2]; }; static struct bq q_[10]; static int nq,eq_gen=-1,eq_rate; static float eq_g=1; static int ramp,rampn;
static void eq_make(int rate){ static const float f[10]={31.25,62.5,125,250,500,1000,2000,4000,8000,16000}; nq=0; eq_gen=EQ.gen; eq_rate=rate; eq_g=1; if(!EQ.on) return; double top=0; for(int i=0;i<10;i++){ if(EQ.g[i]>-.05f&&EQ.g[i]<.05f) continue; if(f[i]>rate*.45f) continue; double A=pow(10,EQ.g[i]/40),w=2*M_PI*f[i]/rate,al=sin(w)/(2*1.41),c=cos(w),a0=1+al/A; struct bq*b=q_+nq; float k[5]={(1+al*A)/a0,-2*c/a0,(1-al*A)/a0,-2*c/a0,(1-al/A)/a0}; memcpy(&b->b0,k,20); nq++; }
    /* as much quieter as the curve is above zero at its highest place: loud music would be cut off otherwise */
    for(double h=20;h<20000&&h<rate*.48;h*=1.12){ double w=2*M_PI*h/rate,s=0; for(int i=0;i<nq;i++){ struct bq*b=q_+i; double c1=cos(w),s1=sin(w),c2=cos(2*w),s2=sin(2*w),nr=b->b0+b->b1*c1+b->b2*c2,ni=b->b1*s1+b->b2*s2,dr=1+b->a1*c1+b->a2*c2,di=b->a1*s1+b->a2*s2; s+=10*log10((nr*nr+ni*ni)/(dr*dr+di*di)); } if(s>top) top=s; } eq_g=pow(10,(EQ.pre-top)/20); }
static void dsp(int32_t*b,int n,int rate,int player){ if(EQ.gen!=eq_gen||eq_rate!=rate) eq_make(rate); float g=player?rgain:1; if(!EQ.on&&g==1&&!ramp) return; if(EQ.on) g*=eq_g; static float t[2048]; for(int o=0;o<n;o+=2048){ int m=n-o<2048?n-o:2048; for(int c=0;c<2;c++){ int32_t*s=b+2*o+c; for(int i=0;i<m;i++) t[i]=s[2*i]*g; if(EQ.on) for(int k=0;k<nq;k++){ struct bq*q=q_+k; float b0=q->b0,b1=q->b1,b2=q->b2,a1=q->a1,a2=q->a2,z1=q->x[c][0],z2=q->x[c][1]; for(int i=0;i<m;i++){ float x=t[i],y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y; t[i]=y; } if(z1<1e-15f&&z1>-1e-15f) z1=0; if(z2<1e-15f&&z2>-1e-15f) z2=0; q->x[c][0]=z1; q->x[c][1]=z2; }
            if(ramp) for(int i=0;i<m;i++){ int k=ramp-o-i; if(k<=0) break; float w=1-(float)k/rampn; t[i]*=w*w; }
            for(int i=0;i<m;i++){ float v=t[i]; s[2*i]=v>=8388607.f?8388607:v<=-8388608.f?-8388608:(int32_t)(v<0?v-.5f:v+.5f); } } } if(ramp) ramp=ramp>n?ramp-n:0; }

/* ---- the ring ---- decoded music. Behind the reading place as much stays as the card may still hold: after a pause it begins exactly where it was */
#define RING (1<<18)
static int32_t*ring; static u64 wp,rp; struct seg{ u64 at; int track,rate,src,bits,br,lrc; double t0,len; float gain; char kind[16]; }; static struct seg sg[64]; static u32 sw,sr;
static int jump,jtrack,gen,eof,quit,paused,done,bad,ended,src,busy_src; static double jpos; enum{ S_MUSIC,S_RADIO,S_USB,S_NONE };
static struct seg cur; static u64 cur_n; static int pend; static int dry,serial; static char curp[1100];
static int back(void){ int r=cur.rate; return r>96000?65536:r>48000?32768:16384; }
static int words_put(const char*w){ static int n; if(!*w) return 0; n++; char p[40]; snprintf(p,40,"/tmp/apd.lrc.%d",n&3); FILE*f=fopen(p,"w"); if(!f) return 0; fputs(w,f); fclose(f); return n; }
/* Once full, refill several decoder blocks together. Commands and segment
 * changes can still wake the decoder immediately. All access under mu. */
static int waiting_space;
static int rgm;
static void*dec_thr(void*x){
    /* Stay below PCM output, ahead of background work. */
    int requested=0;
    static int32_t t[2*2048]; static struct item it,o; struct dec*d=0; int k=0,bads=0; double pos=0; i64 left=-1; for(;;){
    pthread_mutex_lock(&mu); for(;;){ if(quit){ pthread_mutex_unlock(&mu); dec_close(d); return 0; }
        if(jump){ jump=0; k=jtrack; pos=jpos; wp=rp=0; sw=sr=0; gen++; eof=0; bads=0; dec_close(d); d=0; o.p[0]=0; pthread_cond_broadcast(&cv); }
        if(!d&&(k<0||k>=nf)){ if(!eof){ eof=1; pthread_cond_broadcast(&cv); } pthread_cond_wait(&cv,&mu); continue; }
        if(d&&RING-back()-(i64)(wp-rp)<2048){
            waiting_space=1;
            pthread_cond_wait(&cv,&mu);
            waiting_space=0;
            continue;
        } if(!d) item(k,&it); break; }
    int target=decoder_nice((unsigned)(wp-rp),cur.rate,requested);
    pthread_mutex_unlock(&mu);
    /* Keep scheduler calls outside the PCM lock, even on failure. */
    if(target!=requested){
        setpriority(PRIO_PROCESS,0,target);
        requested=target;
    }
    if(!d){ const char*e; d=dec_open(it.p,&e); const struct decinfo*i=d?dec_info(d):0; if(d&&(i->rate>192000||i->rate<8000)){ dec_close(d); d=0; e="采样率不支持"; }
        if(!d){ say("跳过 %s：%s\n",base(it.p),e); usleep(20000); pthread_mutex_lock(&mu); bad++; pos=0; if(!jump) k=++bads>=(nf<60?nf:60)?-1:mode==M_ONE?-1:next_of(k,1); pthread_mutex_unlock(&mu); wake(); continue; }
        double a=it.a/1000.; left=it.b>it.a?(i64)((it.b-it.a)/1000.*i->rate):-1; if(a+pos>0&&dec_seek(d,(i64)((a+pos)*i->rate))){ pos=0; dec_seek(d,(i64)(a*i->rate)); } if(left>=0&&pos>0) left-=(i64)(pos*i->rate); struct seg s={0,k,i->rate,i->src,i->bits,dec_br(d),0,pos,it.b>it.a?(it.b-it.a)/1000.:i->frames?(double)i->frames/i->rate-a:0,1,""}; snprintf(s.kind,16,"%.15s",i->kind); s.lrc=words_put(dec_words(d)); float g=dec_gain(d,rgm==2?2:1); s.gain=g;
        pthread_mutex_lock(&mu); while(sw-sr>=60&&!jump&&!quit) pthread_cond_wait(&cv,&mu); if(!jump){ s.at=wp; sg[sw++&63]=s; bads=0; } pthread_mutex_unlock(&mu); pos=0; o=it; }
    int want=left>=0&&left<2048?(int)left:2048,n=want?dec_read(d,t,want,0):0; if(n>0&&left>=0) left-=n;
    pthread_mutex_lock(&mu); if(!jump&&n>0){ u32 w=wp&(RING-1),a=RING-w<(u32)n?RING-w:(u32)n; memcpy(ring+2*w,t,a*8); memcpy(ring,t+2*a,(n-a)*8); /* Output waits for the initial watermark or an empty ring. */
        u64 before=wp-rp;
        wp+=n;
        if(!before||(before<RING/8&&wp-rp>=RING/8)) pthread_cond_signal(&cv); }
    if(n<=0&&!jump){ int z=k; k=next_of(k,1); struct item q;
        /* the next piece of the same file goes on without a gap */
        if(k>=0&&k!=z&&item(k,&q)&&o.b&&q.a==o.b&&!strcmp(q.p,o.p)&&left==0&&sw-sr<60){ const struct decinfo*i=dec_info(d); struct seg s=sg[(sw-1)&63]; s.at=wp; s.track=k; s.t0=0; s.len=q.b>q.a?(q.b-q.a)/1000.:i->frames?(double)i->frames/i->rate-q.a/1000.:0; left=q.b>q.a?(i64)((q.b-q.a)/1000.*i->rate):-1; sg[sw++&63]=s; o=q; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); continue; } }
    pthread_mutex_unlock(&mu); if(n<=0){ dec_close(d); d=0; } } }

/* ---- the radio ---- frequencies in units of 10 kHz, like the driver */
static struct{ volatile int f,seek,find,sens; _Atomic int on; volatile int rssi,snr,busy,at,n,ok; int st[60]; } FM={ .f=8750,.sens=1 }; static void fm_sens(void){ static const int s[2]={10,3},r[2]={30,15}; rad_set("Radio Seek Tune SNR Threshold",s[FM.sens&1],0); rad_set("Radio Seek Tune RSSI Threshold",r[FM.sens&1],0); }
/* Is there a station at f? The places where the player itself disturbs the reception are only believed when they are strong */
static int fm_hit(int f){ long v[3]={0}; if(rad_set("Radio Tune Frequency",f,0)<0||rad_get("Radio Status",v,3)<0) return -1; FM.rssi=v[1]&255; FM.snr=v[1]>>8&255; if(getenv("APD_FAKE")){ usleep(4000); return f==8920||f==9430||f==10110; } if(f==10000&&FM.rssi<=38) return 0; return v[2]>>1&1; }
static void*fm_thr(void*x){ int have=-1,sens=-1; double t=0; for(;;){ if(!FM.on) return 0; if(sens!=FM.sens){ sens=FM.sens; fm_sens(); }
    if(FM.find){ FM.find=0; FM.busy=2; int n=0,o=FM.f; rad_set("Radio Mute",1,0); for(int f=8750;f<=10800&&FM.on&&FM.busy==2&&n<60;f+=10){ FM.at=f; int h=fm_hit(f); if(h<0) break; if(h){ FM.st[n++]=f; FM.n=n; } if(f%50==0) wake(); } FM.n=n; if(n&&FM.on) o=FM.st[0]; FM.f=o; have=-1; FM.ok++; FM.busy=0; wake(); }
    if(FM.seek){ int d=FM.seek>0?10:-10,o=FM.f,f=o; FM.seek=0; FM.busy=1; rad_set("Radio Mute",1,0); do{ f+=d; if(f>10800) f=7600; if(f<7600) f=10800; FM.f=f; int h=fm_hit(f); if(h) break; wake(); }while(f!=o&&FM.on&&!FM.seek); have=-1; FM.busy=0; }
    if(have!=FM.f){ int f=FM.f; if(rad_set("Radio Tune Frequency",f,0)<0) usleep(100000); else have=f; rad_set("Radio Mute",0,0); wake(); }
    if(now()-t>2){ long v[3]; t=now(); if(!rad_get("Radio Status",v,3)){ FM.rssi=v[1]&255; FM.snr=v[1]>>8&255; } } usleep(20000); } }
static void radio(void){ static int16_t a[2*1024]; static int32_t b[2*1024]; int r=rad_open(48000); if(r<0){ say("收音机：%s\n",strerror(-r)); pthread_mutex_lock(&mu); if(src==S_RADIO) wait_ms(1000); pthread_mutex_unlock(&mu); return; } if((r=snk_open(48000,2048,0))<0){ rad_close(); usleep(200000); return; } /* Only a live radio needs a tuner. Do not inherit the output thread's SCHED_RR. */
    pthread_t tuner;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr,32*1024);
    pthread_attr_setinheritsched(&attr,PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr,SCHED_OTHER);
    FM.on=1;
    int err=pthread_create(&tuner,&attr,fm_thr,0);
    pthread_attr_destroy(&attr);
    if(err){
        FM.on=0;
        say("FM: %s\n",strerror(err));
        snk_close(1);
        rad_close();
        usleep(200000);
        return;
    }
    memset(b,0,sizeof b); for(int i=0;i<4;i++) snk_write(b,1024);
    while(src==S_RADIO&&!quit&&snk_bt==to_bt){ int n=rad_read(a,1024); if(n<=0){ usleep(20000); break; } for(int i=0;i<2*n;i++) b[i]=a[i]*256; dsp(b,n,48000,0); if(snk_write(b,n)<0) break; }
    FM.on=0;
    if(!snk_bt) fade(0,40);
    pthread_join(tuner,0);
    snk_close(1);
    rad_close();
}

/* ---- sound card of a computer ---- the driver gives 32 bit words */
static volatile int us_rate,us_bits; static void usb(void){ int f=open("/dev/uac_sa",O_RDWR|O_CLOEXEC); if(f<0){ pthread_mutex_lock(&mu); if(src==S_USB) wait_ms(300); pthread_mutex_unlock(&mu); return; } while(src==S_USB&&!quit){ int st=0; if(ioctl(f,0,&st)<0||st<0) break; if(!st){ usleep(10000); continue; } int in[3]={0,0,0}; if(ioctl(f,1,in)) break; int rate=in[1],fm=in[0]; if(rate<8000||rate>768000){ usleep(100000); continue; } say("USB：%d Hz，%d 位，格式 %d\n",rate,in[2],fm); us_rate=rate; us_bits=fm==2?1:in[2]; wake(); static int32_t b[2*4096]; int by=(rate/100)*8; if(by>(int)sizeof b) by=sizeof b; int dop=0,ok=snk_open(rate,rate>96000?2048:rate>48000?1024:512,1)>=0; if(!ok) say("USB：%d Hz 打不开声卡\n",rate);
        while(src==S_USB&&!quit&&snk_bt==to_bt){ int n=read(f,b,by); if(n<0) break; if(!n){ usleep(1000); continue; } n/=8; if(rate==176400&&n>8){ int hit=0; for(int i=0;i<8;i++){ u32 m=(u32)b[2*i]>>24; hit+=m==5||m==0xfa; } if((hit==8)!=dop){ dop=hit==8; us_bits=dop?1:in[2]; dop_pcm(0,0); wake(); } if(dop) dop_pcm(b,n); } if(!ok){ continue; } for(int i=0;i<2*n;i++) b[i]>>=8; if(snk_write(b,n)<0) break; }
        us_rate=0; dop_pcm(0,0); snk_close(0); wake(); } snk_close(0); close(f); us_rate=0; if(src==S_USB) usleep(100000); }

/* ---- the thread that feeds the output ---- */
static void rewind_(int d){ if((u64)d>cur_n) d=(int)cur_n; if(d>back()) d=back(); if((u64)d>rp) d=(int)rp; rp-=d; cur_n-=d; }
/* what has been handed over but not been heard goes back; the output is empty afterwards */
static void take_back(int ms){ if(!is_up) return; if(!snk_bt) fade(0,ms); int d=snk_bt?0:pcm_delay(); if(!snk_bt) pcm_reset(); else { close(bt); bt=-1; is_up=0; } pthread_mutex_lock(&mu); rewind_(d); pthread_mutex_unlock(&mu); }
static void*out_thr(void*x){ static int32_t t[2*4096]; int g=-1,first=1,hold=0,quiet=0; pcm_priority(); for(;;){ struct seg s; int news=0,n=0; u64 left=0;
    if(src!=S_MUSIC&&!quit){ if(is_up){ take_back(40); snk_close(0); } quiet=1; busy_src=src; wake(); if(src==S_RADIO) radio(); else if(src==S_USB) usb(); else { pthread_mutex_lock(&mu); while(src==S_NONE&&!quit) pthread_cond_wait(&cv,&mu); pthread_mutex_unlock(&mu); } continue; } busy_src=0;
    if(is_up&&snk_bt!=to_bt){ if(!paused&&!hold) take_back(40); snk_close(0); quiet=1; }
    pthread_mutex_lock(&mu); if(quit){ pthread_mutex_unlock(&mu); if(is_up){ if(!snk_bt&&!hold) fade(0,80); snk_close(0); } return 0; }
    if(gen!=g){ g=gen; int play=is_up&&!hold&&!snk_bt; pthread_mutex_unlock(&mu); if(play) fade(0,soft?160:32); if(is_up&&!snk_bt) pcm_reset(); quiet=1; hold=0; pthread_mutex_lock(&mu); cur_n=0; first=1; pthread_mutex_unlock(&mu); continue; }
    if(paused&&!hold){ hold=1; pthread_mutex_unlock(&mu); take_back(soft?200:48); quiet=1; wake(); continue; }
    if(paused||jump){ if(is_up){ if(wait_ms(3000)==ETIMEDOUT&&paused&&!jump&&gen==g&&src==S_MUSIC){ pthread_mutex_unlock(&mu); snk_close(0); continue; } } else pthread_cond_wait(&cv,&mu); pthread_mutex_unlock(&mu); continue; }
    if(hold){ hold=0; first=cur.rate==0; } left=wp-rp; if(first&&!eof&&left<(u64)(RING/8)){ pthread_cond_wait(&cv,&mu); pthread_mutex_unlock(&mu); continue; }
    if(!left){ if(!eof){ pthread_cond_wait(&cv,&mu); pthread_mutex_unlock(&mu); continue; } if(done!=g+1){ pthread_mutex_unlock(&mu); if(is_up&&!snk_bt) pcm_flush(); pthread_mutex_lock(&mu); if(gen==g){ done=g+1; if(cur.rate) ended++; cur.rate=0; } wake(); } if(is_up){ if(wait_ms(3000)==ETIMEDOUT&&gen==g){ pthread_mutex_unlock(&mu); snk_close(0); quiet=1; continue; } } else pthread_cond_wait(&cv,&mu); pthread_mutex_unlock(&mu); continue; }
    if(sr!=sw&&sg[sr&63].at==rp){ s=sg[sr++&63]; news=1; pthread_cond_broadcast(&cv); } else s=cur;
    int lim=to_bt?bt_block(s.rate):2048; n=left>(u64)lim?lim:(int)left; if(sr!=sw&&sg[sr&63].at-rp<(u64)n) n=(int)(sg[sr&63].at-rp); pthread_mutex_unlock(&mu);
    if(news){ first=0; if(is_up&&snk_rate!=s.rate){ if(!snk_bt) pcm_flush(); } pthread_mutex_lock(&mu); cur=s; cur_n=0; pend=0; serial++; struct item it; item(s.track,&it); strcpy(curp,it.p); pthread_mutex_unlock(&mu); float r=1; if(rgm&&s.gain!=0) r=powf(10,s.gain/20); rgain=r; wake(); }
    if(!is_up||snk_rate!=s.rate){ int r=snk_open(s.rate,0,!soft); if(r<0){ static double lt; if(now()-lt>5){ lt=now(); say("打不开输出（%s）：%s\n",to_bt?"蓝牙":"声卡",strerror(-r)); } pthread_mutex_lock(&mu); wait_ms(300); pthread_mutex_unlock(&mu); continue; } quiet=0; if(soft&&!news) ramp=rampn=s.rate/3; } else if(quiet){ quiet=0; if(!snk_bt) vol(vl,vr); ramp=rampn=soft?s.rate/3:s.rate/50; }
    pthread_mutex_lock(&mu); if(gen!=g||jump||rp+n>wp){ pthread_mutex_unlock(&mu); continue; } u32 o=rp&(RING-1),a=RING-o<(u32)n?RING-o:(u32)n; memcpy(t,ring+2*o,a*8); memcpy(t+2*a,ring,(n-a)*8); rp+=n; cur_n+=n;
    if(waiting_space&&RING-back()-(i64)(wp-rp)>=refill_frames(cur.rate))
        pthread_cond_signal(&cv);
    pthread_mutex_unlock(&mu);
    dsp(t,n,s.rate,1); int r=snk_write(t,n); if(r<0){ say("输出出错：%s\n",strerror(-r)); int b=snk_bt; snk_close(1); if(b){ pthread_mutex_lock(&mu); if(to_bt) wait_ms(300); pthread_mutex_unlock(&mu); } else usleep(200000); } else if(r==1) dry++; } }

/* ---- commands ---- */
static double where(void){ if(pend) return jpos; double p=cur.rate?cur.t0+((double)cur_n-(paused?0:snk_delay()))/cur.rate:0; return p<0?0:p; }
static void go(int k,double p){ if(k<0||k>=nf) return; jump=1; jtrack=k; jpos=p<0?0:p; if(!pend&&cur.track!=k) cur.len=0; pend=1; { static struct item it; item(k,&it); strcpy(curp,it.p); } pthread_cond_broadcast(&cv); }
static void stop_all(void){ jump=1; jtrack=-1; jpos=0; paused=0; pend=0; cur.rate=0; pthread_cond_broadcast(&cv); }
static int sock=-1; static void command(char*b){ int x=0,y=0,z=0; double t=0; char w[300],*nl=strchr(b,'\n'); if(nl) *nl=0; int tr=pend?jtrack:cur.track;
    if(sscanf(b,"list %299s %d %lf %d",w,&x,&t,&y)>=2){ if(load_list(w)){ stop_all(); return; } if(x<0||x>=nf) x=0; shuffle(x); paused=y; serial++; memset(&cur,0,sizeof cur); cur.track=-1; go(x,t); }
    else if(sscanf(b,"go %d %lf",&x,&t)>=1){ paused=0; go(x,t); } else if(!strncmp(b,"pause",5)) paused=1; else if(!strncmp(b,"resume",6)){ paused=0; if(eof&&done==gen+1&&nf) go(tr,0); } else if(!strncmp(b,"toggle",6)){ paused=!paused; if(!paused&&eof&&done==gen+1&&nf) go(tr,0); } else if(!strncmp(b,"next",4)){ if(nf){ paused=0; go(next_of(tr,0),0); } } else if(!strncmp(b,"prev",4)){ if(nf){ paused=0; go(prev_of(tr),0); } }
    else if(sscanf(b,"seek %lf",&t)==1){ if(cur.rate||nf) go(tr,t); } else if(sscanf(b,"mode %d",&x)==1){ if(x==M_SHUF&&mode!=x&&nf) shuffle(tr); mode=x&3; } else if(sscanf(b,"vol %d %d %d",&x,&y,&z)==3){ vl=x&255; vr=y&255; int p=z>0&&z<5?z:port_; if(p!=port_){ port_=p; if(up_) ctl_set(PORT,p); } if(up_&&!paused) vol(vl,vr); }
    else if(sscanf(b,"filter %d",&x)==1){ filt=x&7; if(up_) ctl_set(FILTER,filt); } else if(!strncmp(b,"out bt",6)) to_bt=1; else if(!strncmp(b,"out card",8)) to_bt=0; else if(sscanf(b,"soft %d",&x)==1) soft=x!=0; else if(sscanf(b,"rg %d",&x)==1){ rgm=x; rgain=x&&cur.gain!=0?powf(10,cur.gain/20):1; }
    else if(!strncmp(b,"eq ",3)){ char*q=b+3; EQ.on=strtol(q,&q,10); EQ.pre=strtof(q,&q); for(int i=0;i<10;i++) EQ.g[i]=strtof(q,&q); __sync_synchronize(); EQ.gen++; }
    else if(sscanf(b,"radio %d",&x)==1){ x/=10; if(x>=7600&&x<=10800) FM.f=x; FM.busy=0; paused=1; src=S_RADIO; } else if(!strncmp(b,"radio off",9)){ if(src==S_RADIO) src=S_MUSIC; } else if(sscanf(b,"rseek %d",&x)==1) FM.seek=x; else if(!strncmp(b,"rfind",5)){ if(FM.busy==2) FM.busy=0; else FM.find=1; } else if(sscanf(b,"rsens %d",&x)==1) FM.sens=x&1;
    else if(!strncmp(b,"usb 1",5)){ paused=1; src=S_USB; } else if(!strncmp(b,"usb 0",5)){ if(src==S_USB) src=S_MUSIC; } else if(!strncmp(b,"card 0",6)){ paused=1; src=S_NONE; } else if(!strncmp(b,"card 1",6)){ if(src==S_NONE) src=S_MUSIC; }
    else if(!strncmp(b,"stop",4)){ stop_all(); drop_list(); curp[0]=0; } else if(!strncmp(b,"quit",4)) quit=1; pthread_cond_broadcast(&cv); }
static void state(void){
    /* go() publishes the target path before out_thr switches segments.
       Keep lyrics for a seek, but never attach them to another track. */
    int lrc=pend&&jtrack!=cur.track?0:cur.lrc;
    static char l[2400]; static double lp,lt; static int ls=-1; double p=where(),n=now(); int st=nf&&!(eof&&done==gen+1)?paused?2:1:0; if(!nf) st=0; char b[2400]; int k=snprintf(b,sizeof b,"%d %d %d %d %d %d %d %d\n%d %d %d %d %d %d %d\n%s\n%s\n",st,pend?jtrack:cur.track,nf,ended,bad,serial,src,to_bt,cur.rate,cur.src,cur.bits,cur.br,lrc,(int)(cur.len*1000),dry,*cur.kind?cur.kind:"-",curp); k+=snprintf(b+k,sizeof b-k,"%d %d %d %d %d %d",FM.f*10,FM.rssi,FM.snr,FM.busy,FM.at*10,FM.ok); int m=FM.n; k+=snprintf(b+k,sizeof b-k," %d",m); for(int i=0;i<m;i++) k+=snprintf(b+k,sizeof b-k," %d",FM.st[i]*10); snprintf(b+k,sizeof b-k,"\n%d %d\n",us_rate,us_bits);
    double e=lp+(ls==1&&st==1?n-lt:0)-p; if(!strcmp(b,l)&&e<.12&&e>-.12&&st==ls) return; strcpy(l,b); lp=p; lt=n; ls=st; FILE*f=fopen("/tmp/apd.st.new","w"); if(!f) return; fprintf(f,"%d %u\n%s",(int)(p*1000),(u32)(i64)(n*1000),b); fclose(f); rename("/tmp/apd.st.new","/tmp/apd.st"); }
static volatile sig_atomic_t sig_; static void on_sig(int s){ sig_=s; }
static int service(void){ serve=1; { int o=open("/proc/self/oom_score_adj",O_WRONLY); if(o>=0){ write(o,"-500",4); close(o); } } if(!lg) lg=fopen("/tmp/apd.log","a"); struct sigaction sa; memset(&sa,0,sizeof sa); sa.sa_handler=on_sig; sigaction(SIGINT,&sa,0); sigaction(SIGTERM,&sa,0); signal(SIGPIPE,SIG_IGN); signal(SIGHUP,SIG_IGN); struct sockaddr_un a={AF_UNIX,"/tmp/apd.sock"}; unlink(a.sun_path); sock=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0); if(sock<0||bind(sock,(void*)&a,sizeof a)<0) return 1; if(pipe2(wk,O_CLOEXEC|O_NONBLOCK)) return 1;
    pthread_condattr_t c; pthread_condattr_init(&c); pthread_condattr_setclock(&c,CLOCK_MONOTONIC); pthread_cond_init(&cv,&c); int e=ctl_open(); say("apd " VERSION "%s\n",e?"：没有声卡":""); ring=mmap(0,RING*8,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); if(ring==MAP_FAILED) return 1; eof=1; done=gen+1; pthread_t p,q; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at,192*1024); pthread_create(&p,&at,dec_thr,0); pthread_create(&q,&at,out_thr,0); pthread_attr_destroy(&at);
    for(;;){ struct pollfd f[2]={{sock,POLLIN,0},{wk[0],POLLIN,0}}; pthread_mutex_lock(&mu); state(); int ms=FM.busy?150:nf&&!paused&&!eof?1000:nf&&!paused&&done!=gen+1?300:10000; pthread_mutex_unlock(&mu); poll(f,2,ms); static char b[2048]; if(f[1].revents){ while(read(wk[0],b,64)>0); } int n; while((n=recv(sock,b,sizeof b-1,MSG_DONTWAIT))>0){ b[n]=0; pthread_mutex_lock(&mu); command(b); pthread_mutex_unlock(&mu); } if(sig_||quit){ pthread_mutex_lock(&mu); quit=1; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); break; } }
    pthread_join(q,0); say("结束，CPU %.1f 秒，断流 %d\n",cpu(),dry); unlink("/tmp/apd.sock"); unlink("/tmp/apd.st"); return 0; }
/* ---- from a terminal ---- */
static int check(int c,char**v){ int bd=0; static int32_t t[2*4096]; for(int k=0;k<c;k++){ const char*e; struct dec*d=dec_open(v[k],&e); if(!d){ say("✗ %s：%s\n",base(v[k]),e); bd++; continue; } struct decinfo i=*dec_info(d); double u=cpu(); i64 n=0; int g; while((g=dec_read(d,t,4096,1))>0) n+=g; u=cpu()-u; int ok=dec_ok(d); double len=(double)n/i.rate; i64 df=i.frames?n-i.frames:0; int less=i.frames&&i.exact&&(df<-(i64)i.rate/5||df>(i64)i.rate/5); if(ok==0||less||!n) bd++; say("%s %s\n   %s %d Hz / %d bit，%d:%02d，%s，播放时约占 CPU %.0f%%\n",ok==0||less||!n?"✗":"✓",base(v[k]),i.kind,i.src,i.bits,(int)len/60,(int)len%60,ok==1?"与原始录音逐位一致":ok==0?"校验和不符":less?"长度不符":"解码完整",len>0?u/len*100:0); dec_close(d); } return bd?1:0; }
int main(int c,char**v){ if(c==3&&!strcmp(v[1],"-m")) return scan_main(v[2]); if(c>1&&!strcmp(v[1],"-S")) return service(); if(c>2&&!strcmp(v[1],"-c")) return check(c-2,v+2); if(c==2&&!strcmp(v[1],"-i")){ if(ctl_open()) return 1; ctl_list(stdout); return 0; }
    if(c==3&&!strcmp(v[1],"-s")){ struct sockaddr_un a={AF_UNIX,"/tmp/apd.sock"}; int f=socket(AF_UNIX,SOCK_DGRAM,0); return sendto(f,v[2],strlen(v[2]),0,(void*)&a,sizeof a)<0; }
    puts("apd " VERSION "\n  -S          后台服务\n  -s 命令     发送命令\n  -m 文件夹   建立曲库\n  -c 文件…    检查解码\n  -i          声卡信息"); return 2; }
