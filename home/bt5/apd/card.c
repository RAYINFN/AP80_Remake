/* The sound card of the AP80 (ES9218) by the kernel's own interface, without a library */
#include "ap80play.h"
#include "card.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>
#define MASK(p,n) (&(p)->masks[(n)-SNDRV_PCM_HW_PARAM_FIRST_MASK])
#define IVAL(p,n) (&(p)->intervals[(n)-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL])
void rad_close(void); static int ctl=-1,pcm=-1; struct pcmset pset;
/* APD_FAKE=1: tests on a machine without a sound card; time passes as if there were one */
static int fake_=-1; static double f_t; static int f_n; static int fake(void){ if(fake_<0) fake_=getenv("APD_FAKE")!=0; return fake_; } static double fnow(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; } static int fleft(void){ double d=f_n-(fnow()-f_t)*pset.rate; return d>0?(int)d:0; }

/* ---- controls ---- */
int ctl_open(void){ if(fake()) return 0; if(ctl<0) ctl=open("/dev/snd/controlC0",O_RDWR|O_CLOEXEC); return ctl<0?-errno:0; }
static int elem(const char*n,int rq,int*v){ struct snd_ctl_elem_value e; memset(&e,0,sizeof e); e.id.iface=SNDRV_CTL_ELEM_IFACE_MIXER; strncpy((char*)e.id.name,n,sizeof e.id.name-1); e.value.integer.value[0]=*v; if(ctl<0||ioctl(ctl,rq,&e)<0) return ctl<0?-ENODEV:-errno; *v=e.value.integer.value[0]; return 0; }
int ctl_get(const char*n){ if(fake()) return 0; int v=0,r=elem(n,SNDRV_CTL_IOCTL_ELEM_READ,&v); return r<0?r:v; }
int ctl_set(const char*n,int v){ if(fake()) return 0; int r=elem(n,SNDRV_CTL_IOCTL_ELEM_WRITE,&v); return r<0?r:0; }
int ctl_max(const char*n){ struct snd_ctl_elem_info i; memset(&i,0,sizeof i); i.id.iface=SNDRV_CTL_ELEM_IFACE_MIXER; strncpy((char*)i.id.name,n,sizeof i.id.name-1); return ctl<0||ioctl(ctl,SNDRV_CTL_IOCTL_ELEM_INFO,&i)<0?-1:(int)i.value.integer.max; }
void ctl_list(FILE*o){ struct snd_ctl_elem_id id[80]; struct snd_ctl_elem_list l; struct snd_ctl_card_info c; memset(&c,0,sizeof c); if(ctl<0||ioctl(ctl,SNDRV_CTL_IOCTL_CARD_INFO,&c)<0) return; fprintf(o,"声卡 %s（%s）\n",c.name,c.driver); memset(&l,0,sizeof l); l.space=80; l.pids=id; if(ioctl(ctl,SNDRV_CTL_IOCTL_ELEM_LIST,&l)<0) return; for(u32 i=0;i<l.used;i++) fprintf(o,"  %-24s %d / %d\n",id[i].name,ctl_get((char*)id[i].name),ctl_max((char*)id[i].name)); }

