/* apbt: Bluetooth sound of the AP80 without BlueZ and D-Bus. Receives from phones and sends to headphones: LDAC, aptX HD, aptX, AAC and SBC.
 * As a service (-S) it takes commands from /tmp/bt_cmd, tells its state in /tmp/bt_state and gets the music for headphones over /tmp/bt_pcm */
#include "ap.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#define VERSION "0.9"
int verbose; static FILE*lg; static volatile sig_atomic_t stop_; static void on_sig(int s){ stop_=1; }
void say(const char*f,...){ static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER; va_list a; pthread_mutex_lock(&m); struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); if(lg) fprintf(lg,"%ld.%03ld ",(long)t.tv_sec,t.tv_nsec/1000000); if(isatty(1)) printf("\r\033[K"); va_start(a,f); vprintf(f,a); va_end(a); fflush(stdout); if(lg){ va_start(a,f); vfprintf(lg,f,a); va_end(a); fflush(lg); } pthread_mutex_unlock(&m); }
/* ---- stream end points ---- number 1.. ; the best codec first */
static const u8 cap_ldac[]={0,0xff,0x2d,1,0,0,0xaa,0,0x3c,0x01},cap_hd[]={0,0xff,0xd7,0,0,0,0x24,0,0x32,0,0,0,0},cap_ax[]={0,0xff,0x4f,0,0,0,1,0,0x32},cap_aac[]={0,2,0xc0,0x01,0x8c,0x84,0xe2,0},cap_sbc[]={0,0,0x3f,0xff,2,53};
static const struct{ int codec; const u8*cap; int n; }ep[]={{C_LDAC,cap_ldac,sizeof cap_ldac},{C_APTXHD,cap_hd,sizeof cap_hd},{C_APTX,cap_ax,sizeof cap_ax},{C_AAC,cap_aac,sizeof cap_aac},{C_SBC,cap_sbc,sizeof cap_sbc}};
#define NEP 5
static const u8 cap_sbcs[]={0,0,0x33,0x15,2,53};      /* what our SBC coder makes: stereo or joint stereo, 16 blocks, 8 bands */
static int svc,pref=-1,lq=-1,pvol=50;      /* pref: the codec wanted for headphones (-1: the best), lq: quality of LDAC (-1: as good as the radio allows) */
static const u8*capp(int e,int src){ return src&&ep[e].codec==C_SBC?cap_sbcs:ep[e].cap; }
enum{ IDLE,CONF,OPEN,STREAM }; static struct{ int sig,med,st,ep,rate,rseid; u8 ba[6]; u8 cfg[16]; int cn; u32 pk,bad,lost; int seq; u64 by; double t0; int src,mtu,own; double tid; } A={ .sig=-1,.med=-1 };
static int only=-1; static u32 mask=~0u;      /* for tests: only one codec is offered */
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
/* the rate of a setting, 0: not one of ours */
static int rate_of(int e,const u8*c,int n){ if(A.src&&ep[e].codec==C_SBC&&(n!=6||(c[2]&0x3&&c[2]&0xc)||c[3]!=0x15)) return 0; if(n!=ep[e].n||c[0]>>4||c[1]!=ep[e].cap[1]) return 0; int b; switch(ep[e].codec){
    case C_SBC: b=c[2]>>4; return (c[2]&15)&&c[4]>=2&&c[5]<=80&&c[4]<=c[5]?b==2?44100:b==1?48000:0:0; case C_AAC: if(!(c[4]&4)) return 0; return c[3]==1&&!(c[4]&0xf0)?44100:c[3]==0&&(c[4]&0xf0)==0x80?48000:0;
    default: if(memcmp(c+2,ep[e].cap+2,6)) return 0; b=c[8]; if(ep[e].codec==C_LDAC){ if(c[9]!=1) return 0; return b==0x20?44100:b==0x10?48000:b==8?88200:b==4?96000:0; } return (b&15)==2?(b>>4)==2?44100:(b>>4)==1?48000:0:0; } }
/* the state: "state role codec rate scan" + the address, then a line for each device: address, flags, busy, class, name. Written when something has changed */
static int is_snd(u32 c){ return (c>>8&31)==4; } static int ini_on(void);
/* A local disconnect closes AVDTP before the controller reports ACL down.
 * Keep the user's intent separate from automatic retries and codec changes. */
