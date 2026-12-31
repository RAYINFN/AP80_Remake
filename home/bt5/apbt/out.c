/* From the clock of the phone to the clock of the sound chip: a ring, and a resampler that follows the level of the ring. While both clocks agree the samples go through unchanged. */
#include "ap.h"
#include "card.h"
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>
#define L_VOL "Left Playback Volume"
#define R_VOL "Right Playback Volume"
#define PORT "Output Port Switch"
#define LOUDEST 24
static const u8 vtab[101]={255,200,190,180,170,166,162,158,154,150,148,146,144,142,140,138,136,134,132,130,128,126,124,122,120,118,116,114,112,110,108,106,104,102,100,98,96,94,92,90,88,86,84,82,80,79,78,77,76,75,74,73,72,71,70,69,68,67,66,65,64,63,62,61,60,59,58,57,56,55,54,53,52,51,50,49,48,47,46,45,44,43,42,41,40,39,38,37,36,35,34,33,32,31,30,29,28,27,26,25,24};
static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;
struct controls { int left,right,port,filter; };
static struct controls requested={.filter=-1};
static int old[2]={-1,-1},ok_; static void vol(int l,int r){ ctl_set(L_VOL,l>255?255:l); ctl_set(R_VOL,r>255?255:r); }
/* the chip's register: 0 is the loudest. The present volume stays, but never louder than the player's low gain */
int out_init(int v,int port){ int vl,vr; if(ctl_open()||(old[0]=ctl_get(L_VOL))<0||(old[1]=ctl_get(R_VOL))<0) return -1; if(v>=0) vl=vr=vtab[v>100?100:v]; else { vl=old[0]; vr=old[1]; if(!vl&&!vr) vl=vr=vtab[40]; int d=LOUDEST-(vl<vr?vl:vr); if(d>0){ vl+=d; vr+=d; } } vol(255,255); if(ctl_get(L_VOL)!=255||ctl_get(R_VOL)!=255) return -1; requested=(struct controls){vl,vr,port,-1}; ok_=1; return 0; }
/* under the player's control: it says which register values and which socket it uses itself; the chip is not touched before there is something to play */
static int svc;
int out_service(void){
    svc=1;
    requested=(struct controls){vtab[20],vtab[20],2,-1};
    return ctl_open();
}
void out_set(int l,int r,int port){
    pthread_mutex_lock(&mu);
    requested.left=l&255;
    requested.right=r&255;
    if(port>0&&port<5) requested.port=port;
    pthread_mutex_unlock(&mu);
}
void out_vol(int delta){
    pthread_mutex_lock(&mu);
    int l=requested.left+delta,r=requested.right+delta;
    if(l>=LOUDEST&&r>=LOUDEST&&l<=255&&r<=255){
        requested.left=l;
        requested.right=r;
    }
    pthread_mutex_unlock(&mu);
}
void out_filter(int value){
    if(value<0||value>=8) return;
    pthread_mutex_lock(&mu);
    requested.filter=value;
    pthread_mutex_unlock(&mu);
}

/* Only the PCM owner writes the DAC. Selecting a port powers up the chip
 * with defaults. Restore its settings while muted, before the first sample. */
static int apply_controls(struct controls *last,struct controls next){
    int power=last->port!=next.port;
    if(power){
        if(last->port) vol(255,255);
        int err=ctl_set(PORT,next.port);
        if(err<0) return err;
        usleep(20000);
        vol(255,255);
    }
    if(next.filter>=0&&(power||last->filter!=next.filter)){
        int err=ctl_set("Digital Filter",next.filter);
        if(err<0) say("数字滤波器 %d: %s\n",next.filter,strerror(-err));
    }
    if(power||last->left!=next.left||last->right!=next.right)
        vol(next.left,next.right);
    *last=next;
    return 0;
}

#define RING (1<<16)
static int32_t ring[RING][2]; static u64 wp,rp; static pthread_cond_t cv=PTHREAD_COND_INITIALIZER; static int want,gen,quit,up,lost,dry; static double level,ratio=1; static int have;
/* windowed sinc, 128 positions with a line between two of them; 32 taps, at 88.2 kHz and more 16 are as good, because everything that can be heard lies far below the edge.
 * The clocks differ by some ten thousandths, so the position hardly moves from one sample to the next: the coefficients walk along with it, one addition each, and are taken
 * from the table again when the next position is reached. With this ratio 1 the samples go through as they are */
