/* The device: settings, light, lock, keys, sleep, sound volume, USB, the card, battery, memory. See sys.h. No drawing in here except for a few questions to the user. */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "song.h"
#include "back.h"
#include <pthread.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/mount.h>
#include <sys/mman.h>
#include "apps.h"
#define sys_toast toast
#define tc_idle touch_idle
static int uread(const char*p,char*b,int n){ *b=0; int f=k_open(p,0,0); if(f<0) return -1; int r=S3(4003,f,b,n-1); k_close(f); if(r<0) r=0; b[r]=0; return r; }
static int locked(void);
static struct{ int plug,usb,bt; } cn;
/* ---- settings ---- numbers, in a text file; written a moment after the last change */
#define SETF "/data/ap80_set"
static int V_[128]; static u32 set_t; static const struct{ u8 id; int v; } def[]={{13,50},{14,1},{15,30},{16,100},{17,30},{12,30},{8,1},{33,2},{41,1},{71,1},{72,87500},{74,1},{76,1},{84,1},{82,1},{69,1},{30,1},{6,1},{39,1}};
/* the first start without the old player: what was set in it stays. Its file is a block of numbers */
void old_import(void); static void set_import(void){ static u32 b[451]; int f=k_open("/data/user.ini",0,0); if(f<0) return; int n=k_read(f,b,1804); k_close(f); if(n<1804||b[0]!=255) return; static const struct{ u8 id; s16 at; } m[]={{5,8},{12,20},{13,24},{15,16},{14,980},{30,36},{11,620},{8,628},{6,612},{16,568},{17,572},{20,596},{21,588},{24,616},{26,592},{33,960},{34,912},{39,904},{41,928},{45,640},{48,952},{50,964},{57,996},{69,1116},{71,1124},{72,1128},{74,1136},{76,1144},{91,1768},{98,1796}}; for(int i=0;i<COUNT(m);i++) V_[m[i].id]=(int)b[m[i].at/4]; if(V_[8]>1||V_[8]<0) V_[8]=1; if(V_[72]<76000||V_[72]>108000) V_[72]=87500; if(V_[84]>4||V_[84]<0) V_[84]=1; V_[57]=0;
    V_[5]=V_[5]>1; V_[3]=1; old_import(); }
static void set_load(void){ for(int i=0;i<COUNT(def);i++) V_[def[i].id]=def[i].v; static char b[4096]; if(slurp(SETF,b,4096)<=0){ set_import(); set_t=msnow()|1; return; } for(char*p=b;p&&*p;){ int k,v; if(sscanf(p,"%d %d",&k,&v)==2&&k>=0&&k<128) V_[k]=v; p=strchr(p,'\n'); if(p) p++; } }
static void set_save(int now){ if(!set_t||(!now&&(int)(msnow()-set_t)<1500)) return; set_t=0; char b[2048]; int n=0; for(int i=0;i<128;i++) if(V_[i]) n+=snprintf(b+n,2048-n,"%d %d\n",i,V_[i]); else for(int k=0;k<COUNT(def);k++) if(def[k].id==i) n+=snprintf(b+n,2048-n,"%d 0\n",i); if(spit(SETF,b,n)<0) set_t=msnow()|1; }
int gset(int id){ return id>=0&&id<128?V_[id]:0; } static void set_did(int id); void sset(int id,int v){ if(id<0||id>127||V_[id]==v) return; V_[id]=v; set_t=msnow()|1; set_did(id); }
/* ---- texts ---- */
void u8cut(char*s,int max){ int n=strlen(s); if(n<=max) return; n=max; while(n&&((u8)s[n]&0xc0)==0x80) n--; s[n]=0; }
void fsize(char*o,i64 n){ if(n<1024) sprintf(o,"%d B",(int)n); else if(n<1<<20) sprintf(o,"%d.%d KB",(int)(n>>10),(int)((n&1023)*10>>10)); else if(n<1LL<<30) sprintf(o,"%d.%d MB",(int)(n>>20),(int)((n&((1<<20)-1))*10>>20)); else sprintf(o,"%d.%02d GB",(int)(n>>30),(int)((n&((1LL<<30)-1))*100>>30)); }
void s_cmd(const char*c){ char b[1600]; int n=snprintf(b,sizeof b,"%s",c); while(n&&b[n-1]==' ') n--; int bg=n&&b[n-1]=='&'; if(bg) n--; b[n]=0; const char*const v[]={"/bin/sh","-c",b,0}; if(bg) run_go(v); else run_wait(v); }
/* ---- files ---- */
#define E_NOENT 2
#define E_IO 5
#define E_EXIST 17
#define E_XDEV 18
#define E_NOSPC 28
#define E_CANCEL 1000
#define E_SELF 1001
#define E_VERIFY 1002
static int k_rmdir(const char*p){ return S1(4040,p); }
static int k_mkdir(const char*p){ return S2(4039,p,0777); }
#define PMAX 1024
#define INT "/data/files"
static int sd_present(void){ static struct kst a,b; return k_stat("/mnt",&a)==0&&k_stat(SD,&b)==0&&a.dev!=b.dev; }
static int freespace(const char*p,u64*fr,u64*tot){ struct kfs f; if(S3(4255,p,sizeof f,&f)<0) return -1; *fr=f.bavail*(f.bsize); *tot=f.blocks*(f.frsize?f.frsize:f.bsize); return 0; }
static int under(const char*p,const char*root){ int n=strlen(root); return !strncmp(p,root,n)&&(p[n]==0||p[n]=='/'); }
static int writable(const char*dir){ return under(dir,SD)||under(dir,INT); }
static const char*errstr(int e){ static char b[48]; switch(e<0?-e:e){
    case E_NOENT: return T("文件不存在或存储卡已拔出","Not found, or card removed"); case E_IO: case 6: case 19: return T("读写错误，存储卡可能已拔出","I/O error, card may be removed");
    case E_NOSPC: return T("空间不足","Not enough space"); case 30: return T("存储为只读","Storage is read-only"); case 13: case 1: return T("没有权限","Permission denied"); case 27: return T("文件超过 4GB，存储卡格式不支持","File over 4 GB is not supported by this card");
    case 22: return T("名称含有不支持的字符","Name not allowed"); case 36: return T("名称太长","Name too long"); case E_EXIST: return T("已有同名项目","Name already exists"); case E_SELF: return T("不能放进它自己里面","Cannot put a folder into itself"); case E_VERIFY: return T("写入后校验失败","Verification failed"); case 39: return T("文件夹不是空的","Folder not empty"); case 12: return T("内存不足","Out of memory"); }
    snprintf(b,sizeof b,T("错误 %d","Error %d"),e<0?-e:e); return b; }
/* ================= worker ================= */
enum{ J_COPY,J_MOVE,J_DEL };
enum{ A_NONE,A_OVER,A_SKIP,A_BOTH,A_STOP };
static struct{ volatile int run,done,cancel,ask,ans,err; int all; int op,n; char**src; char dst[PMAX]; volatile u64 cur,tot; volatile int nf,ntot,skipped; volatile int scanning; char name[260]; char errname[260]; } job;
static const char*base(const char*p){ const char*s=strrchr(p,'/'); return s?s+1:p; }
static void setname(const char*p){ strncpy(job.name,base(p),259); job.name[259]=0; }
static int fail(const char*p,int e){ if(!job.err){ strncpy(job.errname,base(p),259); job.err=e<0?-e:e; } return e<0?e:-e; }
static u8 dbuf[64*1024] __attribute__((aligned(64)));
/* read a whole directory: names packed after each other, type byte first; caller frees */
static int listdir(const char*p,char**out,int*cnt){ int f=k_open(p,0200000,0); if(f<0) return f; int cap=8192,len=0,c=0; char*o=malloc(cap); u8*buf=malloc(8192); int r=0; if(!o||!buf){ free(o); free(buf); k_close(f); return -12; }
    while((r=S3(4219,f,buf,8192))>0){ for(int i=0;i<r;){ u8*d=buf+i; i+=*(unsigned short*)(d+16); const char*nm=(char*)d+19; if(nm[0]=='.'&&(!nm[1]||(nm[1]=='.'&&!nm[2]))) continue; int l=strlen(nm)+2;
            if(len+l>cap){ cap*=2; char*q=realloc(o,cap); if(!q){ r=-12; goto out; } o=q; } o[len]=d[18]; memcpy(o+len+1,nm,l-1); len+=l; c++; } }
out: free(buf); k_close(f); if(r<0){ free(o); return r; } *out=o; *cnt=c; return 0; }
static int join(char*o,const char*a,const char*b){ return snprintf(o,PMAX,"%s/%s",a,b)>=PMAX?-36:0; }
static int scan(const char*p,int depth){ struct kst s; int r=k_lstat(p,&s); if(r<0) return r; job.ntot++; if(ISREG(s.mode)) job.tot+=s.size; if(!ISDIR(s.mode)) return 0; if(depth>40) return -36; if(job.cancel) return -E_CANCEL;
    char*l; int c; if((r=listdir(p,&l,&c))<0) return r; char*q=malloc(PMAX); if(!q){ free(l); return -12; } char*n=l; for(;c-->0&&r>=0;n+=strlen(n+1)+2) if(!(r=join(q,p,n+1))) r=scan(q,depth+1); free(q); free(l); return r; }
static int del(const char*p,int depth,int count){ struct kst s; int r=k_lstat(p,&s); if(r<0) return fail(p,r); if(job.cancel) return -E_CANCEL; if(count) setname(p);
    if(!ISDIR(s.mode)){ if((r=k_unlink(p))<0) return fail(p,r); if(count){ job.nf++; job.cur+=ISREG(s.mode)?s.size:0; } return 0; }
    if(depth>40) return fail(p,-36); char*l; int c; if((r=listdir(p,&l,&c))<0) return fail(p,r); char*q=malloc(PMAX); if(!q){ free(l); return fail(p,-12); } char*n=l;
    for(;c-->0&&r>=0;n+=strlen(n+1)+2) if(!(r=join(q,p,n+1))) r=del(q,depth+1,count); free(q); free(l); if(r<0) return r; if((r=k_rmdir(p))<0) return fail(p,r); if(count) job.nf++; return 0; }