/* ---- sound ---- */
static void any(struct snd_pcm_hw_params*p){ memset(p,0,sizeof*p); for(int i=0;i<=SNDRV_PCM_HW_PARAM_LAST_MASK-SNDRV_PCM_HW_PARAM_FIRST_MASK;i++) memset(p->masks+i,0xff,sizeof p->masks[i]); for(int i=0;i<=SNDRV_PCM_HW_PARAM_LAST_INTERVAL-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL;i++) p->intervals[i].max=~0u; p->rmask=~0u; p->info=~0u; }
static void one(struct snd_mask*m,int b){ memset(m,0,sizeof*m); m->bits[b>>5]=1u<<(b&31); }
static void fix(struct snd_interval*i,u32 v){ memset(i,0,sizeof*i); i->min=i->max=v; i->integer=1; }
static void base(struct snd_pcm_hw_params*p,int rate){ any(p); one(MASK(p,SNDRV_PCM_HW_PARAM_ACCESS),SNDRV_PCM_ACCESS_RW_INTERLEAVED); one(MASK(p,SNDRV_PCM_HW_PARAM_FORMAT),SNDRV_PCM_FORMAT_S24_LE); one(MASK(p,SNDRV_PCM_HW_PARAM_SUBFORMAT),SNDRV_PCM_SUBFORMAT_STD); fix(IVAL(p,SNDRV_PCM_HW_PARAM_CHANNELS),2); if(rate) fix(IVAL(p,SNDRV_PCM_HW_PARAM_RATE),rate); }
/* the player keeps the card for a while after a pause: wait for it, 6 s at most */
int pcm_open(int rate,int want){ pcm_close(); if(fake()){ pcm=open("/dev/null",O_RDWR|O_CLOEXEC); pset=(struct pcmset){rate,4096,4,16384}; f_t=fnow(); f_n=0; return 0; } for(int i=0;;i++){ pcm=open("/dev/snd/pcmC0D0p",O_RDWR|O_NONBLOCK|O_CLOEXEC); if(pcm>=0) break; if((errno!=EBUSY&&errno!=EAGAIN)||i>=25) return -errno; usleep(100000); } fcntl(pcm,F_SETFL,fcntl(pcm,F_GETFL)&~O_NONBLOCK);
    struct snd_pcm_hw_params p; int r=-EINVAL; if(!want) want=rate>96000?16384:rate>48000?8192:4096;      /* about 85 ms each, four of them */
    for(int per=want;per>=256;per>>=1){ for(int n=4;n>=2;n--){ base(&p,rate); fix(IVAL(&p,SNDRV_PCM_HW_PARAM_PERIOD_SIZE),per); fix(IVAL(&p,SNDRV_PCM_HW_PARAM_PERIODS),n); if(ioctl(pcm,SNDRV_PCM_IOCTL_HW_PARAMS,&p)>=0){ pset=(struct pcmset){rate,per,n,per*n}; r=0; goto got; } r=-errno; } }
    pcm_close(); return r;
got:; struct snd_pcm_sw_params s; memset(&s,0,sizeof s); s.period_step=1; s.avail_min=pset.per; s.start_threshold=pset.buf; s.stop_threshold=pset.buf; s.boundary=pset.buf; while(s.boundary*2<=0x7fffffffu-pset.buf) s.boundary*=2;
    if(ioctl(pcm,SNDRV_PCM_IOCTL_SW_PARAMS,&s)<0||ioctl(pcm,SNDRV_PCM_IOCTL_PREPARE)<0){ r=-errno; pcm_close(); return r; } return 0; }