static struct { u8 ba[6]; double until; } manual;
static int disconnecting(const u8*ba){
    return manual.until&&!memcmp(manual.ba,ba,6)&&now()<manual.until;
}
static int device_busy(const struct dev*d){
    return d->conn&&disconnecting(d->ba)?BZ_DIS:d->busy;
}
static void st_file(void){ static char old[8192]; static char b[8192]; struct dev d[48]; int n=mg_devs(d,48),k,up=A.sig>=0; struct dev me; int src=A.st>IDLE?A.src:up&&mg_dev(A.ba,&me)&&is_snd(me.cls); k=snprintf(b,sizeof b,"%d %d %s %d %d\n%s\n",!up?0:A.st==STREAM?3:A.st>=OPEN?2:1,up?src?2:1:0,A.st>IDLE?cname[ep[A.ep].codec]:"-",A.st>IDLE?A.rate:0,mg_scan_on,up?ba_s(A.ba):"-"); char*q=b; if(A.st>IDLE&&ep[A.ep].codec==C_APTXHD) while((q=strstr(q,"aptX HD"))) q[4]='_';
    for(int i=n-1;i>=0&&k<(int)sizeof b-200;i--) if(d[i].paired||d[i].seen||d[i].conn||d[i].busy) k+=snprintf(b+k,sizeof b-k,"%s %d %d %x %s\n",ba_s(d[i].ba),d[i].paired|(up&&!memcmp(d[i].ba,A.ba,6)?2:0)|(d[i].conn?4:0),device_busy(&d[i]),d[i].cls,*d[i].name?d[i].name:ba_s(d[i].ba));
    if(!strcmp(b,old)) return;
    FILE*f=fopen("/tmp/bt_state.new","w");
    if(!f) return;
    int ok=fputs(b,f)>=0;
    if(!fclose(f)&&ok&&!rename("/tmp/bt_state.new","/tmp/bt_state"))
        strcpy(old,b);
}
/* Management changes wake the poll loop through mg_wake. Pure media
 * batches do not change the device list. Keep a bounded fallback refresh
 * for missed notifications, and publish a manual disconnect expiry promptly. */
static void refresh_state(int media_only,double t){
    static double refresh_at,expiry;
    if(media_only && A.st==STREAM && !A.src && t<refresh_at &&
       (!expiry || t<expiry)) return;
    st_file();
    refresh_at=t+1;
    expiry=manual.until>t?manual.until:0;
}
/* Boost only the receiving thread while filling the jitter buffer. */
static void receive_priority(int buffered_ms){
    static int priority=0;
    int target=buffered_ms<0||buffered_ms>170?0:buffered_ms<110?-10:priority;
    if(target!=priority&&!setpriority(PRIO_PROCESS,0,target)) priority=target;
}
static void halt(void){ if(A.src){ if(A.st==STREAM&&now()-A.t0>1) say("发送停止：%u 包，平均 %.0f kbps\n",src_pk,src_by*8/(now()-A.t0)/1000); src_gone(); return; } if(A.st==STREAM){ double t=now()-A.t0; if(t>1) say("停止：收到 %u 包，平均 %.0f kbps，丢 %u 包，坏 %u 包\n",A.pk,A.by*8/t/1000,A.lost,A.bad); } out_stop(); receive_priority(-1); bdec_close(); }
static void med_close(void){ if(A.med>=0){ close(A.med); A.med=-1; } }
/* When the audio with a device has ended, the link below it goes as well: a phone likes to keep it, and as long as it is there a second device cannot be connected properly.
 * If it was the other side that ended it, it has a moment to come back (some do that to change the codec) */
