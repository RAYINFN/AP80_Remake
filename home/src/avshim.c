/* Remote control of a phone that plays to this device over Bluetooth: song, artist, album, time, cover and previous / next / pause.
 * The BlueZ 4.101 of this firmware opens the control channel (AVCTP, L2CAP PSM 23) but never asks the phone anything. This library is loaded into bluetoothd; it
 * recognises that channel, sends the requests of AVRCP 1.3 - 1.6 over it and reads the answers as they pass through read(). The daemon ignores answers it did not ask for.
 * Covers come over a second channel of our own (BIP: OBEX on L2CAP, its PSM is in the phone's service record).
 * To the player: /tmp/bt_np (text, replaced in one step), /tmp/bt_cover.jpg. From the player: datagrams "play" "pause" "next" "prev" to /tmp/bt_ctl.
 * Everything that arrives comes from another device: every length is checked. */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long size_t;
extern long syscall(long,...); extern void*memcpy(void*,const void*,size_t),*memset(void*,int,size_t),*memmove(void*,const void*,size_t); extern int memcmp(const void*,const void*,size_t),strcmp(const char*,const char*); extern size_t strlen(const char*);
extern int snprintf(char*,size_t,const char*,...); extern int pthread_create(unsigned long*,const void*,void*(*)(void*),void*); extern int pthread_mutex_lock(void*),pthread_mutex_unlock(void*),usleep(u32);
#define NR(n) (4000+(n))
#define AF_BT 31
struct l2{ u16 fam,psm; u8 ba[6]; u16 cid; u8 type; }; struct pfd{ int fd; short ev,re; };
static long rd_(int f,void*b,size_t n){ return syscall(NR(3),f,b,n); }
static long wr_(int f,const void*b,size_t n){ return syscall(NR(4),f,b,n); }
static int cl_(int f){ return (int)syscall(NR(6),f); }
static int poll_(struct pfd*p,int n,int ms){ return (int)syscall(NR(188),p,n,ms); }
static u32 now(void){ long t[2]={0,0}; syscall(NR(263),1,t); return (u32)t[0]*1000u+(u32)(t[1]/1000000); }
static u32 be16(const u8*p){ return p[0]<<8|p[1]; }
static u32 be32(const u8*p){ return (u32)p[0]<<24|p[1]<<16|p[2]<<8|p[3]; }
static int mu[8]; static void lk(void){ pthread_mutex_lock(mu); } static void ul(void){ pthread_mutex_unlock(mu); }
#ifdef AVDBG
#define LG(...) do{ char b_[200]; int n_=snprintf(b_,200,__VA_ARGS__); wr_(2,b_,n_<199?n_:199); }while(0)
#else
#define LG(...) do{}while(0)
#endif
/* ---------------- state ---------------- */
static struct{ int fd,own,gen,up; u8 ba[6]; u32 t0; } A={ .fd=-1 };      /* control channel */
static struct{ int fd; u8 ba[6]; u32 t; int tried; } M;                 /* audio channel (PSM 25): the first of its two */
static volatile int caps,ev_st,ev_tr; static int st=-1; static u32 dur,pos,stamp; static char ti[256],ar[256],al[256],hd[16];
static volatile int cov,cov_seq,want_attr,want_stat,started; static char hd_done[16]; static volatile int bip_up;
static int wake[2]={-1,-1},ctl=-1; static u8 lab; static int dlab=-1;
static void poke(void){ if(wake[1]>=0) wr_(wake[1],"x",1); }
static int one(char*o,int n,const char*s){ int k=0; for(;*s&&k<n-1;s++) o[k++]=(u8)*s<32?' ':*s; o[k]=0; return k; }
static void publish(void){ static char b[1000]; char a1[256],a2[256],a3[256]; lk(); one(a1,256,ti); one(a2,256,ar); one(a3,256,al); int n=snprintf(b,sizeof b,"%d %d %u %u %u %d\n%s\n%s\n%s\n",A.fd>=0&&A.up,st,pos,dur,stamp,cov?cov_seq:0,a1,a2,a3); if(n>=(int)sizeof b) n=sizeof b-1;
    int f=(int)syscall(NR(5),"/tmp/bt_np.new",0x301,0644); if(f>=0){ int ok=wr_(f,b,n)==n; cl_(f); if(ok) syscall(NR(38),"/tmp/bt_np.new","/tmp/bt_np"); } ul(); LG("AVS %s",b); }