static u8 cbuf[128*1024] __attribute__((aligned(4096)));
/* write to a temporary name first, so an interrupted copy never leaves a half file under the real name */
static int cpfile(const char*a,const char*b,const struct kst*s){ static char tmp[PMAX]; strcpy(tmp,b); char*sl=strrchr(tmp,'/'); if(sl-tmp>PMAX-16) return fail(b,-36); strcpy(sl+1,".fmcopy.tmp");
    int i=k_open(a,0,0); if(i<0) return fail(a,i); k_unlink(tmp); int o=k_open(tmp,1|0x100|0x200,0666); if(o<0){ k_close(i); return fail(b,o); }
    i64 done=0; int r=0,since=0; for(;;){ if(job.cancel){ r=-E_CANCEL; break; } int n=S3(4003,i,cbuf,sizeof cbuf); if(n<0){ r=fail(a,n); break; } if(!n) break;
        for(int w=0;w<n;){ int k=S3(4004,o,cbuf+w,n-w); if(k<=0){ r=fail(b,k?k:-E_IO); break; } w+=k; } if(r) break; done+=n; job.cur+=n; if((since+=n)>=4<<20){ since=0; if((r=S1(4152,o))<0){ fail(b,r); break; } } }
    if(!r&&(r=S1(4118,o))<0) fail(b,r); long t[4]={s->at,0,s->mt,0}; if(!r) rsc(4316,o,0,(long)t,0,0,0); int c=k_close(o); if(!r&&c<0) r=fail(b,c); k_close(i);
    struct kst v; if(!r&&(k_stat(tmp,&v)<0||v.size!=done||done!=s->size)) r=fail(b,-E_VERIFY); if(!r&&(r=k_rename(tmp,b))<0) fail(b,r); if(r<0){ k_unlink(tmp); if(r!=-E_CANCEL&&!job.err) fail(b,r); } return r<0?r:0; }
static void uniq(char*o,const char*dir,const char*nm){ struct kst s; const char*dot=strrchr(nm,'.'); int l=dot&&dot!=nm?dot-nm:(int)strlen(nm); for(int i=1;i<1000;i++){ snprintf(o,PMAX,"%s/%.*s (%d)%s",dir,l,nm,i,nm+l); if(k_lstat(o,&s)<0) return; } }
static int ask(const char*p){ if(job.all) return job.all; setname(p); job.ans=0; job.ask=1; while(!job.ans&&!job.cancel) nap(15); job.ask=0; if(job.cancel) return A_STOP; int a=job.ans; if(a&16){ a&=15; job.all=a; } return a; }
static int same(const struct kst*a,const struct kst*b){ return a->dev==b->dev&&a->ino==b->ino; }
/* copy or move one item to an exact target path. returns 0, 1 = something was skipped, <0 error */
static int put(const char*a,const char*b0,int move,int depth){ struct kst s,d; char*b=malloc(PMAX); int r; if(!b) return fail(a,-12); strcpy(b,b0); if((r=k_lstat(a,&s))<0){ fail(a,r); goto e; } if(job.cancel){ r=-E_CANCEL; goto e; } if(depth>40){ r=fail(a,-36); goto e; } setname(a);
    int ex=k_lstat(b,&d)==0,over=0;
    if(ex&&same(&s,&d)&&ISDIR(s.mode)==ISDIR(d.mode)&&depth==0){ if(move){ r=0; goto e; } char dir[PMAX]; strcpy(dir,b); *strrchr(dir,'/')=0; uniq(b,dir,base(a)); ex=0; }
    if(ex&&!(ISDIR(s.mode)&&ISDIR(d.mode))){ int k=ask(b); if(k==A_STOP){ job.cancel=1; r=-E_CANCEL; goto e; } if(k==A_SKIP){ job.skipped++; r=1; goto e; } if(k==A_BOTH||ISDIR(d.mode)||ISDIR(s.mode)){ char*dir=malloc(PMAX); if(!dir){ r=fail(a,-12); goto e; } strcpy(dir,b); *strrchr(dir,'/')=0; uniq(b,dir,base(a)); free(dir); ex=0; } else over=1; setname(a); }
    if(move&&(!ex||over)){ r=k_rename(a,b); if(r==0){ job.nf++; if(ISREG(s.mode)) job.cur+=s.size; goto e; } if(r!=-E_XDEV){ fail(a,r); goto e; } }
    if(ISDIR(s.mode)){ if(!ex&&(r=k_mkdir(b))<0){ fail(b,r); goto e; } char*l; int c,sk=0; if((r=listdir(a,&l,&c))<0){ fail(a,r); goto e; } char*q=malloc(PMAX),*w=malloc(PMAX),*n=l; if(!q||!w) r=fail(a,-12);
        for(;c-->0&&r>=0;n+=strlen(n+1)+2){ if(join(q,a,n+1)||join(w,b,n+1)) r=fail(a,-36); else r=put(q,w,move,depth+1); if(r==1) sk=1; } free(q); free(w); free(l); if(r<0) goto e; job.nf++; r=sk; if(move&&!sk&&(r=k_rmdir(a))<0) fail(a,r); goto e; }
    if(ISREG(s.mode)){ r=cpfile(a,b,&s); if(!r){ job.nf++; if(move&&(r=k_unlink(a))<0) fail(a,r); } goto e; }
    job.skipped++; r=1;   /* links, devices */
e:  free(b); return r; }
static void*worker(void*x){ int tid=S1(4222,0); S3(4097,0,tid,10); S3(4314,1,tid,2<<13|7); int r=0; job.scanning=1; for(int i=0;i<job.n&&r>=0;i++){ r=scan(job.src[i],0); if(r<0&&r!=-E_CANCEL) fail(job.src[i],r); } job.scanning=0;
    if(r>=0&&job.op==J_COPY){ u64 fr,tt; if(!freespace(job.dst,&fr,&tt)&&fr<job.tot+(under(job.dst,INT)?4u<<20:1u<<20)) r=fail(job.src[0],-E_NOSPC); }
    if(r>=0&&job.op==J_MOVE){ struct kst a,b; u64 fr,tt; if(!k_stat(job.src[0],&a)&&!k_stat(job.dst,&b)&&a.dev!=b.dev&&!freespace(job.dst,&fr,&tt)&&fr<job.tot+(under(job.dst,INT)?4u<<20:1u<<20)) r=fail(job.src[0],-E_NOSPC); }
    for(int i=0;i<job.n&&r>=0&&!job.cancel;i++){ if(job.op==J_DEL) r=del(job.src[i],0,1); else if(under(job.dst,job.src[i])) r=fail(job.src[i],-E_SELF); else { static char q[PMAX]; if(join(q,job.dst,base(job.src[i]))) r=fail(job.src[i],-36); else r=put(job.src[i],q,job.op==J_MOVE,0); } }
    S1(4036,0); job.done=1; return 0; }
static int cmpn(const char*a,const char*b){ for(;;){ u8 x=*a,y=*b; if(x>='0'&&x<='9'&&y>='0'&&y<='9'){ while(*a=='0')a++; while(*b=='0')b++; int i=0,j=0; while(a[i]>='0'&&a[i]<='9')i++; while(b[j]>='0'&&b[j]<='9')j++; if(i!=j) return i-j; int r=memcmp(a,b,i); if(r) return r; a+=i; b+=j; continue; } if(x>='A'&&x<='Z')x+=32; if(y>='A'&&y<='Z')y+=32; if(x!=y) return x-y; if(!x) return 0; a++; b++; } }
/* asking the card for size and date takes time: a few per frame, the rest appears a moment later */
static struct{ int ok; u64 f,t; } FS[2]; static volatile int fs_run,fs_ver; static int fs_seen;   /* 0 card, 1 internal; ok: 0 not known yet, 1, -1 */
static void*fs_thr(void*x){ do{ fs_run=1; for(int i=0;i<2;i++){ u64 f,t; int k=i||sd_present()?freespace(i?"/data":SD,&f,&t):-1; if(!k){ FS[i].f=f; FS[i].t=t; } __sync_synchronize(); FS[i].ok=k?-1:1; } fs_ver++; }while(!__sync_bool_compare_and_swap(&fs_run,1,0)); return 0; }
static void fs_ask(void){ if(__sync_val_compare_and_swap(&fs_run,1,2)) return; fs_run=1; pthread_t th; if(pthread_create(&th,0,fs_thr,0)) fs_run=0; else pthread_detach(th); }
static int uwrite(const char*p,const char*s){ int f=k_open(p,1,0); if(f<0) return f; int n=strlen(s),r=k_write(f,s,n); k_close(f); return r==n?0:-1; }
/* ---- the card ---- it comes and goes; the kernel tells by a directory. Mounted by a script, because that can take a while */
static int sd_run,sd_try,sd_away,sd_hold; static u32 sd_t; int sd_gen; static int sd_block(void){ struct kst s; return k_stat("/sys/block/mmcblk0",&s)>=0; } static void scan_stop(void);
static void sd_pass(u32 n){ static u32 t; static int was,gone; if(sd_run){ if(run_alive(sd_run)) return; sd_run=0; } if((int)(n-t)<600) return; t=n; int is=sd_present(),blk=sd_block(); if(is&&!blk&&!scr_sim){ if(++gone>1){ gone=0; song_away(); player_shut(); scan_stop(); umount2(SD,MNT_DETACH); is=0; ui_dirty(); } } else gone=0; if(!blk) sd_try=0; if(is!=was){ was=is; if(is){ sd_gen++; sd_try=0; song_again(); } ui_dirty(); }
    if(!is&&blk&&!sd_hold&&sd_try<4&&(!sd_try||(int)(n-sd_t)>1500*sd_try)){ sd_try++; sd_t=n; static const char*const v[]={"/usr/bin/sdctl","mount",0}; sd_run=run_go(v); if(sd_try==4) toast(T("无法读取 SD 卡","The SD card cannot be read")); } }