void pcm_close(void){ if(pcm>=0){ ioctl(pcm,SNDRV_PCM_IOCTL_DROP); close(pcm); pcm=-1; } }
int pcm_ready(void){ return pcm>=0; }
/* 0: written, 1: written after the card had run dry, <0: error */
int pcm_write(const int32_t*b,int n){ if(fake()){ int l=fleft(); if(!l){ f_t=fnow(); f_n=0; } while((l=fleft())+n>pset.buf) usleep((l+n-pset.buf)*1000000LL/pset.rate+500); f_n+=n; return 0; } int dry=0,bad=0; while(n>0){ struct snd_xferi x={0,(void*)b,n}; int r=ioctl(pcm,SNDRV_PCM_IOCTL_WRITEI_FRAMES,&x); if(r>=0){ if(x.result<=0){ if(++bad>50) return -EIO; usleep(2000); continue; } b+=2*x.result; n-=x.result; continue; } if(errno==EINTR) continue; if((errno==EPIPE||errno==ESTRPIPE)&&++bad<20){ dry=1; if(ioctl(pcm,SNDRV_PCM_IOCTL_PREPARE)<0) return -errno; continue; } return -errno; } return dry; }
int pcm_delay(void){ if(fake()) return pcm<0?0:fleft(); snd_pcm_sframes_t d=0; return pcm<0||ioctl(pcm,SNDRV_PCM_IOCTL_DELAY,&d)<0||d<0?0:(int)d; }
int pcm_pause(int on){ return pcm<0||ioctl(pcm,SNDRV_PCM_IOCTL_PAUSE,on)<0?-1:0; }
void pcm_reset(void){ if(fake()){ f_n=0; f_t=fnow(); return; } if(pcm>=0){ ioctl(pcm,SNDRV_PCM_IOCTL_DROP); ioctl(pcm,SNDRV_PCM_IOCTL_PREPARE); } }
/* the rest is played: a whole buffer of silence behind it pushes everything out, and a short piece starts at all (the vendor's own DRAIN is not trusted) */
void pcm_flush(void){ if(pcm<0||!pcm_delay()) return; int32_t*z=calloc(pset.per,8); if(z){ for(int n=0;n<pset.buf&&pcm_write(z,pset.per)>=0;n+=pset.per); free(z); } pcm_reset(); }
int pcm_rates(int*ok,const int*r,int n){ int h=open("/dev/snd/pcmC0D0p",O_RDWR|O_NONBLOCK|O_CLOEXEC); if(h<0) return -errno; for(int i=0;i<n;i++){ struct snd_pcm_hw_params p; base(&p,r[i]); ok[i]=ioctl(h,SNDRV_PCM_IOCTL_HW_REFINE,&p)>=0; } close(h); return 0; }
/* ---- the radio is a sound card of its own: it is recorded from, and tuned with its controls ---- */
static int rc=-1,rp=-1,rcard=-1; static int rtry(int c){ char p[40]; snprintf(p,40,"/dev/snd/controlC%d",c); int f=open(p,O_RDWR|O_CLOEXEC); if(f<0) return -1; struct snd_ctl_elem_info i; memset(&i,0,sizeof i); i.id.iface=SNDRV_CTL_ELEM_IFACE_MIXER; strcpy((char*)i.id.name,"Radio Tune Frequency"); if(ioctl(f,SNDRV_CTL_IOCTL_ELEM_INFO,&i)<0){ close(f); return -1; } return f; }
int rad_open(int rate){ rad_close(); if(fake()){ rcard=2; return 0; } for(int c=0;c<8&&rc<0;c++) if((rc=rtry((c+2)&7))>=0) rcard=(c+2)&7; if(rc<0) return -ENODEV; char p[40]; snprintf(p,40,"/dev/snd/pcmC%dD0c",rcard); rp=open(p,O_RDWR|O_CLOEXEC); if(rp<0){ int e=-errno; rad_close(); return e; } struct snd_pcm_hw_params h; base(&h,rate); one(MASK(&h,SNDRV_PCM_HW_PARAM_FORMAT),SNDRV_PCM_FORMAT_S16_LE); fix(IVAL(&h,SNDRV_PCM_HW_PARAM_PERIOD_SIZE),2048); fix(IVAL(&h,SNDRV_PCM_HW_PARAM_PERIODS),4); if(ioctl(rp,SNDRV_PCM_IOCTL_HW_PARAMS,&h)<0){ int e=-errno; rad_close(); return e; }
    struct snd_pcm_sw_params s; memset(&s,0,sizeof s); s.period_step=1; s.avail_min=1; s.start_threshold=1; s.stop_threshold=8192; s.boundary=8192; while(s.boundary*2<=0x7fffffffu-8192) s.boundary*=2; if(ioctl(rp,SNDRV_PCM_IOCTL_SW_PARAMS,&s)<0||ioctl(rp,SNDRV_PCM_IOCTL_PREPARE)<0){ int e=-errno; rad_close(); return e; } return 0; }
void rad_close(void){ if(rp>=0){ ioctl(rp,SNDRV_PCM_IOCTL_DROP); close(rp); } if(rc>=0) close(rc); rp=rc=-1; rcard=-1; }
int rad_up(void){ return rcard>=0; }
int rad_read(int16_t*b,int n){ if(fake()){ usleep(n*1000000LL/48000); memset(b,0,n*4); return n; } struct snd_xferi x={0,b,n}; for(int i=0;i<5;i++){ if(ioctl(rp,SNDRV_PCM_IOCTL_READI_FRAMES,&x)>=0) return x.result; if(errno==EPIPE||errno==ESTRPIPE){ ioctl(rp,SNDRV_PCM_IOCTL_PREPARE); continue; } if(errno!=EINTR) return -errno; } return -EIO; }
int rad_set(const char*n,int a,int b){ if(fake()) return 0; struct snd_ctl_elem_value e; memset(&e,0,sizeof e); e.id.iface=SNDRV_CTL_ELEM_IFACE_MIXER; strncpy((char*)e.id.name,n,sizeof e.id.name-1); e.value.integer.value[0]=a; e.value.integer.value[1]=b; return ioctl(rc,SNDRV_CTL_IOCTL_ELEM_WRITE,&e)<0?-errno:0; }
int rad_get(const char*n,long*v,int k){ if(fake()){ memset(v,0,k*sizeof*v); return 0; } struct snd_ctl_elem_value e; memset(&e,0,sizeof e); e.id.iface=SNDRV_CTL_ELEM_IFACE_MIXER; strncpy((char*)e.id.name,n,sizeof e.id.name-1); if(ioctl(rc,SNDRV_CTL_IOCTL_ELEM_READ,&e)<0) return -errno; for(int i=0;i<k;i++) v[i]=e.value.integer.value[i]; return 0; }