/* ---------------- requests ---------------- */
static int raw(const u8*p,int n){ lk(); int f=A.fd,r=-1; if(f>=0){ struct pfd q={f,4,0}; if(poll_(&q,1,200)==1&&(q.re&4)) r=(int)wr_(f,p,n); } ul(); return r==n; }
static u8 label(void){ do lab=8+((lab+1)&7); while(lab==dlab); return lab; }
static int vend(int ct,int pdu,const u8*p,int n){ u8 b[96]={0}; if(n>80) return 0; b[0]=label()<<4; b[1]=0x11; b[2]=0x0e; b[3]=ct; b[4]=0x48; b[5]=0; b[6]=0; b[7]=0x19; b[8]=0x58; b[9]=pdu; b[10]=0; b[11]=n>>8; b[12]=n; if(n) memcpy(b+13,p,n); return raw(b,13+n); }
static void key(int op){ u8 b[8]={0,0x11,0x0e,0,0x48,0x7c,op,0}; b[0]=label()<<4; raw(b,8); usleep(40000); b[0]=label()<<4; b[6]=op|0x80; raw(b,8); }
static void q_attr(void){ u8 b[9+5*4]={0}; static const u8 id[5]={1,2,3,7,8}; int n=bip_up?5:4; b[8]=n; for(int i=0;i<n;i++) b[9+4*i+3]=id[i]; vend(1,0x20,b,9+4*n); }
static void q_stat(void){ vend(1,0x30,0,0); }
static void q_ev(int e){ u8 b[5]={e,0,0,0,0}; vend(3,0x31,b,5); }
/* ---------------- answers ---------------- */
static u32 num(const u8*p,int n){ u32 v=0; for(int i=0;i<n&&i<9;i++) if(p[i]>='0'&&p[i]<='9') v=v*10+p[i]-'0'; return v; }
static void attrs(const u8*p,int n){ char t[256]="",a[256]="",l[256]="",h[16]=""; u32 d=0; int hasd=0; if(n<1) return; int c=*p++; n--; while(c-->0&&n>=8){ u32 id=be32(p); int k=be16(p+6); p+=8; n-=8; int m=k<=n?k:n; char*o=id==1?t:id==2?a:id==3?l:0; if(o){ int q=m<255?m:255; while(q<m&&q&&(p[q]&0xc0)==0x80) q--; memcpy(o,p,q); o[q]=0; } else if(id==7){ d=num(p,m); hasd=1; } else if(id==8&&m>0&&m<16){ memcpy(h,p,m); h[m]=0; } if(k>n) break; p+=k; n-=k; }
    lk(); int same=!strcmp(t,ti)&&!strcmp(a,ar); memcpy(ti,t,256); memcpy(ar,a,256); memcpy(al,l,256); if(hasd) dur=d; if(!same){ pos=0; stamp=now(); } if(!*h||strcmp(h,hd_done)) cov=0; else cov=1; memcpy(hd,h,16); ul(); publish(); poke(); }