int sd_there(void){ return sd_present(); } int sd_wait(void){ return sd_run||(sd_block()&&!sd_present()&&sd_try<4&&!sd_hold); }
/* ---- light ---- a thread of its own changes it smoothly; the level goes from 0 to 1 */
#define BLP "/sys/class/backlight/pwm-backlight.0/brightness"
static volatile float bl_lv,bl_to; static volatile int bl_ms=300,bl_full=134; static pthread_mutex_t bl_m=PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t bl_c=PTHREAD_COND_INITIALIZER;
static void bl_put(void){ static int raw=-1; float x=bl_lv; int v=x>=1?bl_full:x<=0?0:(int)(bl_full*x*__builtin_sqrtf(x)+.5f); if(x>0&&v<1) v=1; if(v==raw) return; char b[16]; snprintf(b,16,"%d",v); if(uwrite(BLP,b)>=0||scr_sim) raw=v; }
static void*bl_thr(void*x){ for(;;){ pthread_mutex_lock(&bl_m); while(bl_lv==bl_to) pthread_cond_wait(&bl_c,&bl_m); pthread_mutex_unlock(&bl_m); u32 t0=msnow(); float a=bl_lv,b=bl_to; int ms=bl_ms; for(;;){ if(bl_to!=b){ a=bl_lv; b=bl_to; ms=bl_ms; t0=msnow(); } int d=(int)(msnow()-t0); if(d>=ms){ bl_lv=b; bl_put(); break; } float q=(float)d/ms; q=q*q*(3-2*q); bl_lv=a+(b-a)*q; bl_put(); nap(8); } } return 0; }
static void bl_go(float to,int ms){ pthread_mutex_lock(&bl_m); bl_ms=ms<1?1:ms; bl_to=to; pthread_cond_signal(&bl_c); pthread_mutex_unlock(&bl_m); }
static void bl_level(void){ int v=CLAMP(gset(13),1,100); bl_full=(int)(v*2.41f)+14; if(bl_lv==1&&bl_to==1) bl_put(); }
/* ---- screen and lock ---- */
static int lit=1,lk_on; static u32 idle_t,dark_t,wake_t; static int dim_on; int s_screen(void){ return lit; } static int locked(void){ return lk_on; } int s_locked(void){ return lk_on; } void s_unlock(void){ lk_on=0; ui_dirty(); }
void s_awake(void){ idle_t=msnow(); if(dim_on&&lit){ dim_on=0; bl_go(1,200); } }
static const short al_s[6]={30,60,300,600,900,1800};
static void scr_off(int ms){ if(!lit) return; if(bl_lv>0){ bl_go(0,ms); for(int i=0;i<60&&bl_lv>0;i++) nap(8); } lit=0; dark_t=msnow()|1; dim_on=0; if(lockbg()) lk_on=1; scr_power(0); }
static void scr_on(void){ if(lit) return; scr_power(1); lit=1; wake_t=msnow(); idle_t=wake_t; ui_dirty(); }
/* the first pictures are there: light */
static void light_pass(u32 n){ static int was=1; static int fl; if(!lit){ was=0; fl=fb_flips; return; } if(!was){ if(fb_flips-fl<2&&(int)(n-wake_t)<400){ ui_dirty(); return; } if((int)(n-wake_t)<70) return; was=1; bl_go(1,320); } int s=gset(14)?gset(15)*1000:0; struct page*p=nav_top(); if(s<=0||(p&&p->c->flags&PF_GUIDE)||touching){ if(dim_on){ dim_on=0; bl_go(1,200); } return; } int d=(int)(n-idle_t); if(d>=s) scr_off(420); else if(d>=s*9/10){ if(!dim_on){ dim_on=1; bl_go(.42f,700); } } else if(dim_on){ dim_on=0; bl_go(1,200); } }
/* ---- sound ---- */
int vol_shown; int vol_max(void){ int m=gset(16); return m<2?100:m>100?100:m; } int vol_get(void){ return CLAMP(gset(17),0,vol_max()); } void vol_set(int v){ v=CLAMP(v,0,vol_max()); if(v!=gset(17)) sset(17,v); }
int lineout(void){ return gset(45); } void lineout_set(int on){ sset(45,on); }
/* what a changed setting means for the device */
static void rem_put(void); static void usb_want(void); static void set_did(int id){ switch(id){ case 13: bl_level(); break; case 16: case 17: case 20: case 21: case 45: snd_volume(); break; case 24: case 57: snd_eq(); break; case 33: snd_filter(); break; case 48: apd("rg %d",gset(48)); break; case 50: apd("soft %d",gset(50)!=0); break; case 76: apd("rsens %d",gset(76)!=0); break; case 39: rem_put(); break; case 8: usb_want(); break; case 5: ui_lang(); break; } ui_dirty(); }
/* the buttons on the cable of the headphones */
static void rem_put(void){ s_cmd(gset(39)?"for f in $(find /sys/devices/platform -name earpods_adc_sw); do echo on >$f; done 2>/dev/null &":"for f in $(find /sys/devices/platform -name earpods_adc_sw); do echo off >$f; done 2>/dev/null &"); }
/* headphones pulled out: the music stops */
static int hp=-1; int s_headset(void){ return hp; } static void hp_pass(u32 n){ static u32 t; if((int)(n-t)<250) return; t=n; char b[8]; int v=uread("/sys/class/switch/headset/state",b,8)<0?-1:atoi(b)!=0; if(v==hp) return; if(hp>0&&!v&&!lineout()&&!bt_out()){ if(N.play&&!N.bt) song_pause(); } hp=v; ui_dirty(); }
/* ---- task numbers ---- */
#define TKP 48
#define TKH 61
static struct{ int total,free,cach,buf,shm,anon,cpu,n,hn,all; u8 h[TKH]; struct{ int pid,kb; char nm[20]; } p[TKP]; u64 c0,c1; u32 t,tp; } TK;
static int rdfile(const char*p,char*b,int n){ int f=k_open(p,0,0); if(f<0) return -1; int k=S3(4003,f,b,n-1); k_close(f); if(k<0) k=0; b[k]=0; return k; }
static int mi_get(const char*b,const char*k){ const char*q=strstr(b,k); return q?atoi(q+strlen(k)):0; }
static void tk_mem(void){ char b[2048]; if(rdfile("/proc/meminfo",b,sizeof b)>0){ TK.total=mi_get(b,"MemTotal:"); TK.free=mi_get(b,"MemFree:"); TK.buf=mi_get(b,"Buffers:"); TK.cach=mi_get(b,"\nCached:"); TK.shm=mi_get(b,"Shmem:"); TK.anon=mi_get(b,"AnonPages:"); }
    if(rdfile("/proc/stat",b,sizeof b)>0){ unsigned v[8]={0}; sscanf(b,"cpu %u %u %u %u %u %u %u %u",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7); u64 a=0; for(int i=0;i<8;i++) a+=v[i]; u64 id=v[3]+v[4]; if(TK.c1&&a>TK.c1) TK.cpu=(int)(100-(id-TK.c0)*100/(a-TK.c1)); TK.c0=id; TK.c1=a; } }
static int tk_used(void){ int u=TK.total-TK.free-TK.buf-TK.cach+TK.shm; return u<0?0:u; }
static int tk_pc(int kb){ return TK.total>0?(int)(((i64)kb*1000/TK.total+5)/10):0; }
static void tk_note(void){ if(TK.hn==TKH){ memmove(TK.h,TK.h+1,TKH-1); TK.hn--; } TK.h[TK.hn++]=TK.total>0?(u8)((i64)tk_used()*200/TK.total):0; }
static void tk_procs(void){ char*l; int c; if(listdir("/proc",&l,&c)<0) return; TK.n=TK.all=0; char*n=l; for(int i=0;i<c;i++,n+=strlen(n+1)+2){ const char*s=n+1; if(*s<'0'||*s>'9') continue; TK.all++; char p[40],b[300]; snprintf(p,40,"/proc/%s/statm",s); if(rdfile(p,b,64)<=0) continue; int sz=0,rs=0; sscanf(b,"%d %d",&sz,&rs); if(rs<=0) continue;
        snprintf(p,40,"/proc/%s/stat",s); if(rdfile(p,b,300)<=0) continue; char*a=strchr(b,'('),*z=strrchr(b,')'); if(!a||!z) continue; *z=0; int kb=rs*4,k=TK.n; if(k==TKP){ if(kb<=TK.p[k-1].kb) continue; k--; } else TK.n++; while(k>0&&TK.p[k-1].kb<kb){ TK.p[k]=TK.p[k-1]; k--; } TK.p[k].pid=atoi(s); TK.p[k].kb=kb; snprintf(TK.p[k].nm,20,"%s",a+1); } free(l); }
static const char*tk_name(const char*n){ static const char*const m[][3]={{"ap80","界面","Interface"},{"apd","播放服务","Playback service"},{"apbt","蓝牙服务","Bluetooth"},{"wallconv","图片处理","Pictures"},{"init","系统启动","System start"},{"mdev","设备管理","Device manager"},{"hciattach","蓝牙驱动","Bluetooth driver"},{"sh","命令行","Shell"},{"syslogd","系统日志","System log"},{"klogd","内核日志","Kernel log"},{"getty","登录终端","Login terminal"},{"usbdebug.sh","串口调试","Serial console"}}; for(u32 i=0;i<sizeof m/sizeof m[0];i++) if(!strcmp(n,m[i][0])) return zh?m[i][1]:m[i][2]; return n; }
/* ---- memory ---- */
enum{ MM_MIN=2048,MM_FREE=10240,MM_IDLE=6144,MM_CODE=5120 };
static int mm_put(const char*p,int v){ char b[16]; int f=k_open(p,1,0); if(f<0) return 0; int n=snprintf(b,16,"%d\n",v),r=S3(4004,f,b,n); k_close(f); return r==n; }
static void mm_pass(void){ static u32 t; static int set=-1,first=1,was; u32 n=msnow(); int pl=AP.st==1; if(!first&&(int)(n-t)<4000&&pl==was) return; t=n;
    if(first){ first=0; mm_put("/proc/self/oom_score_adj",-800); mm_put("/proc/sys/vm/min_free_kbytes",MM_MIN); }
    was=pl;
    char b[2048]; if(rdfile("/proc/meminfo",b,sizeof b)<=0) return; int fr=mi_get(b,"MemFree:"),file=mi_get(b,"Buffers:")+mi_get(b,"\nCached:")-mi_get(b,"Shmem:"),map=mi_get(b,"Mapped:");
    /* pages in use as program code are left alone, and a little for the files being read */
    int keep=map>MM_CODE?map:MM_CODE,want=pl||cn.usb||cn.bt?MM_FREE:MM_IDLE,x=fr+file-keep-1024; if(want>x) want=x; int e=want-MM_MIN; e=e<0?0:e&~511; if(set>=0&&e>set-1024&&e<set+1024&&(e||!set)) return;
    if(mm_put("/proc/sys/vm/extra_free_kbytes",e)) set=e; else set=e; }
/* programs in the background stay as long as there is room */
static void bg_pass(u32 n){ static u32 t; static int k; if((int)(n-t)<2000) return; t=n; if(!task_n()){ k=0; return; } char b[2048]; if(rdfile("/proc/meminfo",b,sizeof b)<=0) return; int a=mi_get(b,"MemFree:")+mi_get(b,"Buffers:")+mi_get(b,"\nCached:")-mi_get(b,"Shmem:")-mi_get(b,"Mapped:"); if(a>=6000){ k=0; return; } if(++k>1){ k=0; task_trim(); } }
/* before the cable's other side is told anything: give back what is not needed */
static void mm_plug(void){ mm_put("/proc/sys/vm/drop_caches",1); }