static struct{ u8 ba[6]; double t,at; int n; } G; static int lnk(const u8*ba){ struct dev d; return mg_dev(ba,&d)&&d.conn; }
static void let_go(const u8*ba,int own){ memcpy(G.ba,ba,6); G.t=now(); G.at=own?G.t-10:G.t; G.n=0; if(own){ mg_drop(ba); G.at=G.t; G.n=1; } }
static int just_gone(const u8*ba){ return G.n&&now()-G.t<8&&!memcmp(G.ba,ba,6); }
static void ini_clear(void); static void ended(void){ let_go(A.ba,0); ini_clear(); halt(); out_free(); med_close(); if(A.sig>=0) close(A.sig); A.sig=-1; A.st=IDLE; A.src=0; rc_gone(); rc_src=0; mg_busy(A.ba,0); st_file(); }
static void started(void){ A.st=STREAM; A.pk=A.bad=A.lost=0; A.by=0; A.seq=-1; A.t0=now(); if(A.src){ struct{ u16 om,im,fl; u8 mode,fcs,tx; u16 win; }o; socklen_t l=sizeof o; o.om=672; getsockopt(A.med,6,1,&o,&l); src_pk=src_by=0; src_ready(A.med,ep[A.ep].codec,A.rate,lq,A.cfg,o.om>1691?1691:o.om); } else { out_start(A.rate); receive_priority(0); } say("%s：%s %d Hz\n",A.src?"开始发送":"开始播放",cname[ep[A.ep].codec],A.rate); }
static void ini_answer(const u8*q,int n); static void ini_clear(void);
/* the channel for the music: a quick phone sends "start" while it is still waiting to be accepted */
static int ls=-1; static void med_take(int f){ A.med=f; int z=A.src?24576:65536; setsockopt(f,SOL_SOCKET,A.src?SO_SNDBUF:SO_RCVBUF,&z,4); }
static void med_wait(void){ struct pollfd p={ls,POLLIN}; for(double t=now();A.st==OPEN&&A.med<0&&now()-t<1;){ if(poll(&p,1,100)<=0) continue; struct{ u16 fam,psm; u8 ba[6]; u16 cid; u8 type; } a; socklen_t l=sizeof a; int f=accept(ls,(void*)&a,&l); if(f<0) continue; if(memcmp(a.ba,A.ba,6)) close(f); else med_take(f); } }
static void sigh(const u8*q,int n){ u8 r[256]; if(n>=2&&!(q[0]&12)&&(q[0]&2)){ ini_answer(q,n); return; } if(n<2||(q[0]&12)||(q[0]&3)) return; int tr=q[0]>>4,id=q[1]&63,k=2,e; const u8*p=q+2; n-=2; r[0]=tr<<4|2; r[1]=id; int err=0,cat=-1; int si=n>0?p[0]>>2:0; if(verbose) say("AVDTP %d (seid %d, %d bytes)\n",id,si,n);
    switch(id){
    case 1: for(int j=0;j<2;j++) for(int i=0;i<NEP;i++) if(mask>>i&1){ r[k++]=(i+1+j*NEP)<<2|(A.st>IDLE&&A.ep==i&&A.src==j)<<1; r[k++]=j?0:0x08; } break;
    case 2: case 12:{ e=si-1; int sr=e>=NEP; if(sr) e-=NEP; if(e<0||e>=NEP||!(mask>>e&1)){ err=0x12; break; } r[k++]=1; r[k++]=0; r[k++]=7; r[k++]=ep[e].n; memcpy(r+k,capp(e,sr),ep[e].n); k+=ep[e].n; break; }
    case 3: case 5:{ e=si-1; int h=id==3?2:1,sr=e>=NEP,osr=A.src; if(sr) e-=NEP; if(e<0||e>=NEP||!(mask>>e&1)||n<h){ err=0x12; cat=0; break; } if(id==3&&A.st!=IDLE){ err=0x13; cat=0; break; } if(id==5&&A.st!=OPEN){ err=0x31; cat=0; break; } const u8*c=0; int cl=0; for(int i=h;i+2<=n;i+=2+p[i+1]){ if(i+2+p[i+1]>n){ err=0x11; break; } if(p[i]==7){ c=p+i+2; cl=p[i+1]; } } if(err){ cat=0; break; } if(!c&&id==5) break; if(id==3) A.src=sr; int rt=c?rate_of(e,c,cl):0; if(!rt){ A.src=osr; err=0x29; cat=7; break; } A.ep=e; A.rate=rt; memcpy(A.cfg,c,cl); A.cn=cl; if(id==3){ A.st=CONF; A.rseid=p[1]>>2; A.own=0; if(sr) rc_src=1; } say("编码：%s %d Hz\n",cname[ep[e].codec],rt); break; }
    case 4: if(A.st==IDLE||si!=A.ep+1+A.src*NEP){ err=0x31; break; } r[k++]=1; r[k++]=0; r[k++]=7; r[k++]=A.cn; memcpy(r+k,A.cfg,A.cn); k+=A.cn; break;
    case 6: if(A.st!=CONF||si!=A.ep+1+A.src*NEP){ err=0x31; break; } A.st=OPEN; break;
    case 7: if((A.st!=OPEN&&A.st!=STREAM)||si!=A.ep+1+A.src*NEP){ err=0x31; cat=p[0]; break; } if(A.st!=STREAM){ if(A.med<0) med_wait(); if(A.med<0||(!A.src&&bdec_open(ep[A.ep].codec,A.rate)<0)){ err=0xc0; cat=p[0]; break; } started(); } break;
    case 9: if(A.st!=STREAM||si!=A.ep+1+A.src*NEP){ err=0x31; cat=p[0]; break; } halt(); A.st=OPEN; break;
    case 8: if(A.st<OPEN||si!=A.ep+1+A.src*NEP){ err=0x31; break; } halt(); A.st=IDLE; A.tid=0; med_close(); break;
    case 10: halt(); A.st=IDLE; A.tid=0; med_close(); break;
    case 13: break;
    default: r[0]=tr<<4|1; send(A.sig,r,2,MSG_NOSIGNAL); return; }
    if(err){ r[0]=tr<<4|3; k=2; if(cat>=0) r[k++]=cat; r[k++]=err; if(verbose) say("  refused %02x\n",err); } send(A.sig,r,k,MSG_NOSIGNAL); if(id==1&&k==2) say("没有可用的编码\n"); st_file(); }