static u8 ab[4096]; static int an;      /* a list of attributes in several parts */
static void answer(const u8*d,int n){ if(n<10||d[2]!=0||d[3]!=0||d[4]!=0x19||d[5]!=0x58) return; int code=d[0]&15,pdu=d[6],pt=d[7]&3,l=be16(d+8); const u8*p=d+10; n-=10; if(l>n) l=n; int ok=code==0x0c||code==0x0d||code==0x0f||code==9; LG("AVS answer pdu %02x code %x part %d len %d\n",pdu,code,pt,l);
    if(pdu==0x10){ if(!ok||l<2||p[0]!=3){ caps=-1; poke(); return; } int c=p[1]; ev_st=ev_tr=0; for(int i=0;i<c&&2+i<l;i++){ if(p[2+i]==1) ev_st=1; if(p[2+i]==2) ev_tr=1; } caps=1; poke(); }
    else if(pdu==0x20){ if(!ok) return; if(pt==0){ attrs(p,l); return; } if(pt==1) an=0; if(an+l<=(int)sizeof ab){ memcpy(ab+an,p,l); an+=l; } if(pt==3){ attrs(ab,an); an=0; } else { u8 c=0x20; vend(0,0x40,&c,1); } }
    else if(pdu==0x30){ if(!ok||l<9) return; u32 a=be32(p),b=be32(p+4); int s=p[8]; lk(); if(a!=0xffffffff&&a) dur=a; if(b!=0xffffffff){ pos=b; stamp=now(); } if(s<=4) st=s; ul(); publish(); }
    else if(pdu==0x31){ if(!ok||l<1) return; if(p[0]==1&&l>=2){ lk(); u32 t=now(); if(st==1) pos+=t-stamp; stamp=t; st=p[1]; ul(); publish(); want_stat=1; if(code==0x0d) ev_st=2; } else if(p[0]==2){ if(code==0x0d){ ev_tr=2; want_attr=want_stat=1; } } poke(); } }
static u8 fb[4096]; static int fn;      /* one answer over several AVCTP packets */
/* b: what the daemon is about to get; returns the length it gets */
static long seen(u8*b,long n,long cap){ if(n<3) return n; int pt=b[0]>>2&3,cr=b[0]>>1&1; if(!cr&&pt<2) return n; if(pt==0){ if(b[1]==0x11&&b[2]==0x0e&&!(b[0]&1)) answer(b+3,(int)n-3); return n; }
    if(!cr) return n; int h=pt==1?4:1; if(pt==1) fn=0; if(n>=h&&fn+n-h<=(long)sizeof fb){ memcpy(fb+fn,b+h,n-h); fn+=n-h; } if(pt==3){ answer(fb,fn); fn=0; }
    static const u8 nul[12]={0x11,0x0e,0x08,0x48,0,0,0x19,0x58,0xff,0,0,0}; if(cap>=13){ b[0]=(b[0]&0xf0)|2; memcpy(b+1,nul,12); return 13; } return n; }
/* ---------------- L2CAP, SDP ---------------- */
static int l2_open(const u8*ba,int psm,int ertm){ int f=(int)syscall(NR(183),AF_BT,5|0x80000,0); if(f<0) return -1; if(ertm){ struct{ u16 om,im,fl; u8 mode,fcs,tx; u16 win; }o; u32 l=sizeof o; memset(&o,0,sizeof o); if(syscall(NR(173),f,6,1,&o,&l)==0){ o.im=o.om=2048; o.mode=3; o.fcs=1; if(!o.tx) o.tx=3; if(!o.win) o.win=8; syscall(NR(181),f,6,1,&o,l); } u8 sec[2]={2,0}; syscall(NR(181),f,274,4,sec,2); }
    long fl=syscall(NR(55),f,3,0); syscall(NR(55),f,4,fl|0x80); struct l2 s; memset(&s,0,sizeof s); s.fam=AF_BT; s.psm=psm; memcpy(s.ba,ba,6); long r=syscall(NR(170),f,&s,14); int e=1; if(r<0){ struct pfd p={f,4,0}; int er=0; u32 l=4; if(poll_(&p,1,6000)!=1||syscall(NR(173),f,0xffff,0x1007,&er,&l)<0||er||!(p.re&4)||(p.re&0x18)) e=0; } LG("AVS open psm %x: %d\n",psm,e); if(!e){ cl_(f); return -1; } return f; }