/* ---- search for music and books ---- the service program does it, in a process of its own */
int scan_gen; static int sc_pid,sc_want; static u32 sc_t; int scan_run(void){ return sc_pid?1:0; } static void scan_stop(void){ if(sc_pid&&run_alive(sc_pid)) S2(4037,sc_pid,15); sc_want=0; }
void scan_go(int type){ (void)type; if(sc_pid||!sd_present()) return; k_unlink("/tmp/scan.st"); static const char*const v[]={"/usr/bin/apd","-m",SD,0}; sc_pid=run_go(v); if(sc_pid<0) sc_pid=0; sc_want=0; ui_dirty(); }
/* A card that holds as much as after the last search is not searched again: used and total size are kept in a file. Asking the card can take a while, so a thread does it */
#define FPF "/data/.scan_fp"
static volatile int fp_st; static u64 fp_v[2];          /* 1 asking, 2 known, 3 no answer */
static void*fp_thr(void*x){ u64 f=0,t=0; int r=sd_present()?freespace(SD,&f,&t):-1; fp_v[0]=t-f; fp_v[1]=t; __sync_synchronize(); fp_st=r?3:2; return 0; }
static void fp_ask(void){ if(fp_st==1) return; fp_st=1; if(spawn(fp_thr,0)) fp_st=3; } static int fp_save;
static int fp_same(void){ u64 o[2]={0,0}; int f=k_open(FPF,0,0); if(f<0) return 0; int r=k_read(f,o,16); k_close(f); return r==16&&o[0]==fp_v[0]&&o[1]==fp_v[1]; }
static void scan_pass(u32 n){ static int g; if(sc_pid&&!run_alive(sc_pid)){ sc_pid=0; char b[60]; int ok=slurp("/tmp/scan.st",b,60)>0&&!strncmp(b,"done",4); lib_load(); scan_gen++; ui_dirty(); if(ok){ fp_save=1; fp_ask(); } } if(fp_save&&fp_st>1){ if(fp_st==2) spit(FPF,(char*)fp_v,16); fp_save=0; fp_st=0; }
    if(g!=sd_gen){ g=sd_gen; sc_want=1; sc_t=n; } if(!sc_want||sc_pid||fp_save||booting_()||cn.usb==C_DISK) return; if(!sd_present()){ sc_want=0; return; } if(sc_want==1&&(int)(n-sc_t)>1800){ sc_want=2; fp_st=0; fp_ask(); } if(sc_want==2&&fp_st>1){ int go=fp_st==2&&(!fp_same()||!lib_n()); sc_want=0; fp_st=0; if(go) scan_go(1); } }
static struct{ int ok; char v[24]; } UP;        /* ok: 0 no package, 1 no name of a version in it, 2 */
static int up_rd(int f,u32 at,void*b,int n){ return S3(4019,f,at,0)==(int)at&&S3(4003,f,b,n)==n; }
static void up_look(void){ memset(&UP,0,sizeof UP); if(!sd_present()) return; static const char*const nm[2]={SD "/update.upt",SD "/ap80.upt"}; int f=-1; for(int i=0;i<2&&f<0;i++) f=k_open(nm[i],0,0); if(f<0) return; u8*b=malloc(2048); u32 dir=0,sys=0,ver=0,vl=0;
    if(b&&up_rd(f,16*2048,b,2048)&&!memcmp(b,"\1CD001",6)){ memcpy(&dir,b+158,4); if(dir<1000&&up_rd(f,dir*2048,b,2048)) for(int o=0;o<2000&&b[o];o+=b[o]){ char n[16]; int l=b[o+32]; if(l>15) l=15; for(int k=0;k<l;k++) n[k]=b[o+33+k]>='A'&&b[o+33+k]<='Z'?b[o+33+k]+32:b[o+33+k]; n[l]=0; u32 e,z; memcpy(&e,b+o+2,4); memcpy(&z,b+o+10,4); if(!strncmp(n,"system.ubi",10)) sys=z; if(!strncmp(n,"modver.txt",10)){ ver=e; vl=z; } } }
    if(sys>1<<20){ UP.ok=1; if(ver&&vl&&up_rd(f,ver*2048,b,2048)){ u32 k=0; while(k<vl&&k<20&&b[k]>32&&b[k]<127){ UP.v[k]=b[k]; k++; } UP.v[k]=0; if(k>2) UP.ok=2; } } free(b); k_close(f); }
/* ---- storage ---- */
enum{ SK_MUS,SK_PIC,SK_BOOK,SK_OTH,SKN };
static const u32 sk_c[SKN]={0x3e91ff,0xa974ff,0xff5c93,0xffb340};
static struct{ volatile int st; u64 b[SKN]; u32 at; } SU[2];      /* 0 card, 1 internal; st: 0 not counted, 1 counting, 2 done */
static volatile int su_run,su_stop,su_ver; static int su_seen;
static int su_kind(const char*n){ const char*d=strrchr(n,'.'); if(!d||d==n) return SK_OTH; char e[8]; int i=0; for(d++;d[i];i++){ if(i>5) return SK_OTH; e[i]=d[i]>='A'&&d[i]<='Z'?d[i]|32:d[i]; } e[i]=0; static const char*const x[]={"mp3","flac","wav","ape","m4a","aac","ogg","opus","dsf","dff","dsd","iso","wma","aif","aiff","wv","tta","mp2","amr","mqa","caf","mka","tak","m4b","","jpg","jpeg","png","bmp","gif","webp","tif","tiff","","txt","epub","pdf","mobi","azw3","umd",""}; int k=0; for(u32 j=0;j<sizeof x/4;j++){ if(!*x[j]) k++; else if(!strcmp(x[j],e)) return k; } return SK_OTH; }
static void su_dir(int w,char*p,int n,int depth){ if(depth>16||su_stop) return; int f=k_open(p,0200000,0); if(f<0) return; u8*b=malloc(4096); int r; u32 t=msnow();
    while(b&&!su_stop&&(r=S3(4219,f,b,4096))>0) for(int i=0;i<r&&!su_stop;){ u8*d=b+i; i+=*(unsigned short*)(d+16); const char*nm=(char*)d+19; if(nm[0]=='.'&&(!nm[1]||(nm[1]=='.'&&!nm[2]))) continue; int l=strlen(nm); if(n+l>1000) continue; p[n]='/'; memcpy(p+n+1,nm,l+1); struct kst s; if(k_lstat(p,&s)<0) continue;
        int ty=s.mode&0170000; if(ty==0040000) su_dir(w,p,n+1+l,depth+1); else if(ty==0100000){ i64 z=s.blocks*512; if(z<=0) z=s.size; SU[w].b[su_kind(nm)]+=z; } if((int)(msnow()-t)>500){ t=msnow(); su_ver++; } }
    free(b); k_close(f); p[n]=0; }
static void*su_thr(void*x){ int tid=S1(4222,0); S3(4097,0,tid,10); S3(4314,1,tid,2<<13|7); char*p=malloc(1200); for(int w=1;p&&w>=0&&!su_stop;w--){ if(SU[w].st==2) continue; if(!w&&!sd_present()) continue; memset(SU[w].b,0,sizeof SU[w].b); SU[w].st=1; strcpy(p,w?"/data":SD); su_dir(w,p,strlen(p),0); SU[w].at=msnow(); SU[w].st=su_stop?0:2; su_ver++; } free(p); __sync_synchronize(); su_run=0; return 0; }
static void su_go(void){ if(su_run) return; su_stop=0; su_run=1; pthread_t th; if(pthread_create(&th,0,su_thr,0)) su_run=0; else pthread_detach(th); }
/* page opened: numbers of the last minute are still good */
static void su_open(void){ for(int w=0;w<2;w++) if(SU[w].st==2&&msnow()-SU[w].at>60000) SU[w].st=0; }
/* every pass; on: the page is there */
static void su_pass(int on){ int away=!on||cn.usb==C_DISK; if(su_run){ if(away) su_stop=1; return; } if(!sd_present()) SU[0].st=0; if(away) return; if(SU[1].st==0||(SU[0].st==0&&sd_present())) su_go(); }
/* ---- battery ---- */
struct bat{ int ok,pc,st,mv,ma,mah,tte,ttf,in,imv,ima; };       /* st: 1 charging, 2 discharging, 3 not charging, 4 full; -1: unknown */
static struct bat B_; static float b_avg; static int b_dir; static u32 b_t; static int b_n;
static int bnum(const char*d,const char*n,int*o){ char p[160],b[32]; int v; snprintf(p,160,"%s/%s",d,n); int f=k_open(p,0,0); if(f<0) return 0; memset(b,0,sizeof b); int r=S3(4003,f,b,31); k_close(f); if(r<=0||sscanf(b,"%d",&v)!=1) return 0; *o=v; return 1; }
static int bstr(const char*d,const char*n,char*b,int m){ char p[160]; snprintf(p,160,"%s/%s",d,n); int f=k_open(p,0,0); *b=0; if(f<0) return 0; int r=S3(4003,f,b,m-1); k_close(f); if(r<=0) return 0; b[r]=0; while(r&&(u8)b[r-1]<=32) b[--r]=0; return r>0; }
/* Four registers of the power chip from r on, straight from it: a number below 0x100 written to axpregs only chooses the address, nothing in the chip is changed.
 * The driver's own "axp_battery" is of no use: its timer is never started on this player, so voltage and level stay at what they are set to at start (4.00 V, 0 %). */
static int bat_reg1(int r,int*v){ static const char P_[]="/sys/class/axppower/axpregs"; char b[128]; int f=k_open(P_,1,0); if(f<0) return 0; int n=snprintf(b,8,"%x\n",r&255); int w=S3(4004,f,b,n); k_close(f); if(w!=n||(f=k_open(P_,0,0))<0) return 0;
    memset(b,0,sizeof b); n=S3(4003,f,b,127); k_close(f); if(n<=0) return 0; const char*c=b; for(int i=0;i<4;i++){ unsigned x,y; if(!(c=strstr(c,"REG["))||sscanf(c,"REG[0x%x]=0x%x",&x,&y)!=2||x!=(unsigned)(r+i)||y>255) return 0; v[i]=y; c+=4; } return 1; }