static void media(const u8*b,int n){
    static int32_t pcm[2*8192];
    int codec=ep[A.ep].codec;
    if(A.st!=STREAM||A.src) return;
    A.pk++;
    A.by+=n;
    if(codec!=C_APTX){
        if(n<13||b[0]>>6!=2){ A.bad++; return; }
        int seq=b[2]<<8|b[3], header=12+4*(b[0]&15);
        if(A.seq>=0){
            int gap=(seq-A.seq-1)&0xffff;
            if(gap&&gap<1000) A.lost+=gap;
        }
        A.seq=seq;
        if(n<=header){ A.bad++; return; }
        bdec_ts=(u32)b[4]<<24|b[5]<<16|b[6]<<8|b[7];
        b+=header;
        n-=header;
    }
    int frames=bdec(b,n,pcm,8192);
    if(frames<0) A.bad++;
    else if(frames) receive_priority(out_put(pcm,frames));
}
struct l2{ u16 fam,psm; u8 ba[6]; u16 cid; u8 type; };
/* ---- the other way round: this device opens the connection and chooses ---- */
enum{ I_NO,I_WAIT,I_DISC,I_CAP,I_SET,I_OPEN,I_MED,I_UP,I_START,I_SUSP,I_RECONF,I_CLOSE }; static struct{ int st,fd,tr,n,i,want,src,tried,nre; u8 se[32],cap[32][16],cl[32]; double t; u8 ba[6]; double again; } I={ .fd=-1,.again=-1e9 };
static int ini_on(void){ return I.st&&I.st!=I_UP; }
static int l2_go(const u8*ba,int psm){ int f=socket(AF_BLUETOOTH,SOCK_SEQPACKET|SOCK_CLOEXEC|SOCK_NONBLOCK,0); struct l2 a={AF_BLUETOOTH,0}; memcpy(a.ba,my_ba,6); u8 sec[2]={2,0}; if(f<0) return -1; bind(f,(void*)&a,14); setsockopt(f,274,4,sec,2); struct{ u16 om,im,fl; u8 mode,fcs,tx; u16 win; }o; socklen_t l=sizeof o; if(!getsockopt(f,6,1,&o,&l)){ o.im=1691; setsockopt(f,6,1,&o,l); } a.psm=psm; memcpy(a.ba,ba,6); if(connect(f,(void*)&a,14)<0&&errno!=EINPROGRESS&&errno!=EAGAIN){ if(verbose) say("connect %d: %s\n",psm,strerror(errno)); close(f); return -1; } return f; }
static void ini_send(int id,const u8*p,int n){ u8 b[64]={(I.tr=(I.tr+1)&15)<<4,id}; memcpy(b+2,p,n); send(A.sig,b,2+n,MSG_NOSIGNAL|MSG_DONTWAIT); I.t=now(); }
static void ini_stop(void){ if(I.fd>=0) close(I.fd); I.fd=-1; I.st=I_NO; }
/* a connection has ended or a new one begins: nothing of the last one may stay, or the next one would never be set up (a page that goes on for another device does) */
static void ini_clear(void){ if(I.st==I_WAIT) return; ini_stop(); I.n=I.i=I.nre=0; I.again=-1e9; }
static void ini_fail(const char*w){ say("连接失败：%s\n",w); ini_stop(); mg_busy(I.ba,0); if(A.sig>=0&&A.st<OPEN){ u8 b[6]; memcpy(b,A.ba,6); ended(); let_go(b,1); } else if(A.sig<0&&lnk(I.ba)) let_go(I.ba,1); st_file(); }
static void ini_begin(void){ I.st=I_DISC; I.n=I.i=0; I.tried=0; ini_send(1,0,0); }
/* our setting out of what the other side can do; r: the sampling rate that would suit the music */
static int choose(int e,const u8*c,int cl,int want,u8*o){ if(cl<ep[e].n||c[1]!=ep[e].cap[1]) return 0; int f44=want%11025==0; memcpy(o,capp(e,1),ep[e].n); switch(ep[e].codec){
    case C_SBC:{ int a=c[2]>>4&3; if(!a||!(c[2]&3)||!(c[3]&0x10)||!(c[3]&4)||!(c[3]&1)) return 0; o[2]=((f44&&a&2)||!(a&1)?0x20:0x10)|(c[2]&1?1:2); o[4]=c[4]<2?2:c[4]; o[5]=c[5]>53?53:c[5]; return o[5]>=o[4]; }
    case C_AAC:{ int a=c[3]&1,b=c[4]&0x80; if(!(a||b)||!(c[4]&4)||!(c[2]&0xc0)) return 0; int q=(f44&&a)||!b; o[2]=c[2]&0x80?0x80:0x40; o[3]=q; o[4]=(q?0:0x80)|4; int br=(c[5]&0x7f)<<16|c[6]<<8|c[7]; if(!br||br>256000) br=256000; o[5]=(c[5]&0x80)|br>>16; o[6]=br>>8; o[7]=br; return 1; }
    default: if(memcmp(c+2,ep[e].cap+2,6)) return 0; if(ep[e].codec==C_LDAC){ if(!(c[9]&1)) return 0; int k=want>=176400?want/2:want>=88200?want:want,b=k==88200||(k>=88200&&f44)?8:k>=88200?4:f44?0x20:0x10; static const u8 od[2][4]={{0x20,0x10,8,4},{0x10,0x20,4,8}}; if(!(c[8]&b)) for(int i=0;i<4;i++) if(c[8]&od[!f44][i]){ b=od[!f44][i]; break; } if(!(c[8]&b)) return 0; o[8]=b; o[9]=1; return 1; }
        { int a=c[8]>>4&3; if(!a||!(c[8]&2)) return 0; o[8]=((f44&&a&2)||!(a&1)?0x20:0x10)|2; return 1; } } }