static int rx(int f,u8*b,int n,int ms){ struct pfd p={f,1,0}; if(poll_(&p,1,ms)!=1) return -1; return (int)rd_(f,b,n); }
static int tx(int f,const u8*b,int n){ struct pfd p={f,4,0}; return poll_(&p,1,2000)==1&&wr_(f,b,n)==n; }
/* PSM of the cover service: the L2CAP entry in front of an OBEX entry (attribute 0x000d of the phone's record 0x110c) */
static int find_psm(const u8*p,int n){ int l2=0,psm=0; for(int i=0;i<n;){ int t=p[i]>>3,s=p[i]&7,h=1,l; if(s<5) l=t?1<<s:0; else { h=1+(1<<(s-5)); if(i+h>n) break; l=s==5?p[i+1]:s==6?(int)be16(p+i+1):(int)be32(p+i+1); } if(t==6||t==7){ i+=h; continue; } if(l<0||l>n-i-h) break;
        if(t==3&&(l==2||l==4)){ u32 u=l==2?be16(p+i+h):be32(p+i+h); l2=u==0x100; if(u==8&&psm) return psm; if(u!=0x100&&u!=8) psm=0; } else if(t==1&&l==2){ if(l2) psm=be16(p+i+h); l2=0; } i+=h+l; } return 0; }
static int sdp_psm(const u8*ba){ int f=l2_open(ba,1,0),r=0; if(f<0) return -1; static u8 all[4096],b[1100]; int n=0,cl=0; u8 cs[17]; for(int k=0;k<8;k++){ u8 q[48]={6,0,k+1,0,0,0x35,3,0x19,0x11,0x0c,3,0xf0,0x35,3,9,0,0x0d}; q[17]=cl; memcpy(q+18,cs,cl); q[4]=13+cl; if(!tx(f,q,18+cl)) break; int m=rx(f,b,sizeof b,4000); if(m<8||b[0]!=7) break; int c=be16(b+5); if(7+c+1>m||n+c>(int)sizeof all) break; memcpy(all+n,b+7,c); n+=c; cl=b[7+c]; if(cl>16||8+c+cl>m) break; if(!cl){ r=find_psm(all,n); break; } memcpy(cs,b+8+c,cl); } cl_(f); LG("AVS cover psm %x (%d bytes)\n",r,n); return r; }
/* ---------------- covers ---------------- */
static struct{ int fd; u32 id; int has; } B={ .fd=-1 }; static u8 ob[8192];
static int obex(const u8*q,int n){ if(!tx(B.fd,q,n)) return -1; int k=0; for(;;){ int m=rx(B.fd,ob+k,sizeof ob-k,5000); if(m<=0) return -1; k+=m; if(k>=3){ int l=be16(ob+1); if(l<3||l>(int)sizeof ob) return -1; if(k>=l) return l; } } }
static void bip_end(void){ if(B.fd>=0) cl_(B.fd); B.fd=-1; bip_up=0; }
static int hdr(const u8*p,int n,int*l){ int t=p[0]>>6; *l=t<2?(n>=3?(int)be16(p+1):0):t==2?2:5; return *l>=(t<2?3:2)&&*l<=n; }
static int bip_open(const u8*ba,int psm){ static const u8 q[26]={0x80,0,26,0x10,0,4,0,0x46,0,19,0x71,0x63,0xdd,0x54,0x4a,0x7e,0x11,0xe2,0xb4,0x7c,0,0x50,0xc2,0x49,0,0x48}; if((B.fd=l2_open(ba,psm,1))<0) return 0; int n=obex(q,26); if(n<7||ob[0]!=0xa0){ bip_end(); return 0; } B.has=0; for(int i=7,l;i<n&&hdr(ob+i,n-i,&l);i+=l) if(ob[i]==0xcb){ B.id=be32(ob+i+1); B.has=1; } bip_up=1; return 1; }
static int bip_get(const char*h){ u8 q[80]; int n=3; q[0]=0x83; if(B.has){ q[n++]=0xcb; q[n++]=B.id>>24; q[n++]=B.id>>16; q[n++]=B.id>>8; q[n++]=B.id; } int c=n; static const char ty[]="x-bt/img-thm"; q[n++]=0x42; q[n++]=0; q[n++]=3+sizeof ty; memcpy(q+n,ty,sizeof ty); n+=sizeof ty; int k=strlen(h); q[n++]=0x30; q[n++]=0; q[n++]=3+2*(k+1); for(int i=0;i<=k;i++){ q[n++]=0; q[n++]=h[i]; } q[1]=0; q[2]=n;
    int f=(int)syscall(NR(5),"/tmp/bt_cover.new",0x301,0644),got=0,ok=0; if(f<0) return 0; for(int z=0;z<2000;z++){ int r=obex(q,n); if(r<0){ bip_end(); break; } if(ob[0]!=0x90&&ob[0]!=0xa0) break; int bad=0; for(int i=3,l;i<r&&hdr(ob+i,r-i,&l);i+=l) if(ob[i]==0x48||ob[i]==0x49){ if(l>3&&wr_(f,ob+i+3,l-3)!=l-3) bad=1; got+=l-3; } if(bad||got>600000){ bip_end(); break; } if(ob[0]==0xa0){ ok=got>100; break; } n=c; q[1]=0; q[2]=n; }
    cl_(f); LG("AVS cover %s: %d bytes ok %d\n",h,got,ok); if(ok) ok=syscall(NR(38),"/tmp/bt_cover.new","/tmp/bt_cover.jpg")==0; else syscall(NR(10),"/tmp/bt_cover.new"); return ok; }