static int bat_reg(int r,int*v){ return bat_reg1(r,v)||bat_reg1(r,v); }      /* the address is shared with everybody who asks the chip */
static void bat_get(struct bat*b){ static const char PD[]="/sys/class/power_supply"; memset(b,0,sizeof *b); b->pc=b->st=b->mv=b->ma=b->tte=b->ttf=-1; b->mah=800; b->imv=b->ima=-1; char*l; int c;
    if(listdir(PD,&l,&c)>=0){ for(int pass=0;pass<2;pass++){ char*n=l; for(int k=c;k-->0;n+=strlen(n+1)+2){ char d[96],s[32]; int v,own=!strcmp(n+1,"battery"); if(n[1]=='.'||strlen(n+1)>60||own==pass) continue;      /* "battery" is the gauge (CW2015), the one the status bar shows: it comes first */
        snprintf(d,96,"%s/%s",PD,n+1); if(!bstr(d,"type",s,32)) continue;
        if(!strcmp(s,"Battery")){ if(bnum(d,"energy_full_design",&v)){ if(v>50000) v/=1000; if(v>=200&&v<=6000) b->mah=v; } if(b->ok) continue; b->ok=1; if(bnum(d,"capacity",&v)&&v>=0) b->pc=v>100?100:v; if(bnum(d,"voltage_now",&v)&&v>0) b->mv=v>=100000?v/1000:v;
            if(!own&&bnum(d,"current_now",&v)) b->ma=(v<0?-v:v)/1000; if(bnum(d,"time_to_empty_now",&v)&&v>0&&v<8000) b->tte=v;
            if(bstr(d,"status",s,32)) b->st=!strcmp(s,"Charging")?1:!strcmp(s,"Discharging")?2:!strcmp(s,"Full")?4:!strncmp(s,"Not",3)?3:-1; }
        else if(bnum(d,"online",&v)&&v) b->in=1; } } free(l); }
    int r[4],q[4]; if(!bat_reg(0x78,r)||!bat_reg(0x7c,q)) return; int v=(r[0]<<4|(r[1]&15))*11/10,ci=(r[2]<<5|(r[3]&31))/2,di=(q[0]<<5|(q[1]&31))/2; if(v>2000&&v<5000) b->mv=v; b->ma=ci>di?ci-di:di-ci;
    if(!bat_reg(0,q)) return; int ac=q[0]>>7&1,us=q[0]>>5&1; b->in=ac||us; b->st=!b->in?2:q[1]&0x40?1:b->pc>=99?4:di>ci+20?2:3; if(!b->in) return;      /* input present: bits 7 and 5; charging: bit 6 of the next one */
    int m[4],a[4],av=0,ai=0,uv=0,ui=0; if(ac&&bat_reg(0x56,a)){ av=(a[0]<<4|(a[1]&15))*17/10; ai=(a[2]<<4|(a[3]&15))*5/8; } if(us&&bat_reg(0x5a,m)){ uv=(m[0]<<4|(m[1]&15))*17/10; ui=(m[2]<<4|(m[3]&15))*3/8; }
    if(uv>0&&(ui>=ai||av<=0)){ b->imv=uv; b->ima=ui; } else if(av>0){ b->imv=av; b->ima=ai; } }
/* once in a while, also when the page is closed: the mean current of the last minutes makes the estimate steady */
static void bat_take(void){ u32 n=msnow(); int dt=b_n?(int)(n-b_t):0; b_t=n; b_n++; bat_get(&B_); int d=B_.st==1?1:B_.st==2||B_.st==3?2:0; if(d!=b_dir){ b_dir=d; b_avg=0; } if(!d||B_.ma<=0) return; float w=dt/(dt+(d==1?60000.f:240000.f)); b_avg=b_avg<=0?B_.ma:b_avg+(B_.ma-b_avg)*w; }
static int bat_min(void){ if(B_.pc<0) return -1; if(b_dir==2){ if(b_avg>=5) return (int)(B_.mah*60.f*B_.pc/100/b_avg); return B_.tte; } if(b_dir==1&&b_avg>=20){ float need=(100-B_.pc)/100.f,cv=need<.15f?need:.15f; return (int)(B_.mah*60.f*(need+cv)/b_avg)+1; } return -1; }      /* the last part of charging goes at about half the current */
static void bat_time(char*b,int m){ if(m<0){ strcpy(b,"-"); return; } if(m>99*60) m=99*60; if(m>=60) m=(m+2)/5*5; if(m<60) snprintf(b,60,T("约 %d 分钟","about %d min"),m<1?1:m); else if(m%60) snprintf(b,60,T("约 %d 小时 %d 分","about %d h %d min"),m/60,m%60); else snprintf(b,60,T("约 %d 小时","about %d h"),m/60); }
static int bat_rows(char v[5][64],const char*l[5]){ int c=b_dir==1; l[0]=T("状态","Status"); l[1]=c?T("预计充满","Full in"):T("预计可用","Time left"); l[2]=T("电池电压","Voltage"); l[3]=c?T("充电电流","Charging current"):T("放电电流","Current drawn"); l[4]=T("USB 供电","USB power");
    strcpy(v[0],B_.st==1?T("充电中","Charging"):B_.st==2?T("使用电池","On battery"):B_.st==3?T("未充电","Not charging"):B_.st==4?T("已充满","Full"):"-"); bat_time(v[1],bat_min());
    if(B_.mv>0) snprintf(v[2],64,"%d.%03d V",B_.mv/1000,B_.mv%1000); else strcpy(v[2],"-");
    if(B_.ma>=0&&B_.mv>0) snprintf(v[3],64,"%d mA · %d.%02d W",B_.ma,B_.ma*(B_.mv/10)/100000,B_.ma*(B_.mv/10)/1000%100); else if(B_.ma>=0) snprintf(v[3],64,"%d mA",B_.ma); else strcpy(v[3],"-");
    if(!B_.in) strcpy(v[4],T("未连接","Not connected")); else if(B_.imv>0) snprintf(v[4],64,"%d.%02d V · %d mA",B_.imv/1000,B_.imv%1000/10,B_.ima<0?0:B_.ima); else strcpy(v[4],T("已连接","Connected")); return 5; }
static int up_skip; static i64 up_sum; static int up_n;
static void up_scan(char*p,int depth){ char*l; int c; if(depth>20||listdir(p,&l,&c)<0) return; char*q=malloc(PMAX); if(q) for(char*n=l;c-->0;n+=strlen(n+1)+2){ struct kst s; if(join(q,p,n+1)||k_lstat(q,&s)<0) continue; up_n++; up_sum+=1024; if(ISDIR(s.mode)) up_scan(q,depth+1); else up_sum+=s.size+512; } free(q); free(l); }
/* ---- USB ---- The mode is changed on a thread of its own, one step after the other: with a cable plugged in the kernel may take its time to let go of the old function, and
 * the screen must not wait for that */
#define UG "/sys/class/android_usb/android0/"
#define UW(n,v) uwrite(UG n,v)
#define LUN UG "f_mass_storage/lun/file"
static int ulive(void){ char b[32]; uread(UG "state",b,32); return !strncmp(b,"CONNECTED",9)||!strncmp(b,"CONFIGURED",10); }
static int ulun(void){ char b[80]; return (uread(UG "f_mass_storage/lun/file",b,80)>0&&b[0]=='/')||(uread(UG "f_mass_storage/lun1/file",b,80)>0&&b[0]=='/'); }
static int upid(const char*f){ char b[16]; int p=0; return uread(f,b,16)>0&&sscanf(b,"%d",&p)==1&&p>2?p:0; }
static void uend(void){ char c[40],m[40]; int p=upid("/tmp/usbdebug.pid"),q=upid("/tmp/usbsh.pid"); if(!p) return; snprintf(c,40,"/proc/%d/cmdline",p); int n=uread(c,m,40); for(int i=0;i<n-1;i++) if(!m[i]) m[i]=' '; if(n<=0||!strstr(m,"usbdebug")) return;
    S2(4037,p,15); if(q) S2(4037,q,1); for(int i=0;i<15&&(S2(4037,p,0)>=0||(q&&S2(4037,q,0)>=0));i++) usleep(50000); k_unlink("/tmp/usbdebug.pid"); k_unlink("/tmp/usbsh.pid"); }
/* The kernel gives new numbers to the strings of the sound card and of the serial port at every change and never takes one back: after some dozens of changes there are none
 * left and nothing can be switched on any more. The counter goes back before that; only one function is in use at a time. Everything is checked first. */
static void ustrings(void){ static volatile u32*m[3]; int f=k_open("/dev/mem",2,0); if(f<0) return; u32 a=0x59a50c; volatile u32*p=0; for(int i=0;i<3;i++){ char*q=mmap(0,8192,3,1,f,(long)(a&~4095u)); if(q==(char*)-1) break; m[i]=(u32*)q; p=(u32*)(q+(a&4095)); if(i==2){ volatile u8*n=(u8*)p; if(*n>200&&*n<=254) *n=60; break; }
        u32 v=*p; if(i==1){ u32 en=p[2]&255,d=p[3]; if(en>1||d>3) break; } if(v<0x80600000||v>=0x83fff000||v&3) break; a=v-0x80000000+(i?52:12); } k_close(f); for(int i=0;i<3;i++) if(m[i]){ S2(4091,(u32*)m[i],8192); m[i]=0; } }
static int umode(void){ int v=gset(8); return v==0||v==1||v==3?v:1; }      /* 0 sound card, 1 drive, 3 serial console */
static volatile int uw_want=-1,uw_run,uw_busy,pw_usb=-1;      /* pw_usb: is there power on the USB port (-1: not known) */
static int ufn(const char*w){ char b[40]; if(uread(UG "enable",b,40)<0) return 1; if(b[0]!='1') return 0; uread(UG "functions",b,40); return !w||!strncmp(b,w,strlen(w)); }
#define U_KICK 16        /* off and on again: the computer did not see the device */
static void uids(const char*c,const char*s,const char*p,const char*v,const char*d){ uwrite("/sys/class/android_usb/f_uac_sa/string_assoc","Hidizs AP80"); UW("iProduct","AP80"); UW("iManufacturer","Hidizs"); UW("iSerial","Hidizs AP80"); UW("f_mass_storage/inquiry_string","Hidizs  AP80 U-DISK     0000"); UW("bDeviceClass",c); UW("bDeviceSubClass",s); UW("bDeviceProtocol",p); UW("idVendor",v); UW("idProduct",d); }
static void uapply(int v){ char fn[40]; if(v==U_KICK){ if(ulive()) return; UW("enable","0"); usleep(500000); UW("enable","1"); return; } int live=ulive(); uread(UG "functions",fn,40); if(!strncmp(fn,"acm",3)) uend();
    if(ulun()&&v!=1) uwrite(LUN,"\n"); if(live){ UW("enable","0"); usleep(300000); for(int i=0;i<34&&ulive();i++) usleep(50000); }      /* the computer has to see that the old device has gone */
    ustrings(); for(int k=0;k<4;k++){ if(k) usleep(200000*k); UW("enable","0"); const char*f; if(v==0){ uids("239","2","1","C502","0055"); uwrite("/sys/class/android_usb/f_uac_sa/dsd_native_enable","off"); f="uac_sa"; } else if(v==1){ uids("0","0","0","C502","0054"); f="mass_storage"; } else { uids("239","2","1","0525","a4a7"); UW("f_acm/instances","1"); f="acm"; } UW("functions",f); UW("enable","1"); if(ufn(f)) break; } if(v==3){ static const char*const c[]={"/usr/bin/setsid","/usr/bin/usbdebug.sh",0}; run_go(c); } }