static int music_rate(void){ int r=0; src_want(&r); return r?r:44100; }
/* the next codec of the list that both sides have */
static void ini_choose(void){ for(int k=0;k<NEP+1;k++){ int e=k?k-1:-1; if(!k){ if(pref<0) continue; for(int i=0;i<NEP;i++) if(ep[i].codec==pref) e=i; if(e<0) continue; } if(I.tried>>e&1) continue; if(!(mask>>e&1)) continue; for(int i=0;i<I.n;i++) if(I.cl[i]&&(I.se[i]&1)==(I.src?1:0)){ u8 o[16]; if(!choose(e,I.cap[i],I.cl[i],I.src?music_rate():ep[e].codec==C_LDAC?96000:44100,o)) continue; int bk=A.src; A.src=I.src; int rt=rate_of(e,o,ep[e].n); A.src=bk; if(!rt) continue; I.tried|=1<<e; A.src=I.src; A.ep=e; A.rate=rt; A.cn=ep[e].n; memcpy(A.cfg,o,A.cn); A.rseid=I.se[i]>>2; u8 q[32]={A.rseid<<2,(e+1+(I.src?NEP:0))<<2,1,0,7,A.cn}; memcpy(q+6,o,A.cn); I.st=I_SET; say("请求编码：%s %d Hz\n",cname[ep[e].codec],rt); ini_send(3,q,6+A.cn); return; } }
    ini_fail("没有共同的编码"); }
static void ini_caps(void){ while(I.i<I.n&&0) I.i++; if(I.i<I.n){ u8 s=I.se[I.i]&0xfc; I.st=I_CAP; ini_send(2,&s,1); } else ini_choose(); }
static void ini_answer(const u8*q,int n){ int id=q[1]&63,ok=(q[0]&3)==2; if((q[0]>>4)!=I.tr) return; const u8*p=q+2; n-=2; u8 s=A.rseid<<2; if(verbose) say("AVDTP answer %d: %d, %d bytes\n",id,ok,n); switch(I.st){
    case I_DISC: if(!ok){ ini_fail("对方拒绝"); break; } I.n=0; { int a=0,b=0; for(int i=0;i+1<n&&I.n<30;i+=2) if((p[i+1]>>4)==0){ int sink=p[i+1]>>3&1; I.se[I.n]=(p[i]&0xfc)|sink; I.cl[I.n]=0; I.n++; if(sink) a++; else b++; } struct dev d; I.src=a&&(!b||(mg_dev(A.ba,&d)&&is_snd(d.cls)))?1:0; if(!I.n){ ini_fail("不是音频设备"); break; } int k=0; for(int i=0;i<I.n;i++) if((I.se[i]&1)==I.src) I.se[k++]=I.se[i]; I.n=k; } I.i=0; ini_caps(); break;
    case I_CAP: if(ok) for(int i=0;i+2<=n&&i+2+p[i+1]<=n;i+=2+p[i+1]) if(p[i]==7&&p[i+1]>=4&&p[i+1]<=16&&p[i+2]>>4==0){ memcpy(I.cap[I.i],p+i+2,p[i+1]); I.cl[I.i]=p[i+1]; } I.i++; ini_caps(); break;
    case I_SET: if(!ok){ A.st=IDLE; ini_choose(); break; } A.st=CONF; A.own=1; if(A.src) rc_src=1; I.st=I_OPEN; ini_send(6,&s,1); break;
    case I_OPEN: if(!ok){ ini_fail("对方没有打开"); break; } A.st=OPEN; I.fd=l2_go(A.ba,25); if(I.fd<0) ini_fail("音频通道"); else { I.st=I_MED; I.t=now(); } break;
    case I_START: I.st=I_UP; if(!ok){ say("对方拒绝开始（%02x）\n",n>1?p[1]:n?p[0]:0); I.nre++; break; } I.nre=0; if(A.st==OPEN&&A.med>=0) started(); break;
    case I_SUSP: I.st=I_UP; if(ok){ if(A.st==STREAM){ halt(); A.st=OPEN; } } break;
    case I_RECONF: I.st=I_UP; if(!ok){ I.again=now(); say("对方不能改采样率，转换后发送\n"); memcpy(A.cfg,I.cap[31],16); A.rate=I.want; } break;
    default: break; } st_file(); }