/* the picture as the player wants it: 208 x 208 pixels. The converter is a program of its own, a broken picture cannot harm the daemon */
static int convert(void){ static char*const av[]={"/usr/bin/wallconv","-c","/tmp/bt_cover.jpg","/tmp/bt_cover.tmp","208",0},*const ev[]={"PATH=/bin:/usr/bin",0}; long p=syscall(NR(2)); if(p==0){ int n=(int)syscall(NR(5),"/dev/null",2,0); for(int i=0;i<3;i++) syscall(NR(63),n,i); for(int i=3;i<256;i++) syscall(NR(6),i); syscall(NR(34),10); syscall(NR(11),av[0],av,ev); syscall(NR(1),127); } if(p<0) return 0; int st_=-1; for(int i=0;i<150;i++){ long r=syscall(NR(114),p,&st_,1,0); if(r==p) break; if(r<0){ st_=-1; break; } if(i==149){ syscall(NR(37),p,9); syscall(NR(114),p,&st_,0,0); st_=-1; } usleep(40000); }
    syscall(NR(10),"/tmp/bt_cover.jpg"); LG("AVS convert %x\n",st_); if(st_){ syscall(NR(10),"/tmp/bt_cover.tmp"); return 0; } return syscall(NR(38),"/tmp/bt_cover.tmp","/tmp/bt_cover.raw")==0; }