/* with a cable in: has the computer found the device? If not, it is taken off the line for a moment and put back, twice at most */
static void ucheck(void){ for(int k=0;k<2;k++){ for(int i=0;i<50;i++){ usleep(100000); if(uw_want>=0||pw_usb!=1||ulive()) return; } uapply(U_KICK); } }
static void*uw_thr(void*x){ for(;;){ int v=__sync_lock_test_and_set(&uw_want,-1); if(v>=0){ uw_busy=1; uapply(v); uw_busy=0; if(v!=U_KICK) ucheck(); continue; } uw_run=0; __sync_synchronize(); if(uw_want<0||!__sync_bool_compare_and_swap(&uw_run,0,1)) return 0; } }
static int nousb(void){ struct kst s; return scr_sim&&k_stat("/tmp/usbtest",&s)<0; } static void usb_sel(int v){ if(nousb()) return; uw_want=v; __sync_synchronize(); if(!__sync_bool_compare_and_swap(&uw_run,0,1)) return; if(spawn(uw_thr,0)) uw_run=0; } static void usb_want(void){ usb_sel(umode()); }
/* the card goes to the computer: nobody here may have a file of it open. And back again */
static volatile int lun_st; static void*lun_thr(void*x){ S0(4036); for(int i=0;i<40&&sd_present();i++){ if(umount2(SD,0)<0){ if(i==30) umount2(SD,MNT_DETACH); nap(100); } } struct kst s; uwrite(LUN,k_stat("/dev/mmcblk0p1",&s)<0?"/dev/mmcblk0":"/dev/mmcblk0p1"); lun_st=2; return 0; }
static void lun_on(void){ song_away(); scan_stop(); player_shut(); sd_hold=1; lun_st=1; if(spawn(lun_thr,0)) lun_st=0; } static void lun_off(void){ for(int i=0;i<60&&lun_st==1;i++) nap(100); uwrite(LUN,"\n"); lun_st=0; sd_hold=0; sd_try=0; }
static int khz(char*b,int r){ return r%1000/100?sprintf(b,"%d.%d kHz",r/1000,r%1000/100):sprintf(b,"%d kHz",r/1000); }
#include "bt.c"
/* ---- what goes on with cables and phones ---- */
void snd_source(void){ apd(cn.bt?"card 0":cn.usb==C_DAC?"usb 1":"card 1"); if(cn.usb!=C_DAC) apd("usb 0"); if(cn.bt||cn.usb==C_DAC||!radio_on()) apd("radio off"); else apd("radio %d",gset(72)); }
void snd_music(void){ if(radio_on()) radio_leave(); }
static int c_want(void){ static const u8 m[4]={C_DAC,C_DISK,C_DOCK,C_TTY}; return cn.plug?m[umode()]:C_NONE; }
static void c_usb(int k){ if(k==cn.usb) return; int o=cn.usb; cn.usb=k; if(o==C_DISK) lun_off(); if(k==C_DISK) lun_on(); if(k==C_DAC){ if(cn.bt) bt_off(1); song_pause(); radio_leave(); } if(k==C_DAC||o==C_DAC) snd_source(); ui_dirty(); }
static void c_plug(int on){ if(on==cn.plug) return; if(on) mm_plug(); cn.plug=on; if(on) s_awake(); c_usb(c_want()); ui_dirty(); }
static void conn_pass(u32 n){ static u32 t; if((int)(n-t)<300) return; t=n; if(nousb()) return; int k=ulive(); static int c; if(!uw_busy&&uw_want<0&&!uw_run){ c=k==cn.plug?0:c+1; if(c>1){ c=0; c_plug(k); } } if(tc_idle()&&!uw_busy&&uw_want<0) c_usb(c_want()); }
int con_usb(void){ return cn.usb; } int con_bt(void){ return cn.bt; } int con_busy(void){ return cn.usb==C_DAC||cn.bt; }
const char*con_title(int k){ static const char*const z[5]={"","已连接为USB大容量存储","已连接为USB DAC","","已连接为USB串口"},*const e[5]={"","Connected as USB mass storage","Connected as USB DAC","","Connected as USB serial port"}; return zh?z[k]:e[k]; }
void con_line(int bt,char*o){ *o=0; if(bt){ bt_line(o); return; } if(cn.usb!=C_DAC) return; if(AP.ur<8000){ strcpy(o,T("等待播放","Waiting for sound")); return; } char k[24]; khz(k,AP.ur); if(AP.ub==1) snprintf(o,90,"DSD · %s",k); else snprintf(o,90,"%d bit / %s · %d kbps",AP.ub,k,(int)((i64)AP.ur*AP.ub*2/1000)); }
int usb_mode(void){ return umode(); } void usb_mode_set(int v){ static const u8 m[4]={C_DAC,C_DISK,C_DOCK,C_TTY}; if(v<0||v>3) return; if(gset(8)!=v) sset(8,v); else if(cn.usb!=m[v]) usb_sel(v); }      /* chosen again while it does not work: once more from the start */
/* ---- battery, for the interface ---- */
void batt(struct batt*b){ b->pc=B_.pc; b->st=B_.st; b->mv=B_.mv; b->ma=B_.ma; } static u32 bt_seen; int batt_rows(char v[5][64],const char*l[5]){ bt_seen=msnow()|1; return bat_rows(v,l); }
volatile int sys_end;
static int rtc_at(u32 sec);
static u32 boot_s(void);
#include "standby.h"

/* Every 1.5 s the power chip is asked whether there is power and whether it charges: the symbol follows at once, also with a charger that tells nothing over USB. The same look
 * finds a cable that the player was not told of, and a computer that did not see the device */
static void pwr_pass(u32 n){ static u32 t,again,kick; static int sig=-1,up,dn; if(again&&(int)(n-again)>=0){ again=0; bat_take(); ui_dirty(); } if((int)(n-t)<1500) return; t=n; int q[4]; if(!bat_reg(0,q)){ power_blocked=1; pw_usb=-1; return; }
    int us=q[0]>>5&1,in=external_power(q[0]),s=in|(q[1]>>5&2); power_blocked=in; if(s!=sig){ if(sig>=0){ bat_take(); again=(n+2500)|1; ui_dirty(); } if(sig>=0&&us&&!pw_usb) kick=(n+8000)|1; sig=s; } pw_usb=us;
    if(booting_()||uw_run){ up=dn=0; return; } char b[24]; uread(UG "state",b,24); int conf=!strncmp(b,"CONFIGURED",10); up=conf&&!cn.plug?up+1:0; dn=!in&&cn.plug&&!conf?dn+1:0; if(up>1){ up=0; c_plug(1); ui_dirty(); } if(dn>1){ dn=0; c_plug(0); ui_dirty(); }
    if(kick&&(int)(n-kick)>=0){ kick=0; if(us&&!ulive()&&uw_want<0) usb_sel(U_KICK); } }
/* battery low: a dialog, once for each time it runs down, as soon as somebody can see it */
static void low_cb(int id,struct dlg*d){ dlg_close(); }
static int free_(void){ static u32 t0; if(!t0) t0=msnow()|1; struct page*p=nav_top(); return (int)(msnow()-t0)>12000&&p&&!(p->c->flags&PF_GUIDE)&&s_screen()&&!s_locked()&&!dlg_on()&&!shell_open()&&!shutting&&!booting_(); }
static void low_pass(void){ static int told; struct dlg*g=dlg_cur(); int bat=B_.pc>=0&&B_.st!=1&&!B_.in; if(!bat||B_.pc>17){ if(told&&(B_.in||B_.pc>17)) told=0; if(g&&g->fn==low_cb) dlg_close(); return; } if(told||B_.pc>15||!free_()) return; told=1; char b[16]; snprintf(b,16,"%d%%",B_.pc); dlg_new(T("电量低","Battery low"),T("请及时充电。","Please charge the player.")); dlg_add(D_BIG,0,b); dlg_btn(1,1,T("知道了","OK")); dlg_show(low_cb); }
/* ---- performance mode: 1200 MHz at 1200 mV. ap80oc does it; the file says that it is wanted, and is taken away when a start with it did not get through ---- */
#define PFF "/data/ap80_perf"
static int pf_want=-1; static u32 pf_t; int perf_busy(void){ return pf_want>=0; } int perf_get(void){ static u32 t; static int v=-1; if(pf_want>=0){ v=-1; return pf_want; } if(v<0||(int)(msnow()-t)>3000){ struct kst s; t=msnow(); v=k_lstat(PFF,&s)>=0; } return v; }
void perf_set(int on){ if(pf_want>=0) return; k_unlink("/tmp/perf.res"); pf_want=on; pf_t=msnow(); s_cmd(on?"/usr/bin/ap80oc perf on >/dev/null 2>&1 &":"/usr/bin/ap80oc perf off >/dev/null 2>&1 &"); ui_dirty(); }
static i64 slept(void){ struct{ long s,n; } a={0,0},b={0,0}; S2(4263,7,&a); S2(4263,1,&b); return (i64)(a.s-b.s)*1000+(a.n-b.n)/1000000; }
static void pfx_cb(int id,struct dlg*d){ dlg_close(); }
static void perf_pass(u32 n){ if(pf_want>=0){ char b[60]; if(slurp("/tmp/perf.res",b,60)>0||(int)(n-pf_t)>20000){ int ok=!strncmp(b,"ok",2),on=pf_want; pf_want=-1; ui_dirty(); toast(!ok?T("设置失败，保持 1008 MHz","Failed, stays at 1008 MHz"):on?T("性能模式已打开","Performance mode is on"):T("性能模式已关闭","Performance mode is off")); } }
    static u32 t,chk; static i64 sl=-1; if((int)(n-t)<1000) return; t=n; i64 s=slept(); if(sl>=0&&s-sl>300&&perf_get()) chk=(n+3000)|1; sl=s; if(chk&&(int)(n-chk)>=0){ chk=0; s_cmd("/usr/bin/ap80oc perf check >/dev/null 2>&1 &"); }      /* the clock is looked at after a sleep */
    static int bad=-1; if(bad<0){ struct kst k; bad=k_lstat(PFF "_off",&k)>=0; } if(bad&&free_()){ bad=0; k_unlink(PFF "_off"); dlg_new(T("性能模式已关闭","Performance mode is off"),T("上次以 1200 MHz 启动没有完成，已恢复 1008 MHz。","The last start at 1200 MHz did not get through. Back at 1008 MHz.")); dlg_btn(1,1,T("知道了","OK")); dlg_show(pfx_cb); } }