#define PH 128
#define TM 32
static int TP=32; static float K[PH+1][TM],cf[TM],cd[TM]; static int cp=-1; static float cw; static double bes(double x){ double s=1,t=1; for(int i=1;i<30;i++){ t*=x*x/4/(i*i); s+=t; } return s; }
static void kinit(int rate){ int n=rate>=88200?16:32; if(K[0][n/2-1]==1&&TP==n) return; TP=n; cp=-1; memset(K,0,sizeof K); for(int p=0;p<=PH;p++){ double sum=0,h[TM]; for(int i=0;i<n;i++){ double x=i-(n/2-1)-p/(double)PH,w=x/(n/2); h[i]=(fabs(x)<1e-9?1:sin(M_PI*x)/(M_PI*x))*(fabs(w)<1?bes(9*sqrt(1-w*w))/bes(9):0); sum+=h[i]; } for(int i=0;i<n;i++) K[p][i]=h[i]/sum; } }
static double frac; static float hist[TM+4096][2]; static int hn;
static inline int32_t cl24(float v){ return v>=8388607.f?8388607:v<=-8388608.f?-8388608:f2i(v); }
static int unity_block(int n){
    return ratio==1 && frac==0 && hn==TP-1 && n>=TP;
}
/* takes what it needs of n pairs, gives m pairs */
static int resample(int32_t(*o)[2],int max,int*used,const int32_t(*in)[2],int n){ const int T=TP; int c=n; if(c>4096+TM-hn) c=4096+TM-hn; /* At unity speed keep exactly the same FIR history and group delay.
     * Only the two edges need float conversion for a later clock correction. */
    if(unity_block(c)&&c<=max){
        int delay=T/2;
        for(int i=0;i<delay;i++){
            o[i][0]=f2i(hist[hn-delay+i][0]);
            o[i][1]=f2i(hist[hn-delay+i][1]);
        }
        memcpy(o+delay,in,(c-delay)*sizeof *in);
        for(int i=0;i<hn;i++){
            hist[i][0]=in[c-hn+i][0];
            hist[i][1]=in[c-hn+i][1];
        }
        *used=c;
        cp=-1;
        return c;
    }
    for(int i=0;i<c;i++){ hist[hn+i][0]=in[i][0]; hist[hn+i][1]=in[i][1]; } hn+=c; *used=c; int m=0,b=0; const double st=ratio; const float dw=(float)((st-1)*PH);
    while(m<max&&b+T<=hn){ if(frac==0&&st==1){ o[m][0]=f2i(hist[b+T/2-1][0]); o[m++][1]=f2i(hist[b+T/2-1][1]); b++; cp=-1; continue; }
        double q=frac*PH; int p=(int)q; float w=(float)(q-p); if(p!=cp||cw!=dw){ cp=p; const float*k0=K[p],*k1=K[p+1]; for(int i=0;i<T;i++){ float d=k1[i]-k0[i]; cf[i]=k0[i]+w*d; cd[i]=d*dw; } cw=dw; }
        const float*restrict x=hist[b]; float*restrict f=cf; const float*restrict g=cd; float l0=0,l1=0,r0=0,r1=0; for(int i=0;i<T;i+=4,x+=8){ float a=f[i],e=f[i+1],u=f[i+2],v=f[i+3]; l0+=a*x[0]; r0+=a*x[1]; l1+=e*x[2]; r1+=e*x[3]; l0+=u*x[4]; r0+=u*x[5]; l1+=v*x[6]; r1+=v*x[7]; f[i]=a+g[i]; f[i+1]=e+g[i+1]; f[i+2]=u+g[i+2]; f[i+3]=v+g[i+3]; }
        o[m][0]=cl24(l0+l1); o[m++][1]=cl24(r0+r1); frac+=st; while(frac>=1){ frac-=1; b++; } if(frac<0) frac=0; }
    if(b>hn) b=hn; memmove(hist,hist+b,(hn-b)*8); hn-=b; return m; }
/* Caller holds mu. Keep FIR work and all device I/O outside the lock.
 * At unity speed the bounded copy can go straight to the output buffer.
 * Never retain a pointer into the ring after unlocking. */
static int read_block(int32_t in[][2],int32_t out[][2],int n,int running){
    int off=rp&(RING-1), first=RING-off;
    if(running && first>=n && unity_block(n)){
        int used;
        return resample(out,n,&used,ring+off,n);
    }
    if(first>n) first=n;
    memcpy(in,ring+off,first*sizeof *in);
    if(n>first) memcpy(in+first,ring,(n-first)*sizeof *in);
    return 0;
}