/* called again and again: the music begins or ends, somebody does not answer */
static void go(const u8*ba); static void ini_tick(void){ double t=now(); { static int g=-1; int v=rc_abs?100:pvol; if(v!=g) src_gain(g=v); } if(I.st==I_WAIT){ if(t-I.t>25) ini_fail("没有回应"); return; } if(ini_on()&&t-I.t>(I.st==I_MED?10:6)){ if(I.st>I_UP) I.st=I_UP; else ini_fail("对方没有回答"); return; }
    if(A.sig<0&&!I.st){ static double tl; if(t-tl>1){ tl=t; struct dev v[48]; int n=mg_devs(v,48); for(int i=0;i<n;i++) if(v[i].conn&&v[i].paired&&is_snd(v[i].cls)&&t-v[i].tc>4&&v[i].tries<2&&!device_busy(&v[i])){ mg_tried(v[i].ba,1); go(v[i].ba); break; } } return; }
    if(A.sig<0) return; struct dev d; if(!I.st&&A.st==IDLE&&t-A.tid>1.5&&t-A.tid<20){ if(!mg_dev(A.ba,&d)) return; if(is_snd(d.cls)||t-A.tid>5){ memcpy(I.ba,A.ba,6); ini_begin(); } return; }      /* it opened the signalling and waits for us */
    if(!A.src||A.med<0) return; int rt=0,w=src_want(&rt); static double tw,ts; if(ini_on()) return;
    if(w&&A.st==OPEN&&t-tw>.3){ if(I.nre>5&&t-tw<5) return; tw=t; u8 o[16]; /* the rate of the music, if the codec has it */ if(choose(A.ep,capp(A.ep,1),ep[A.ep].n,rt,o)&&t-I.again>600){ int e=A.ep; if(ep[e].codec==C_SBC||ep[e].codec==C_AAC){ int a=o[2]; if(ep[e].codec==C_SBC){ memcpy(o,A.cfg,A.cn); o[2]=(a&0xf0)|(A.cfg[2]&15); } else { u8 z[2]={o[3],o[4]}; memcpy(o,A.cfg,A.cn); o[3]=z[0]; o[4]=z[1]; } } int nr=rate_of(e,o,A.cn),can=0; for(int i=0;i<I.n;i++) if(I.cl[i]&&I.se[i]>>2==A.rseid){ u8 z[16]; if(choose(e,I.cap[i],I.cl[i],rt,z)&&rate_of(e,z,A.cn)==nr) can=1; } if(nr&&nr!=A.rate&&can&&A.own){ memcpy(I.cap[31],A.cfg,16); I.want=A.rate; memcpy(A.cfg,o,A.cn); A.rate=nr; u8 q[24]={A.rseid<<2,7,A.cn}; memcpy(q+3,o,A.cn); I.st=I_RECONF; ini_send(5,q,3+A.cn); tw=0; return; } }
        u8 s=A.rseid<<2; I.st=I_START; ini_send(7,&s,1); ts=t; return; }
    if(w) ts=t; if(!w&&A.st==STREAM&&t-ts>1){ u8 s=A.rseid<<2; I.st=I_SUSP; ini_send(9,&s,1); } }
static void drop(void){ if(A.sig>=0){ u8 b[6]; memcpy(b,A.ba,6); ini_stop(); ended(); let_go(b,1); } }
/* one link at a time: the others are ended, and it is waited until they are really gone */
static void alone(const u8*ba){ struct dev v[48]; int gone=just_gone(ba)&&lnk(ba),n=mg_devs(v,48),any=gone; for(int i=0;i<n;i++) if(v[i].conn&&memcmp(v[i].ba,ba,6)){ mg_drop(v[i].ba); any=1; } if(!any) return; int k=0; for(;k<70;k++){ any=gone&&lnk(ba); n=mg_devs(v,48); for(int i=0;i<n;i++) if(v[i].conn&&memcmp(v[i].ba,ba,6)) any=1; if(!any) break; usleep(50000); } say(k<70?"旧连接已断开（%d 毫秒）\n":"旧连接在 %d 毫秒内没有断开\n",k*50); usleep(200000); }
static void go(const u8*ba){ if(A.sig>=0&&!memcmp(A.ba,ba,6)){ if(A.st>=OPEN||ini_on()) return; if(A.st==IDLE){ say("音频还没有建立，重新协商\n"); memcpy(I.ba,ba,6); ini_begin(); return; } } if(A.sig>=0) drop(); ini_stop(); mg_scan(0); mg_busy(ba,BZ_CON); st_file(); { u8 b_[6]; memcpy(b_,ba,6); alone(b_); memcpy(I.ba,b_,6); ba=I.ba; } I.fd=l2_go(ba,25); if(I.fd<0){ say("连接失败 %s\n",ba_s(ba)); mg_busy(ba,0); return; } I.st=I_WAIT; I.t=now(); mg_busy(ba,BZ_CON); say("正在连接 %s\n",ba_s(ba)); }
static void linked(int f,const u8*ba){ if(I.st!=I_WAIT) ini_clear(); A.sig=f; memcpy(A.ba,ba,6); G.n=0; A.st=IDLE; A.src=0; A.tid=now(); mg_tried(ba,9); mg_touch(ba); struct dev d; rc_src=mg_dev(ba,&d)&&is_snd(d.cls); rc_media(ba); say("%s %s 打开了音频\n",rc_src?"耳机":"手机",ba_s(ba)); }
static int ba_in(const char*s,u8*b){ unsigned a[6]; if(sscanf(s,"%2x:%2x:%2x:%2x:%2x:%2x",a+5,a+4,a+3,a+2,a+1,a)!=6) return 0; for(int i=0;i<6;i++) b[i]=a[i]; return 1; }
/* one datagram, one command: connect/disconnect/unpair ADDRESS, scan 0|1, name N, codec C Q, vol L R PORT PERCENT, filter N, quit */
static void command(char*b){ u8 a[6]; int x,y,z,w; if(verbose) say("命令 %s\n",b); if(!strncmp(b,"connect ",8)&&ba_in(b+8,a)) {
        if(disconnecting(a)) manual.until=0;
        go(a);
    } else if(!strncmp(b,"disconnect ",11)&&ba_in(b+11,a)){
        memcpy(manual.ba,a,6);
        manual.until=now()+8;
        /* Do not auto-negotiate again on the old ACL if teardown stalls.
         * A new controller connection resets tries, manual connect ignores it. */
        mg_tried(a,2);
        if(A.sig>=0&&!memcmp(A.ba,a,6)) drop();
        else {
            if(I.st==I_WAIT&&!memcmp(I.ba,a,6)) ini_stop();
            mg_busy(a,0);
            let_go(a,1);
        }
    } else if(!strncmp(b,"unpair ",7)&&ba_in(b+7,a)){ if(A.sig>=0&&!memcmp(A.ba,a,6)) drop(); mg_unpair(a); } else if(sscanf(b,"scan %d",&x)==1) mg_scan(x); else if(!strncmp(b,"name ",5)&&b[5]) mg_name(b+5);
    else if(sscanf(b,"filter %d",&x)==1) out_filter(x);
    else if(sscanf(b,"codec %d %d",&x,&y)==2){ int ch=x!=pref; pref=x; lq=y; if(A.src&&A.st>=OPEN){ if(ch){ memcpy(a,A.ba,6); drop(); go(a); } else if(A.st==STREAM) src_quality(lq); } } else if(sscanf(b,"vol %d %d %d %d",&x,&y,&z,&w)==4){ out_set(x,y,z); rc_volume(w); pvol=w; } else if(!strcmp(b,"quit")) stop_=1; }