static void*cover_thr(void*x){ int gen=-1,psm=0,tries=0; u32 next=0; for(;;){ usleep(200000); lk(); int g=A.gen,on=A.fd>=0&&A.up&&caps>0; u8 ba[6]; memcpy(ba,A.ba,6); char h[16]; memcpy(h,hd,16); int need=*h&&strcmp(h,hd_done); ul();
        if(g!=gen){ gen=g; bip_end(); psm=0; tries=0; next=now()+700; } if(!on){ if(B.fd>=0) bip_end(); continue; }
        if(B.fd<0){ if(psm<0||tries>3||(int)(now()-next)<0) continue; tries++; next=now()+4000*tries; if(!psm){ int r=sdp_psm(ba); psm=r>0?r:r==0?-1:0; } if(psm<=0) continue; if(bip_open(ba,psm)){ tries=0; lk(); hd_done[0]=0; ul(); want_attr=1; poke(); } continue; }
        struct pfd p={B.fd,1,0}; if(poll_(&p,1,0)==1){ u8 t[64]; if((p.re&0x18)||rd_(B.fd,t,64)<=0){ bip_end(); next=now()+2000; continue; } }
        if(need){ int ok=bip_get(h)&&convert(); lk(); if(!strcmp(h,hd)){ memcpy(hd_done,h,16); cov=ok; cov_seq++; } else hd_done[0]=0; ul(); if(ok) publish(); } } return x; }
/* ---------------- the thread that asks ---------------- */
static void session(int fd,int own){ lk(); struct l2 s; u32 l=sizeof s; memset(&s,0,sizeof s); if(syscall(NR(171),fd,&s,&l)==0) memcpy(A.ba,s.ba,6); A.fd=fd; A.own=own; A.gen++; A.up=1; A.t0=now(); caps=0; ev_st=ev_tr=0; st=-1; dur=pos=0; stamp=now(); ti[0]=ar[0]=al[0]=hd[0]=hd_done[0]=0; cov=0; want_attr=want_stat=0; fn=an=0; ul(); LG("AVS session fd %d own %d\n",fd,own); poke(); }
static void*ask_thr(void*x){ int gen=-1,step=0,tries=0; u32 t=0,tp=0,ta=0; static u8 b[1200]; for(;;){ struct pfd p[3]={{wake[0],1,0},{ctl,1,0},{-1,1,0}}; lk(); if(A.own) p[2].fd=A.fd; ul(); poll_(p,3,step>=2||step==1?400:1000); u32 n=now(); if(p[0].re&1){ rd_(wake[0],b,64); }
        if(p[1].re&1){ int k=(int)rd_(ctl,b,31); if(k>0){ b[k]=0; const char*c=(const char*)b; int op=!strcmp(c,"play")?0x44:!strcmp(c,"pause")?0x46:!strcmp(c,"next")?0x4b:!strcmp(c,"prev")?0x4c:0; if(op&&A.fd>=0){ key(op); want_stat=1; ta=n+300; } } }
        if(p[2].re){ int k=(int)rd_(p[2].fd,b,sizeof b); if(k<=0){ int f; lk(); f=A.fd; if(A.own){ A.fd=-1; A.up=A.own=0; } else f=-1; ul(); if(f>=0) cl_(f); publish(); } else if(b[0]&2) seen(b,k,sizeof b); else if(k>=6){ b[0]|=2; b[3]=8; raw(b,k); } }
        /* the phone plays but nobody opened the control channel: do it */
        lk(); int mf=M.fd>=0&&A.fd<0&&!M.tried&&n-M.t>7000; u8 ba[6]; memcpy(ba,M.ba,6); if(mf) M.tried=1; ul(); if(mf){ int f=l2_open(ba,23,0); if(f>=0){ if(A.fd<0) session(f,1); else cl_(f); } }
        int g=A.gen; if(g!=gen){ gen=g; step=0; tries=0; t=n+400; } if(A.fd<0||!A.up){ step=0; continue; }
        if(step==0&&(int)(n-t)>=0){ u8 c=3; vend(1,0x10,&c,1); step=1; t=n+2500; }
        else if(step==1){ if(caps>0||(caps<0&&tries)||(!caps&&(int)(n-t)>=0&&++tries>2)){ if(caps<=0){ step=9; continue; } step=2; if(ev_st) q_ev(1); if(ev_tr) q_ev(2); q_attr(); q_stat(); tp=ta=n; } else if(caps<0||(int)(n-t)>=0){ step=0; tries++; caps=0; t=n+800; } }
        else if(step==2){ if(ev_st==2){ ev_st=1; q_ev(1); } if(ev_tr==2){ ev_tr=1; q_ev(2); } if(want_attr){ want_attr=0; q_attr(); } if((want_stat&&(int)(n-ta)>=0)||n-tp>(st==1?5000:10000)){ want_stat=0; tp=n; q_stat(); if(!ev_tr) q_attr(); } } } return x; }