static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
static volatile int rel; void out_free(void){ rel=1; pthread_mutex_lock(&mu); pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); }      /* the phone has gone: the card is free at once, the player may want it */
static void*out_thr(void*x){ static int32_t in[1024][2],o[1100][2]; struct sched_param sp={.sched_priority=20}; pthread_setschedparam(pthread_self(),SCHED_RR,&sp); struct controls active={0}; int g=-1,rate=0,run=0; double avg=0,tn=0,acc=0,idle=0,integ=0,tgt=.2; int na=0,seenl=0; for(;;){
    pthread_mutex_lock(&mu); if(quit){ pthread_mutex_unlock(&mu); break; }
    if(g!=gen){ g=gen; rate=want; pthread_mutex_unlock(&mu); if(up){ vol(active.left+40,active.right+40); if(rate&&pset.rate!=rate){ vol(255,255); pcm_close(); up=0; } else { pcm_reset(); vol(active.left,active.right); } } run=0; hn=0; frac=0; ratio=1; integ=0; avg=0; idle=now(); continue; }
    int lv=(int)(wp-rp),need=rate/5; if(!rate||lv<(run?1:need)){ if(run&&!pcm_delay()){ run=0; dry++; idle=now(); } struct timespec ts; clock_gettime(CLOCK_REALTIME,&ts); ts.tv_nsec+=run?5000000:100000000; if(ts.tv_nsec>=1000000000){ ts.tv_sec++; ts.tv_nsec-=1000000000; } if(!run&&!up) pthread_cond_wait(&cv,&mu); else pthread_cond_timedwait(&cv,&mu,&ts); pthread_mutex_unlock(&mu); if(!run&&up&&(rel||now()-idle>5)){ vol(255,255); pcm_close(); up=0; } continue; }
    int n=lv<1024?lv:1024;
    u64 start=rp;
    int m=read_block(in,o,n,run&&up);
    struct controls next=requested;
    pthread_mutex_unlock(&mu);
    int err=0;
    if(!up){
        err=pcm_open(rate,rate>48000?2048:1024);
        active.port=0;
    }
    if(err>=0){
        err=apply_controls(&active,next);
        if(err<0) pcm_close();
    }
    if(err<0){
        static double ts_;
        if(now()-ts_>5){
            ts_=now();
            say("无法打开声卡：%s\n",err==-EBUSY?"被原播放器占用，请先暂停播放":strerror(-err));
        }
        up=run=0;
        pthread_mutex_lock(&mu);
        if(gen==g) rp=wp;
        pthread_mutex_unlock(&mu);
        usleep(200000);
        continue;
    }
    if(!up){
        up=1;
        say("声卡 %d Hz，24 bit，缓冲 %d 毫秒\n",rate,pset.buf*1000/rate);
    }
    if(!run){ run=1; pcm_reset(); kinit(rate); cp=-1; hn=0; frac=0; tn=now(); acc=na=seenl=0; avg=integ=0; ratio=1; }
    int us=m;
    if(!m) m=resample(o,1100,&us,in,n);
    pthread_mutex_lock(&mu);
    if(gen==g&&rp==start) rp+=us;
    pthread_mutex_unlock(&mu);
    if(m>0){ int r=pcm_write(o[0],m); if(r<0){ say("写声卡出错：%s\n",strerror(-r)); pcm_close(); up=0; run=0; continue; } if(r) dry++; }
    /* the level: half a second is one value, the speed follows it slowly, 0.05 % at most (nobody hears that) */
    pthread_mutex_lock(&mu); int l2=(int)(wp-rp); pthread_mutex_unlock(&mu); acc+=l2+pcm_delay(); na++; double t=now(); if(t-tn>.5){ double a=acc/na/rate; acc=na=0; tn=t; if(avg==0) avg=a; else avg+=(a-avg)*.15; level=avg; if(seenl<4){ if(++seenl==4) tgt=avg<.15?.15:avg>.3?.3:avg; continue; } double e=avg-tgt; if(fabs(e)<.012&&integ==0) ratio=1; else { integ+=e*.00004; if(integ>.0004) integ=.0004; if(integ<-.0004) integ=-.0004; double r=e*.002+integ; if(r>.0005) r=.0005; if(r<-.0005) r=-.0005; ratio=1+r; } } }
    pcm_close(); return 0; }
static pthread_t th;
void out_start(int rate){ if(!have){ have=1; pthread_create(&th,0,out_thr,0); } pthread_mutex_lock(&mu); rel=0; if(want!=rate||rp!=wp){ want=rate; gen++; rp=wp; } pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); }
void out_stop(void){ pthread_mutex_lock(&mu); want=0; rp=wp; gen++; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); }
/* Return buffered milliseconds under the same lock used for enqueue. */
int out_put(const int32_t*s,int n){
    pthread_mutex_lock(&mu);
    int cap=want*6/10;
    if(cap>RING-n) cap=RING-n;
    int before=(int)(wp-rp);
    if(before+n>cap){
        int drop=before-want/5;
        if(drop>0) rp+=drop;
        lost++;
    }
    int off=wp&(RING-1), first=RING-off;
    if(first>n) first=n;
    memcpy(ring+off,s,first*sizeof *ring);
    memcpy(ring,s+2*first,(n-first)*sizeof *ring);
    wp+=n;
    int frames=(int)(wp-rp);
    if(!before||(before<want/5&&frames>=want/5)) pthread_cond_signal(&cv);
    int ms=want?frames*1000/want:0;
    pthread_mutex_unlock(&mu);
    return ms;
}
void out_stat(char*b,int z){ snprintf(b,z,"缓冲 %.0f 毫秒  校速 %+.0f ppm  断流 %d  溢出 %d",level*1000,(ratio-1)*1e6,dry,lost); }
void out_down(void){ if(have){ pthread_mutex_lock(&mu); quit=1; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu); pthread_join(th,0); have=0; } if(svc){ if(pcm_ready()){ vol(255,255); pcm_close(); } } else if(ok_){ ok_=0; vol(255,255); pcm_close(); ctl_set(PORT,5); vol(old[0],old[1]); } }