/* ---- choices ---- */
int al_get(void){ if(!gset(14)) return 6; int v=gset(15),i=0; while(i<5&&al_s[i]<v) i++; return i; } void al_set(int i){ if(i<6) sset(15,al_s[i]); sset(14,i<6); }
const char*al_name(int i){ static const char*const z[7]={"30 秒","1 分钟","5 分钟","10 分钟","15 分钟","30 分钟","永不"},*const e[7]={"30 s","1 min","5 min","10 min","15 min","30 min","Never"}; return zh?z[i]:e[i]; }
static const u8 off_m[6]={10,15,30,60,120,0}; int ao_get(void){ if(!gset(11)) return 5; int v=gset(12),i=0; while(i<4&&off_m[i]<v) i++; return i; } void ao_set(int i){ if(i<5) sset(12,off_m[i]); sset(11,i<5); }
const char*ao_name(int i){ static const char*const z[6]={"10 分钟","15 分钟","30 分钟","1 小时","2 小时","永不"},*const e[6]={"10 min","15 min","30 min","1 h","2 h","Never"}; return zh?z[i]:e[i]; }
#define LIGHT "/data/ap80_light"
static int light_=-1; int s_light(void){ struct kst s; if(light_<0) light_=!k_stat(LIGHT,&s); return light_; }
void s_light_set(int on){ light_=on; if(on){ int f=k_open(LIGHT,1|0x100,0644); if(f>=0) k_close(f); } else k_unlink(LIGHT); if(gset(82)==(on?0:1)) sset(82,on?1:0); }      /* the reader: a black page becomes a white one, and back; its other colours stay */
static int lw_=-1; int lockbg(void){ int v=gset(74); if(lw_<0){ struct kst s; lw_=k_stat("/data/ap80_lockwall",&s)>=0; } return v==1&&lw_?3:v; }
void lockbg_set(int v){ lw_=v==3; if(lw_){ int f=k_open("/data/ap80_lockwall",1|0x100,0644); if(f>=0) k_close(f); } else k_unlink("/data/ap80_lockwall"); sset(74,v==3?1:v); }
/* ---- about, clock, storage, update: for the settings ---- */
static struct{ char sn[80],ver[24],kv[70],kb[70]; } A;
struct uts{ char s[6][65]; }; struct sinfo{ long up; unsigned long ld[3],total,free,sh,buf,tsw,fsw; unsigned short procs,pad; unsigned long th,fh; unsigned unit; char f[8]; };
static void about_load(void){ memset(&A,0,sizeof A);
    /* "AP80", the number of the chip and two digits that check it */
    char s[40]="AP80",b[16]; int f=k_open("/proc/jz/efuse/efuse_serial_nb",0,0),r=f<0?-1:k_read(f,b,9); if(f>=0) k_close(f); if(r>0){ b[MIN(r,8)]=0; for(char*q=b;*q;q++) if(*q<33||*q>126) *q=0; if(*b){ strcat(s,b); int n=strlen(s),x=0,y=0; for(int i=n-1,k=0;i>=0;i--,k++){ int c=s[i],v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='z'?c-87:c>='A'&&c<='Z'?c-55:0; if(k&1) y+=v; else x+=v; } int t=y+3*x; sprintf(s+n,"%d",(t+9)/10*10-t); strcpy(A.sn,s); } }
    strcpy(A.ver,VERSION);
    struct uts u; memset(&u,0,sizeof u); if(S1(4122,&u)>=0){ snprintf(A.kv,70,"%s %s",u.s[0],u.s[2]);
        static const char mn[]="JanFebMarAprMayJunJulAugSepOctNovDec"; char m[4],*p=u.s[3]; int d,h,mi,se,y; char tz[12];   /* "#1 PREEMPT Wed Jan 20 11:09:40 CST 2021" */
        for(;*p;p++) if(sscanf(p," %3s %d %d:%d:%d %11s %d",m,&d,&h,&mi,&se,tz,&y)==7&&strlen(m)==3){ const char*q=strstr(mn,m); if(q&&(q-mn)%3==0){ snprintf(A.kb,70,"%d-%02d-%02d %02d:%02d",y,(int)(q-mn)/3+1,d,h,mi); break; } }
        if(!*A.kb) snprintf(A.kb,70,"%.60s",u.s[3]); } }
/* row i of the page: name and value */
static void ab_val(int i,char*l,char*v){ enum{N=6}; if(i>=N) return;
    static const char*lz[N]={"型号","系统版本","内核版本","编译时间","序列号","处理器"},*le[N]={"Model","System","Kernel","Kernel built","Serial number","Processor"}; strcpy(l,zh?lz[i]:le[i]); *v=0;
    if(i==0) strcpy(v,"AP80"); else if(i==1) strcpy(v,A.ver); else if(i==2) strcpy(v,A.kv); else if(i==3) strcpy(v,A.kb); else if(i==4) strcpy(v,A.sn); else if(i==5) strcpy(v,"Ingenic X1000");
    if(!*v) strcpy(v,"-"); }

int about_row(int i,char*l,char*v){ static int ok; if(!ok){ ok=1; about_load(); } if(i>=6) return 0; ab_val(i,l,v); return 1; }
extern time_t mktime(struct tm*);
void clock_put(const int*v){ time_t t=time(0); struct tm m; localtime_r(&t,&m); m.tm_year=v[0]-1900; m.tm_mon=v[1]; m.tm_mday=v[2]+1; m.tm_hour=v[3]; m.tm_min=v[4]; m.tm_sec=0; m.tm_isdst=-1;
    t=mktime(&m); if(t==(time_t)-1) return; char c[48]; localtime_r(&t,&m); snprintf(c,48,"date -s \"%d-%02d-%02d %02d:%02d:%02d\"",m.tm_year+1900,m.tm_mon+1,m.tm_mday,m.tm_hour,m.tm_min,m.tm_sec); long tv[2]={t,0}; int ok=S2(4079,tv,0)>=0; if(ok){ struct tm g; gmtime_r(&t,&g); int r[9]={g.tm_sec,g.tm_min,g.tm_hour,g.tm_mday,g.tm_mon,g.tm_year,0,0,0}; int f=k_open("/dev/rtc0",0,0); if(f<0) f=k_open("/dev/rtc",0,0); ok=f>=0&&S3(4054,f,0x8024700au,r)>=0; if(f>=0) k_close(f); }      
    if(!ok) s_cmd(c); }
int stor(int w,struct stor*s){ memset(s,0,sizeof *s); s->in=w||sd_present(); s->ok=FS[w].ok; s->total=FS[w].t; s->free=FS[w].f; s->st=SU[w].st; for(int i=0;i<4;i++) s->k[i]=SU[w].b[i]; return s->in; }
void stor_ask(void){ su_open(); fs_ask(); } static u32 su_seen_; void stor_look(void){ su_seen_=msnow(); }
static void stor_pass(void){ static int v; su_pass(su_seen_&&(int)(msnow()-su_seen_)<700); if(su_ver!=v||fs_ver!=su_seen){ v=su_ver; su_seen=fs_ver; ui_dirty(); } }
int upd_look(char*v,int z){ up_look(); snprintf(v,z,"%s",UP.v); return UP.ok; }
/* the updater formats the internal storage, upkeep.sh puts a copy on the card first: 0 there is room, else how much is needed and free */
int upd_room(char*need,char*fr){ struct kst z; if(up_skip||!sd_present()||k_lstat("/tmp/recnew",&z)==0) return 1; char p[PMAX]="/data"; up_sum=0; up_n=0; up_scan(p,0); u64 f=0,t=0; if(freespace(SD,&f,&t)) return 1; i64 n=up_sum+(5<<20); if((i64)f>=n) return 1; fsize(need,n); fsize(fr,f); return 0; }
/* ---- files and tasks for their programs ---- */
int f_list(const char*p,char**o,int*n){ return listdir(p,o,n); } int f_cmp(const char*a,const char*b){ return cmpn(a,b); } int f_mkdir(const char*p){ return k_mkdir(p); } int f_writable(const char*p){ return writable(p); } int f_space(const char*p,u64*a,u64*b){ return freespace(p,a,b); } const char*f_err(int e){ return errstr(e); }
int fj_go(int op,int n,char**src,const char*dst){ if(job.run) return -1; memset(&job,0,sizeof job); job.op=op; job.n=n; job.src=src; snprintf(job.dst,PMAX,"%s",dst?dst:""); job.run=1; pthread_t th; if(pthread_create(&th,0,worker,0)){ job.run=0; return -12; } pthread_detach(th); return 0; }
void fj_get(struct fjob*j){ *j=(struct fjob){job.run,job.done,job.scanning,job.ask,job.cancel,job.err,job.nf,job.skipped,job.op,job.cur,job.tot,job.name,job.errname}; } void fj_ans(int a){ job.ask=0; __sync_synchronize(); job.ans=a; } void fj_cancel(void){ job.cancel=1; } void fj_end(void){ if(!job.done) return; for(int i=0;i<job.n;i++) free(job.src[i]); free(job.src); job.src=0; job.n=0; job.run=0; }
static u32 tk_t,tk_p; void tk_first(void){ TK.hn=0; TK.c1=0; tk_mem(); tk_note(); tk_procs(); tk_t=tk_p=msnow(); }
void tk_step(int procs){ u32 n=msnow(); if((int)(n-tk_t)>=1000){ tk_t=(int)(n-tk_t)>3000?n:tk_t+1000; tk_mem(); tk_note(); ui_dirty(); } if(procs&&(int)(n-tk_p)>=1500){ tk_p=n; tk_procs(); ui_dirty(); } }
void tk_get(struct tkinfo*t){ *t=(struct tkinfo){TK.total,TK.free,TK.cach,TK.buf,TK.shm,TK.anon,TK.cpu,TK.n,TK.all,TK.hn,TK.h}; } int tk_proc(int i,struct task*t){ if(i<0||i>=TK.n) return 0; *t=(struct task){TK.p[i].pid,TK.p[i].kb,TK.p[i].nm,tk_name(TK.p[i].nm)}; return 1; }

/* ---- keys ---- the knob, the buttons, the remote on the cable and what headphones send over the air */
static u32 pw_t,ig_t; static int pw_long; void pw_free(void){} static struct{ int c; u32 t,n; int rem; } hk;
static void vol_step(int d){ if(gset(91)) return; if(lineout()){ static u32 t; if((int)(msnow()-t)>2500){ t=msnow(); toast(T("线路输出时音量固定","The volume of the line output is fixed")); } return; } int v=vol_get()+d; if(v<0||v>vol_max()) v=vol_get(); sset(17,v); if(lit&&!0) shell_volume(); }
static void key_do(int c,int v,int rem){ u32 n=msnow(); if(c==116){ if(v==1){ pw_t=n|1; pw_long=0; } else if(v==0){ int s=pw_t&&!pw_long; pw_t=0; if((int)(n-ig_t)<900) return; if(!s) return; if(shell_key(0,2)) return; if(lit) scr_off(260); else scr_on(); s_awake(); } return; }
    int use=lit||rem||gset(6); if(v&&lit){ s_awake(); if(shell_key(c,1)) return; } if(!use) return; key_t=n;
    switch(c){ case 106: case 115: if(v) vol_step(1); break; case 105: case 114: if(v) vol_step(-1); break; case 164: case 200: case 201: case 207: if(v==1) song_cmd(0); break;
    case 163: case 165: if(v==1){ hk.c=c; hk.t=n; hk.n=0; } else if(!v&&hk.c==c){ if(!hk.n) song_cmd(c==163?1:-1); hk.c=0; } break; } }