static void start(void){ if(started) return; started=1; if(syscall(NR(328),wake,0x80080)<0) return; ctl=(int)syscall(NR(183),1,1|0x80000,0); struct{ u16 f; char p[108]; }s={1,"/tmp/bt_ctl"}; syscall(NR(10),s.p); if(ctl>=0&&syscall(NR(169),ctl,&s,2+12)<0){ cl_(ctl); ctl=-1; } unsigned long t; M.fd=M.fd?M.fd:-1; pthread_create(&t,0,ask_thr,0); pthread_create(&t,0,cover_thr,0); }
/* ---------------- what the daemon calls ---------------- */
static int kind(int f,const struct l2*c){ struct l2 s; u32 l=sizeof s; memset(&s,0,sizeof s); if(c) s=*c; else if(syscall(NR(171),f,&s,&l)<0) return 0; if(s.fam!=AF_BT) return 0; int ty=0,pr=0; l=4; syscall(NR(173),f,0xffff,0x1028,&pr,&l); (void)ty; if(pr!=0) return 0; return s.psm; }      /* protocol 0: L2CAP */
static volatile int pend=-1;      /* our daemon's own connect(), still under way */
static void media(int f){ lk(); if(M.fd<0){ struct l2 s; u32 l=sizeof s; memset(&s,0,sizeof s); syscall(NR(171),f,&s,&l); memcpy(M.ba,s.ba,6); M.fd=f; M.t=now(); M.tried=0; } ul(); }
static volatile int spare=-1;     /* another one came while the first is up; the daemon will close one of them */
static void control(int f){ int o=-1; lk(); if(A.fd>=0&&!A.own){ spare=f; ul(); return; } if(A.own&&A.fd>=0){ o=A.fd; A.fd=-1; A.own=0; } ul(); if(o>=0) cl_(o); session(f,0); }
int accept(int fd,void*a,void*l){ long r=syscall(NR(168),fd,a,l); if(r>=0){ int k=kind((int)r,0); if(k==23||k==25){ start(); if(k==23) control((int)r); else media((int)r); } } return (int)r; }
int connect(int fd,const void*a,u32 l){ long r=syscall(NR(170),fd,a,l); if(l>=14&&*(const u16*)a==AF_BT){ struct l2 c; memset(&c,0,sizeof c); memcpy(&c,a,l<sizeof c?l:sizeof c); int k=kind(fd,&c); if(k==23){ start(); pend=fd; } } return (int)r; }
long read(int fd,void*b,size_t n){ long r=rd_(fd,b,n); if(fd==pend&&r>0){ pend=-1; control(fd); } if(fd==A.fd&&!A.own&&r>0) r=seen(b,r,(long)n); return r; }
long write(int fd,const void*b,size_t n){ if(fd==pend){ pend=-1; control(fd); } if(fd==A.fd&&!A.own&&n>=3&&!(*(const u8*)b&2)) dlab=*(const u8*)b>>4; return wr_(fd,b,n); }
int close(int fd){ if(fd>=0){ if(fd==pend) pend=-1; int p=0; lk(); if(fd==spare) spare=-1; if(fd==A.fd&&!A.own){ A.fd=-1; A.up=0; p=1; if(spare>=0) p=2; } if(fd==M.fd) M.fd=-1; ul(); if(p==2){ int f=spare; spare=-1; session(f,0); } if(p){ publish(); poke(); } } return cl_(fd); }
__attribute__((constructor)) static void in(void){ M.fd=-1; syscall(NR(10),"/tmp/bt_np"); }