static void help(void){ puts("apbt " VERSION "  独立蓝牙接收服务\n  -v 0-100  音量（不写则沿用当前）\n  -l  线路输出\n  -n 名字  蓝牙名称\n  -c 编码  只提供一种：ldac aptxhd aptx aac sbc\n  -o 文件  日志\n  -d  详细信息\n  -i N  适配器\n运行时：空格 播放/暂停  n p 下一首 上一首  + - 音量  q 退出"); }
static void rc(const char*s){ struct sockaddr_un a={AF_UNIX,"/tmp/bt_ctl"}; int f=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0); if(f>=0){ sendto(f,s,strlen(s),MSG_DONTWAIT,(void*)&a,2+12); close(f); } }
int main(int c,char**v){ int o,vo=-1,port=2,ix=0; const char*nm="Hidizs AP80",*dir="/data/apbt"; while((o=getopt(c,v,"v:ln:c:o:di:k:hSp:q:"))!=-1) switch(o){ case 'v': vo=atoi(optarg); break; case 'l': port=1; break; case 'n': nm=optarg; break; case 'k': dir=optarg; break; case 'c':{ static const char*const q[NEP]={"ldac","aptxhd","aptx","aac","sbc"}; for(int i=0;i<NEP;i++) if(!strcmp(optarg,q[i])) only=i; if(only<0){ help(); return 2; } mask=1u<<only; break; } case 'o': lg=fopen(optarg,"a"); break; case 'd': verbose++; break; case 'S': svc=1; break; case 'p': pref=atoi(optarg); break; case 'q': lq=atoi(optarg); break; case 'i': ix=atoi(optarg); break; default: help(); return 2; }
    struct sigaction sa; memset(&sa,0,sizeof sa); sa.sa_handler=on_sig; sigaction(SIGINT,&sa,0); sigaction(SIGTERM,&sa,0); sigaction(SIGHUP,&sa,0); signal(SIGPIPE,SIG_IGN); setpriority(PRIO_PROCESS,0,0);
    if(svc?out_service()<0:out_init(vo,port)<0){ say("没有找到 AP80 的音量控制，为了安全不运行。\n"); return 1; } if(mg_init(ix,nm,dir)<0){ out_down(); return 1; }
    int wk[2]; if(pipe2(wk,O_CLOEXEC|O_NONBLOCK)<0) return 1; mg_wake=wk[1]; int cs=-1; if(svc){ struct sockaddr_un u={AF_UNIX,"/tmp/bt_cmd"}; unlink(u.sun_path); cs=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0); if(cs<0||bind(cs,(void*)&u,sizeof u)<0) say("bt_cmd: %s\n",strerror(errno)); src_init(wk[1]); }
    ls=l2_listen(25,1691); int lc=l2_listen(23,672); fcntl(ls,F_SETFL,O_NONBLOCK); fcntl(lc,F_SETFL,O_NONBLOCK); pthread_t t; if(ls<0||lc<0){ mg_down(); out_down(); return 1; } pthread_create(&t,0,sdp_thr,0); st_file(); say("蓝牙名称「%s」（%s），等待手机连接\n",nm,ba_s(my_ba)); double tick=0,c0=0,w0=now(); int in=!svc&&isatty(0); if(svc){ u8 b[6]; if(mg_known(b)) go(b); }
    while(!stop_){ struct pollfd p[8]={{ls,POLLIN},{lc,POLLIN},{A.sig,POLLIN},{A.med,POLLIN},{in?0:-1,POLLIN},{cs,POLLIN},{I.fd,POLLOUT},{wk[0],POLLIN}}; int ready=poll(p,8,ini_on()||A.src||G.t?200:1000);
        if(ready<0) continue;
        int media_only=ready==1 && p[3].revents==POLLIN && A.st==STREAM;
        if(p[7].revents){ char z[64]; while(read(wk[0],z,64)>0); }
        if(p[5].revents){ static char z[600]; int n=recv(cs,z,599,MSG_DONTWAIT); if(n>0){ z[n]=0; command(z); st_file(); continue; } }
        if(p[6].revents){ int e=0; socklen_t l=sizeof e; getsockopt(I.fd,SOL_SOCKET,SO_ERROR,&e,&l); if(e||(p[6].revents&(POLLERR|POLLHUP))){ ini_fail(strerror(e?e:ECONNREFUSED)); continue; } int f=I.fd; I.fd=-1; fcntl(f,F_SETFL,fcntl(f,F_GETFL)&~O_NONBLOCK); if(I.st==I_WAIT){ if(A.sig>=0){ close(f); I.st=I_NO; } else { linked(f,I.ba); ini_begin(); } } else { int z=A.src?24576:65536; setsockopt(f,SOL_SOCKET,A.src?SO_SNDBUF:SO_RCVBUF,&z,4); A.med=f; I.st=I_UP; mg_busy(A.ba,0); say("已就绪：%s %d Hz\n",cname[ep[A.ep].codec],A.rate); } st_file(); continue; }
        if(p[3].revents){ static u8 b[2048]; for(int i=0;i<8;i++){ int n=recv(A.med,b,sizeof b,MSG_DONTWAIT); if(n<0&&errno==EAGAIN) break; if(n<=0){ med_close(); if(A.st==STREAM) halt(); if(A.st>IDLE) A.st=IDLE; st_file(); break; } media(b,n); } }
        if(p[2].revents){ u8 b[1100]; int n=recv(A.sig,b,sizeof b,MSG_DONTWAIT); if(n<=0){ if(n==0||errno!=EAGAIN) ended(); } else sigh(b,n); }
        if(p[0].revents){ struct l2 a; socklen_t l=sizeof a; int f=accept(ls,(void*)&a,&l); if(f>=0){ int oth=A.sig<0||memcmp(a.ba,A.ba,6); if(disconnecting(a.ba)||(oth&&just_gone(a.ba)&&(A.sig>=0||I.st==I_WAIT))){ say("%s 刚断开又连回来，不接受\n",ba_s(a.ba)); close(f); mg_drop(a.ba); }
            else if(A.sig<0||(oth&&!A.src&&A.st!=STREAM&&!ini_on())){ if(A.sig>=0){ say("换到新的设备 %s\n",ba_s(a.ba)); drop(); } if(I.st==I_WAIT) ini_stop(); mg_busy(a.ba,0); linked(f,a.ba); st_file(); } else if(A.st==OPEN&&A.med<0&&!memcmp(a.ba,A.ba,6)){ med_take(f); if(A.src) I.st=I_UP; } else { if(verbose) say("一个多余的连接被拒绝 %s\n",ba_s(a.ba)); close(f); if(oth) mg_drop(a.ba); } } }
        if(p[1].revents){ struct l2 a; socklen_t l=sizeof a; int f=accept(lc,(void*)&a,&l); if(f>=0){ if(disconnecting(a.ba)||(A.sig>=0?memcmp(a.ba,A.ba,6)!=0:just_gone(a.ba)&&I.st==I_WAIT)) close(f); else rc_channel(f); } }
        if(p[4].revents){ char k; if(read(0,&k,1)<=0) in=0; else switch(k){ static int pl=1; case 'q': stop_=1; break; case ' ': pl=A.st==STREAM; rc(pl?"pause":"play"); break; case 'n': rc("next"); break; case 'p': rc("prev"); break; case '+': case '=': out_vol(-2); break; case '-': out_vol(2); break; } }
        ini_tick(); if(G.t&&now()-G.at>(G.n?2:1.5)){ if((A.sig>=0&&!memcmp(A.ba,G.ba,6))||(I.st==I_WAIT&&!memcmp(I.ba,G.ba,6))) G.t=0; else if(!lnk(G.ba)){ if(now()-G.t>8) G.t=0; else G.at=now(); } else if(G.n<4){ say("断开链路 %s\n",ba_s(G.ba)); G.n++; G.at=now(); mg_drop(G.ba); } else G.t=0; }
        double t1=now();
        refresh_state(media_only,t1);
         if(A.st==STREAM&&A.src&&t1-tick>10){ if(verbose) say("%s 已发 %u 包 %.0f kbps\n",cname[ep[A.ep].codec],src_pk,src_by*8/(t1-A.t0+.001)/1000); tick=t1; }
        if(A.st==STREAM&&!A.src&&t1-tick>10){ struct rusage u; getrusage(RUSAGE_SELF,&u); double c1=u.ru_utime.tv_sec+u.ru_stime.tv_sec+(u.ru_utime.tv_usec+u.ru_stime.tv_usec)/1e6; char s[160]; out_stat(s,160); say("%s %.0f kbps  %s  丢包 %u  坏包 %u  CPU %.1f%%\n",cname[ep[A.ep].codec],A.by*8/(t1-A.t0+.001)/1000,s,A.lost,A.bad,tick?(c1-c0)/(t1-tick)*100:(c1)/(t1-w0)*100); c0=c1; tick=t1; } }
    say("退出\n"); if(A.sig>=0){ u8 b[6]; memcpy(b,A.ba,6); ended(); mg_drop(b); usleep(200000); } out_down(); mg_down(); unlink("/tmp/bt_np"); unlink("/tmp/bt_state"); return 0; }