/* The contacts chatter. A key counts as pressed at once, and as let go only when it has been so for 30 ms; what comes in between belongs to the same press. The knob tells one
 * click as a handful of turns, some of them backwards: the first counts, then one every 80 ms; the other way needs a pause before it */
static struct kst_{ int c,raw,deb,rem,fd; u32 t; } KS[12]; static int nks;
static struct kst_*ks_of(int c){ for(int i=0;i<nks;i++) if(KS[i].c==c) return KS+i; if(nks==COUNT(KS)) return 0; KS[nks]=(struct kst_){c}; return KS+nks++; }
static int knob_skip(int c,u32 t){ static u32 last,took; static int dir; u32 gap=t-last,since=t-took; last=t; if(c!=dir){ if(dir&&gap<180&&since<400) return 1; } else if(since<80) return 1; dir=c; took=t; return 0; }
void key_event(int c,int v,int rem,int fd,u32 t){ if(c==105||c==106){ if(v==1&&!knob_skip(c,t)) key_do(c,1,rem); return; } struct kst_*k=ks_of(c); if(!k){ key_do(c,v,rem); return; } if(v>1) return; k->rem=rem; k->fd=fd; if(k->deb&&!k->raw&&t-k->t>=30){ k->deb=0; key_do(c,0,rem); } k->raw=v; k->t=t; if(v&&!k->deb){ k->deb=1; key_do(c,1,rem); } }
/* let go long enough; and a key that is said to be down is asked itself now and then: when the device slept, its release may never have been told */
int key_wait(void){ for(int i=0;i<nks;i++) if(KS[i].deb) return KS[i].raw?100:12; return -1; }
static int key_down(const struct kst_*k){ u8 b[96]; memset(b,0,96); return S3(4054,k->fd,0x40604518u,b)<0||(b[k->c/8]>>(k->c%8)&1); }
static void key_rest(u32 n){ for(int i=0;i<nks;i++){ struct kst_*k=KS+i; if(!k->deb) continue; if(k->raw&&(int)(n-k->t)>250&&!scr_sim&&k->c<768&&!key_down(k)){ k->raw=0; k->t=n-30; } if(!k->raw&&(int)(n-k->t)>=30){ k->deb=0; key_do(k->c,0,k->rem); } } }
u32 key_t; static void key_pass_(u32 n){ key_rest(n); if(pw_t&&!pw_long&&(int)(n-pw_t)>=1000&&(int)(n-ig_t)>900){ pw_long=1; if(!lit){ scr_on(); s_unlock(); } shell_power(); } if(hk.c&&!N.bt&&(int)(n-hk.t)>500+hk.n*250){ hk.n++; int st=hk.n>16?20000:hk.n>6?8000:4000; song_seek(N.pos+(hk.c==163?st:-st)); if(hk.n>400) hk.c=0; } }
/* ---- power ---- */
static void spinner(void){ if(shutting) return; shutting=1; if(!lit) scr_power(1); bl_go(1,100); static const char*const v[]={"/usr/bin/lcdctl","spin",0}; if(!scr_sim) run_go(v); }
static void keep_all(void){ book_keep(); song_keep(1); set_save(1); }
#define FTRY "/data/ap80_fast_try"
static int ft; void pw_go(int r){ if(!ft&&scr_isquick()) k_unlink(FTRY); keep_all(); apd("quit"); scan_stop(); spinner(); nap(200); S0(4036); static const char*const a[]={"/sbin/poweroff",0},*const b[]={"/sbin/reboot",0}; run_go(r?b:a); }
void upd_skip(void){ up_skip=1; int f=k_open("/tmp/upkeep.skip",1|0x100,0644); if(f>=0) k_close(f); }
void upd_go(void){ keep_all(); apd("quit"); scan_stop(); shutting=1; nap(100); S0(4036); static const char*const v[]={"/usr/bin/upkeep.sh","save",0}; run_go(v); }
void s_reset(int all){ const char*w=all?"recovery_all\n":"recovery_data\n"; int f=k_open("/data/recovery_all",1|0x100|0x200,0644); if(f<0) return; k_write(f,w,strlen(w)); S1(4118,f); k_close(f); set_t=0; apd("quit"); scan_stop(); spinner(); nap(200); static const char*const b[]={"/sbin/reboot",0}; run_go(b); }
/* ---- sleep ---- screen off, no music, nothing connected: the whole device stands still until a key is pressed. The clock wakes it when it shall switch itself off */
static u32 boot_s(void){ long t[2]; S2(4263,7,t); return t[0]; } static u32 busy_s; static int calm(void){ return AP.st!=1&&!radio_on()&&!cn.bt&&!bo_on&&!cn.usb&&!sc_pid&&!job.run&&!uw_run&&!sd_run&&!shutting&&!booting_(); }
#define WALARM "/sys/class/rtc/rtc0/wakealarm"
static int rtc_at(u32 sec){
    char b[24];
    if(uwrite(WALARM,"0\n")<0) return 0;
    if(!sec) return 1;
    if(uread("/sys/class/rtc/rtc0/since_epoch",b,sizeof b)<=0) return 0;
    char *end;
    u32 n=strtoul(b,&end,10);
    if(end==b || n+sec<n) return 0;
    snprintf(b,sizeof b,"%u\n",n+sec);
    return uwrite(WALARM,b)==0;
}

static u32 sleep_retry;
static void go_sleep(int off){
    keep_all();
    apd("card 0");
    if(bt_get()){
        const char*const v[]={"/usr/bin/btctl","suspend",0};
        run_wait(v);
    }
    S0(4036);
    u32 start=boot_s();
    enum wake_reason reason=standby_wait(off,busy_s);
    if(reason==NO_TIMER) sleep_retry=msnow()|1;
    snd_source();
    bt_ev("slept %d s",boot_s()-start,0);
    if(reason==IDLE_OFF && !power_hold()){ pw_go(0); return; }
    if(bt_get()) btctl("resume");
    sd_try=0;
    if(reason!=WAKE_USER){
        dark_t=msnow()|1;
        if(power_blocked) busy_s=boot_s();
        return;
    }
    ig_t=msnow()|1;
    pw_t=0;
    input_flush();
    scr_on();
    s_awake();
}

static void sleep_pass(u32 n){
    static u32 t;
    if((int)(n-t)<1000) return;
    t=n;
    if(!calm() || power_blocked){
        busy_s=boot_s();
        if(power_blocked && !lit) dark_t=n;
        return;
    }
    if(lit && (int)(n-idle_t)<=2000) busy_s=boot_s();
    int off=gset(11)?gset(12)*60:0;
    int due=off && (int)(boot_s()-busy_s)>=off;
    if(sleep_retry && (u32)(n-sleep_retry)>=120000) sleep_retry=0;
    int sleep=!sleep_retry && !lit && gset(69) && !scr_sim &&
              (int)(n-dark_t)>15000 && (int)(n-key_t)>15000;
    if(!due && !sleep) return;
    if(power_hold()){
        busy_s=boot_s();
        dark_t=n;
        return;
    }
    if(due) pw_go(0);
    else go_sleep(off);
}
/* ---- start and round ---- */
static void ok_(int id,struct dlg*d){ dlg_close(); }
/* an update was called off because the internal storage could not be copied to the card (left by upkeep.sh) */
static void told(void){ static int done; if(done||!free_()) return; done=1; struct kst s; if(k_lstat("/data/.upkeep_fail",&s)<0) return; k_unlink("/data/.upkeep_fail"); dlg_new(T("系统没有更新","Not updated"),T("内部存储没能备份到 SD 卡，为避免丢失数据，更新已取消。请检查 SD 卡后再试。","The internal storage could not be copied to the SD card, so the update was cancelled.")); dlg_btn(1,1,T("知道了","OK")); dlg_show(ok_); }
/* where it happened, for /data/last_exit.log */
#include <ucontext.h>
static void on_crash(int s,siginfo_t*i,void*u){ ucontext_t*c=u; char b[120]; int n=snprintf(b,120,"signal %d at %08x from %08x address %08x\n",s,(u32)c->uc_mcontext.pc,(u32)c->uc_mcontext.gregs[31],(u32)(size_t)i->si_addr); k_write(2,b,n); signal(s,SIG_DFL); raise(s); }
static void on_term(int s){ sys_end=1; }
void sys_init(void){ { struct sigaction a; memset(&a,0,sizeof a); a.sa_sigaction=on_crash; a.sa_flags=SA_SIGINFO|SA_RESETHAND; sigaction(SIGSEGV,&a,0); sigaction(SIGBUS,&a,0); sigaction(SIGILL,&a,0); sigaction(SIGFPE,&a,0); } signal(SIGPIPE,SIG_IGN); signal(SIGTERM,on_term); signal(SIGHUP,SIG_IGN); set_load(); f_mkdir(UL_DIR); f_mkdir(INT); lib_load(); pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a,32768); pthread_create(&t,&a,bl_thr,0); bl_level(); bl_go(1,300); idle_t=msnow(); busy_s=boot_s(); uwrite("/sys/class/leds/pwr_led/brightness","1"); shell_init(); rem_put(); usb_want(); }
void sys_pass(void){ u32 n=msnow(); if(sys_end){ if(!shutting) keep_all(); apd("quit"); exit(0); } key_pass_(n); light_pass(n); static u32 t; if((int)(n-t)<100) return; t=n; run_reap(); set_save(0); if(!nav_top()) nav_open(&home_page,0,NAV_NONE);
    sd_pass(n); hp_pass(n); conn_pass(n); scan_pass(n); stor_pass(); mm_pass(); bg_pass(n); { static int pl=-1; if(pl!=cn.plug){ if(pl>=0&&(int)(n-b_t)<28500) b_t=n-28500; pl=cn.plug; } } if(!b_n||(int)(n-b_t)>(bt_seen&&(int)(n-bt_seen)<1500?3000:30000)){ bat_take(); ui_dirty(); } if(!ft&&fb_flips>300&&n>45000){ struct kst s; ft=1; if(scr_isquick()&&k_lstat(FTRY,&s)>=0) k_rename(FTRY,"/data/ap80_fast_ok"); }      /* the quick way to the screen works: from now on without the guard of lcd_tune.sh */
    pwr_pass(n); bt_pass(n); low_pass(); perf_pass(n); told(); sleep_pass(n); ui_after(1000); }
