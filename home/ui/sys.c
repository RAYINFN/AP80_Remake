/* See sys.h. The routines that know the player's addresses are in back.c */
#include "ui.h"
#include "sys.h"
#include "shell.h"
extern int fork(void),execl(const char*,const char*,...),setsid(void),usleep(unsigned),atoi(const char*); extern void _exit(int); extern int malloc_trim(size_t);
#define getlang() ((void)0)
#define sys_toast toast
#define tc_idle touch_idle
#define mprotect(a,n,p) ((p)==7?poke_open((u32)(a),n):0)      /* poke_seal() closes all of them */
int gset(int id){ return CALL(0x423e40,int,int)(id); } void sset(int id,int v){ CALL(0x4233e0,void,int,int)(id,v); }
int locked(void); static struct{ int*l,*v; } dummy_;
#include "back.c"
#include "notes.c"
/* ---- texts ---- */
int s_ini(const char*ini,const char*k,u16*o,int n){ return CALL(0x421c20,int,const char*,const char*,void*,int)(ini,k,o,n); }
void s_str(char*o,int z,const char*ini,const char*k){ sstr(o,z,ini,k); } void s_strs_drop(void){ SF.lang=-1; }
int u8s(const u16*s,char*o,int z){ int k=0; for(;*s&&k<z-4;s++){ u32 u=*s; if(u<32) u=' '; if(u<0x80) o[k++]=u; else if(u<0x800){ o[k++]=0xc0|u>>6; o[k++]=0x80|(u&63); } else { o[k++]=0xe0|u>>12; o[k++]=0x80|(u>>6&63); o[k++]=0x80|(u&63); } } o[k]=0; return k; }
void u8cut(char*s,int max){ int n=strlen(s); if(n<=max) return; n=max; while(n&&((u8)s[n]&0xc0)==0x80) n--; s[n]=0; }
void fsize(char*o,i64 n){ if(n<1024) sprintf(o,"%d B",(int)n); else if(n<1<<20) sprintf(o,"%d.%d KB",(int)(n>>10),(int)((n&1023)*10>>10)); else if(n<1LL<<30) sprintf(o,"%d.%d MB",(int)(n>>20),(int)((n&((1<<20)-1))*10>>20)); else sprintf(o,"%d.%02d GB",(int)(n>>30),(int)((n&((1LL<<30)-1))*100>>30)); }
/* ---- looks ---- */
#define LIGHT "/data/ap80_light"
static int light_=-1; int s_light(void){ struct kst s; if(light_<0) light_=!k_stat(LIGHT,&s); return light_; }
void s_light_set(int on){ light_=on; if(on){ int f=k_open(LIGHT,1|0x100,0644); if(f>=0) k_close(f); } else k_unlink(LIGHT);
    u32 a=CALL(0x422380,int,int)(on?2:4),v=gset(82); if(v==a||(on&&!v)){ sset(82,CALL(0x422380,int,int)(on?4:2)); sset(83,CALL(0x422380,int,int)(on?8:6)); } }      /* the reader: a black page becomes a white one, and back; its other colours stay */
/* names of files of the player go through 0x469460: in the light look "theme1" becomes "theme2" */
static int(*path_old)(const char*,char*); static int path_new(const char*a,char*o){ int r=path_old(a,o); if(s_light()&&!strncmp(o,"/usr/resource/l",15)){ char*q=strstr(o,"/theme1/"); if(q) q[6]='2'; } return r; }
static void path_init(void){ u32*q=(u32*)0x469460; if(q[0]!=0x27bdffd8||poke_open(0x469460,16)||poke_open(0x4b7620,32)) return; u32 h=0x4b7620; for(int i=0;i<4;i++) poke(h+4*i,q[i]); poke(h+16,0x08000000|0x469470>>2); poke(h+20,0); poke_close(h,24); path_old=(void*)h; poke_jump(0x469460,path_new); poke_close(0x469460,16); }
/* ---- screen and lock ---- */
int s_screen(void){ return *(volatile int*)0xa7340c!=0; }
#define LKN "vg_screensavers_hiby"
static int*lk(void){ return home_ctx?CALL(0x439a20,int*,void*,const char*)((void*)home_ctx,LKN):0; }
int locked(void){ return lk()!=0; } int s_locked(void){ return locked(); }
void s_unlock(void){ int*c=(int*)home_ctx; if(!lk()) return; void*v=CALL(0x47fa20,void*,void*,const char*,const char*)((void*)c[9],LKN,(const char*)0x902c00),*u=v?CALL(0x457720,void*,void*)(v):0; if(u) CALL(0x513a80,int,void*)(u); }
/* Lighting the screen without the power key (the card was pulled during sleep): the player keeps its "dark, do not draw" state */
static void wakefix(void){ static int n; volatile int*draw=(int*)0xa7340c,*dark=(int*)0xb6dffc,*susp=(int*)0xa74aa0; if(*draw||*dark||*susp){ n=0; return; } if(++n<4) return; n=0; CALL(0x46f3e0,int,int)(25); *draw=1; CALL(0x46fd40,int,int)(308); CALL(0x424900,int,void)(); }
/* ---- sound ---- */
int vol_shown; int vol_get(void){ return gset(17); } int vol_max(void){ int m=gset(16); return m<2?100:m>100?100:m; }
static int vol_last=-1; void vol_set(int v){ v=CLAMP(v,0,vol_max()); if(home_ctx&&CALL(0x422b40,int,void*,int)((void*)home_ctx,0)) return; sset(17,v); CALL(0x464b00,int,int,int)(v,v); vol_last=v; }
int lineout(void){ return gset(45); } void lineout_set(int on){ sset(45,on); CALL(0x464aa0,int,int)(on); }
/* ---- connections ---- */
int con_usb(void){ return cn.usb; } int con_bt(void){ return cn.bt; } int con_busy(void){ return audio_busy(); } const char*con_title(int k){ return c_title(k); } void con_line(int bt,char*o){ *o=0; if(bt){ if(cn.bt) bt_line(o); } else if(cn.usb==C_DAC) dac_line(o); }
int usb_mode(void){ int v=umode(); return v<0||v>3?1:v; } void usb_mode_set(int v){ static const u8 m[4]={C_DAC,C_DISK,C_DOCK,C_TTY}; int same=umode()==v; if(!same) sset(8,v); else if(v>=0&&v<4&&cn.usb!=m[v]) usb_sel(v); }      /* chosen again while it does not work: once more from the start */
/* ---- battery ---- */
void batt(struct batt*b){ b->pc=B_.pc; b->st=B_.st; b->mv=B_.mv; b->ma=B_.ma; } static u32 bt_seen; int batt_rows(char v[5][64],const char*l[5]){ bt_seen=msnow()|1; return bat_rows(v,l); }
/* Every 1.5 s the power chip is asked whether there is power and whether it charges: the symbol follows at once, also with a charger that tells nothing over USB. The same look
 * finds a cable that the player was not told of, and a computer that did not see the device */
static void pwr_pass(u32 n){ static u32 t,again,kick; static int sig=-1,up,dn; if(again&&(int)(n-again)>=0){ again=0; bat_take(); ui_dirty(); } if(n-t<1500) return; t=n; int q[4]; if(!bat_reg(0,q)){ pw_usb=-1; return; }
    int us=q[0]>>5&1,in=us|q[0]>>7,s=in|(q[1]>>5&2); if(s!=sig){ if(sig>=0){ bat_take(); again=(n+2500)|1; ui_dirty(); } if(sig>=0&&us&&!pw_usb) kick=(n+8000)|1; sig=s; } pw_usb=us;
    if(!home_ctx||booting_()||uw_run){ up=dn=0; return; } char b[24]; uread(UG "state",b,24); int conf=!strncmp(b,"CONFIGURED",10); up=conf&&!cn.plug?up+1:0; dn=!in&&cn.plug&&!conf?dn+1:0; if(up>1){ up=0; c_in((void*)home_ctx); ui_dirty(); } if(dn>1){ dn=0; c_out((void*)home_ctx); ui_dirty(); }
    if(kick&&(int)(n-kick)>=0){ kick=0; if(us&&!ulive()&&uw_want<0) usb_sel(U_KICK); } }
/* battery low: a dialog, once for each time it runs down, as soon as somebody can see it */
static void low_cb(int id,struct dlg*d){ dlg_close(); }
static int free_(void){ static u32 t0; if(!t0) t0=msnow()|1; struct page*p=nav_top(); return msnow()-t0>12000&&p&&!(p->c->flags&PF_GUIDE)&&s_screen()&&!s_locked()&&!dlg_on()&&!shell_open()&&!shutting&&!booting_(); }
static void low_pass(void){ static int told; struct dlg*g=dlg_cur(); int bat=B_.pc>=0&&B_.st!=1&&!B_.in; if(!bat||B_.pc>17){ if(told&&(B_.in||B_.pc>17)) told=0; if(g&&g->fn==low_cb) dlg_close(); return; } if(told||B_.pc>15||!free_()) return; told=1; char b[16]; snprintf(b,16,"%d%%",B_.pc); dlg_new(T("电量低","Battery low"),T("请及时充电。","Please charge the player.")); dlg_add(D_BIG,0,b); dlg_btn(1,1,T("知道了","OK")); dlg_show(low_cb); }
/* ---- performance mode: 1200 MHz at the usual voltage. ap80oc does it; the file says that it is wanted, and is taken away when a start with it did not get through ---- */
#define PFF "/data/ap80_perf"
static int pf_want=-1; static u32 pf_t; int perf_busy(void){ return pf_want>=0; } int perf_get(void){ static u32 t; static int v=-1; if(pf_want>=0){ v=-1; return pf_want; } if(v<0||msnow()-t>3000){ struct kst s; t=msnow(); v=k_lstat(PFF,&s)>=0; } return v; }
void perf_set(int on){ if(pf_want>=0) return; k_unlink("/tmp/perf.res"); pf_want=on; pf_t=msnow(); s_cmd(on?"/usr/bin/ap80oc perf on >/dev/null 2>&1 &":"/usr/bin/ap80oc perf off >/dev/null 2>&1 &"); ui_dirty(); }
static i64 slept(void){ struct{ long s,n; } a={0,0},b={0,0}; S2(4263,7,&a); S2(4263,1,&b); return (i64)(a.s-b.s)*1000+(a.n-b.n)/1000000; }
static void pfx_cb(int id,struct dlg*d){ dlg_close(); }
static void perf_pass(u32 n){ if(pf_want>=0){ char b[60]; if(slurp("/tmp/perf.res",b,60)>0||n-pf_t>20000){ int ok=!strncmp(b,"ok",2),on=pf_want; pf_want=-1; ui_dirty(); toast(!ok?T("设置失败，保持 1008 MHz","Failed, stays at 1008 MHz"):on?T("性能模式已打开","Performance mode is on"):T("性能模式已关闭","Performance mode is off")); } }
    static u32 t,chk; static i64 sl=-1; if(n-t<1000) return; t=n; i64 s=slept(); if(sl>=0&&s-sl>300&&perf_get()) chk=(n+3000)|1; sl=s; if(chk&&(int)(n-chk)>=0){ chk=0; s_cmd("/usr/bin/ap80oc perf check >/dev/null 2>&1 &"); }      /* the clock is looked at after a sleep */
    static int bad=-1; if(bad<0){ struct kst k; bad=k_lstat(PFF "_off",&k)>=0; } if(bad&&free_()){ bad=0; k_unlink(PFF "_off"); dlg_new(T("性能模式已关闭","Performance mode is off"),T("上次以 1200 MHz 启动没有完成，已恢复 1008 MHz。","The last start at 1200 MHz did not get through. Back at 1008 MHz.")); dlg_btn(1,1,T("知道了","OK")); dlg_show(pfx_cb); } }
/* ---- choices ---- */
int al_get(void){ return al_cur(); } void al_set(int i){ if(i<6) sset(15,al_s[i]); sset(14,i<6); }
const char*al_name(int i){ static const char*const z[7]={"30 秒","1 分钟","5 分钟","10 分钟","15 分钟","30 分钟","永不"},*const e[7]={"30 s","1 min","5 min","10 min","15 min","30 min","Never"}; return zh?z[i]:e[i]; }
int ao_get(void){ return off_cur(); } void ao_set(int i){ off_set(i); } const char*ao_name(int i){ static const char*const z[6]={"10 分钟","15 分钟","30 分钟","1 小时","2 小时","永不"},*const e[6]={"10 min","15 min","30 min","1 h","2 h","Never"}; return zh?z[i]:e[i]; }
/* ---- search ---- */
int scan_gen,sd_gen; int scan_run(void){ return BG.run; } void scan_go(int type){ bg_scan((void*)1,(void*)home_ctx,type); }
/* The player tells of a new card only now and then (not while one of its own pages is open, for instance), so the card is watched here: whenever one is there
 * that was not there before, also after the start and after the cable has given it back, it is searched if it holds something else than at the last search or
 * if no song is known at all */
static void scan_pass(void){ if(!home_ctx||booting_()) return; u32 n=msnow(); { static int was,again; static u32 t; if(n-t>=700){ t=n; int is=sd_present(); if(is&&!was){ sd_gen++; ui_dirty(); BG.want=1; BG.t=n-1300; again=4; } if(!is&&BG.want==1) BG.want=0; was=is; if(is&&BG.lost&&again>0){ again--; BG.want=1; BG.t=n; } BG.lost=0; } }
    if(BG.save&&fp_st>1){ BG.save=0; if(fp_st==2){ int f=k_open(FPF,1|0x100|0x200,0644); if(f>=0){ k_write(f,fp_v,16); k_close(f); } } fp_st=0; }
    if(BG.want==1&&n-BG.t>2500&&!BG.run&&!BG.save&&cn.usb!=C_DISK){ BG.want=2; fp_ask(); } if(BG.want==2&&fp_st>1){ int go=fp_st==2&&(!fp_same()||CALL(0x6d87c0,int,const u16*)((const u16*)0x92cd20)<=0); if(fp_st==3) BG.lost=1; fp_st=0; BG.want=0; if(go&&sd_present()&&cn.usb!=C_DISK) scan_go(1); }
    if(BG.run&&SC[5]==1&&n-BG.t>400){ int ty=BG.run,stop=SC[9]; CALL(0x4d2860,int,void)(); BG.run=0; scan_gen++; ui_dirty(); if(!stop&&ty==1){ BG.save=1; fp_ask(); } } }
/* ---- about, clock, storage, update: for the settings ---- */
static struct{ char sn[80],ver[24],kv[70],kb[70]; } A;
struct uts{ char s[6][65]; }; struct sinfo{ long up; unsigned long ld[3],total,free,sh,buf,tsw,fsw; unsigned short procs,pad; unsigned long th,fh; unsigned unit; char f[8]; };
static void about_load(void){ memset(&A,0,sizeof A);
    char s[72]; memset(s,0,sizeof s); int n=CALL(0x468460,int,const char*,char*,int,int)((const char*)0x9098d4,s,64,1);  /* the player's own serial number routine: AP80 + chip number + check digit */
    if(n>4&&n<64){ for(int i=0;i<n;i++) if(s[i]<33||s[i]>126) s[i]=0; if(strlen(s)>4) strcpy(A.sn,s); }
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
    if(!ok) CALL(0x467200,int,char*)(c); }
int stor(int w,struct stor*s){ memset(s,0,sizeof *s); s->in=w||sd_present(); s->ok=FS[w].ok; s->total=FS[w].t; s->free=FS[w].f; s->st=SU[w].st; for(int i=0;i<4;i++) s->k[i]=SU[w].b[i]; return s->in; }
void stor_ask(void){ su_open(); fs_ask(); } static u32 su_seen_; void stor_look(void){ su_seen_=msnow(); }
static void stor_pass(void){ static int v; su_pass(su_seen_&&msnow()-su_seen_<700); if(su_ver!=v||fs_ver!=su_seen){ v=su_ver; su_seen=fs_ver; ui_dirty(); } }
int upd_look(char*v,int z){ up_look(); snprintf(v,z,"%s",UP.v); return UP.ok; }
/* the updater formats the internal storage, upkeep.sh puts a copy on the card first: 0 there is room, else how much is needed and free */
int upd_room(char*need,char*fr){ struct kst z; if(up_skip||!sd_present()||k_lstat("/tmp/recnew",&z)==0) return 1; char p[PMAX]="/data"; up_sum=0; up_n=0; up_scan(p,0); u64 f=0,t=0; if(freespace(SD,&f,&t)) return 1; i64 n=up_sum+(5<<20); if((i64)f>=n) return 1; fsize(need,n); fsize(fr,f); return 0; }
void s_awake(void){ int*w=IDLE; if(w&&s_screen()) w[17]=0; }
static int lw_=-1; int lockbg(void){ int v=gset(74); if(lw_<0){ struct kst s; lw_=k_stat("/data/ap80_lockwall",&s)>=0; } return v==1&&lw_?3:v; }
void lockbg_set(int v){ lw_=v==3; if(lw_){ int f=k_open("/data/ap80_lockwall",1|0x100,0644); if(f>=0) k_close(f); } else k_unlink("/data/ap80_lockwall"); sset(74,v==3?1:v); }
void upd_skip(void){ up_skip=1; int f=k_open("/tmp/upkeep.skip",1|0x100,0644); if(f>=0) k_close(f); }
void upd_go(void){ CALL(0x424d40,int,int)(0); CALL(0x467280,int,void)(); }
int sd_there(void){ return sd_present(); }
/* ---- files and tasks for their programs ---- */
int f_list(const char*p,char**o,int*n){ return listdir(p,o,n); } int f_cmp(const char*a,const char*b){ return cmpn(a,b); } int f_mkdir(const char*p){ return k_mkdir(p); } int f_writable(const char*p){ return writable(p); } int f_space(const char*p,u64*a,u64*b){ return freespace(p,a,b); } const char*f_err(int e){ return errstr(e); }
int fj_go(int op,int n,char**src,const char*dst){ if(job.run) return -1; memset(&job,0,sizeof job); job.op=op; job.n=n; job.src=src; snprintf(job.dst,PMAX,"%s",dst?dst:""); job.run=1; unsigned long th; if(pthread_create(&th,0,worker,0)){ job.run=0; return -12; } pthread_detach(th); return 0; }
void fj_get(struct fjob*j){ *j=(struct fjob){job.run,job.done,job.scanning,job.ask,job.cancel,job.err,job.nf,job.skipped,job.op,job.cur,job.tot,job.name,job.errname}; } void fj_ans(int a){ job.ask=0; __sync_synchronize(); job.ans=a; } void fj_cancel(void){ job.cancel=1; } void fj_end(void){ if(!job.done) return; for(int i=0;i<job.n;i++) free(job.src[i]); free(job.src); job.src=0; job.n=0; job.run=0; }
void s_cmd(const char*c){ CALL(0x467200,int,const char*)(c); }
static u32 tk_t,tk_p; void tk_first(void){ TK.hn=0; TK.c1=0; tk_mem(); tk_note(); tk_procs(); tk_t=tk_p=msnow(); }
void tk_step(int procs){ u32 n=msnow(); if(n-tk_t>=1000){ tk_t=n-tk_t>3000?n:tk_t+1000; tk_mem(); tk_note(); ui_dirty(); } if(procs&&n-tk_p>=1500){ tk_p=n; tk_procs(); ui_dirty(); } }
void tk_get(struct tkinfo*t){ *t=(struct tkinfo){TK.total,TK.free,TK.cach,TK.buf,TK.shm,TK.anon,TK.cpu,TK.n,TK.all,TK.hn,TK.h}; } int tk_proc(int i,struct task*t){ if(i<0||i>=TK.n) return 0; *t=(struct task){TK.p[i].pid,TK.p[i].kb,TK.p[i].nm,tk_name(TK.p[i].nm)}; return 1; }
/* ---- power ---- */
#define PW (*(int*)0x11704cc)
static int reboot_; static volatile int needrel; static u32 mclose,mopen;
static u32 keyms(void){ return CALL(0x462e80,u32,void)(); }
static void spinner(void){ if(shutting) return; shutting=1; int p=fork(); if(!p){ setsid(); for(int i=3;i<256;i++) k_close(i); execl("/usr/bin/lcdctl","lcdctl","spin",(char*)0); _exit(1); } if(p<0) shutting=0; }
static void shut_begin(int a){ CALL(0x435100,void,int)(a); spinner(); }
void pw_go(int r){ for(int i=0;i<40&&CALL(0x472ee0,int,void)();i++) nap(50); if(r&&!poke_open(0x90cafc,16)) strcpy((char*)0x90cafc,"reboot"); reboot_=r; CALL(0x4730c0,void,void)(); CALL(0x43bc20,void,void)(); }
/* key held; the message repeats about ten times a second */
static int pw_long(void){ if(needrel||shutting) return 1; if(++PW<3) return 1; PW=0; if(!CALL(0x464d60,int,void)()){ CALL(0x43b020,void,void)(); CALL(0x464be0,int,void)(); } needrel=1; mopen=keyms(); shell_power(); CALL(0x424900,void,void)(); return 1; }
void pw_free(void){ mclose=keyms()+30; *(int*)0xb6db7c=0; *(int*)0xb6db80=0; PW=0; }
/* key messages: what belongs to the held power key goes no further; the menus of the shell come first */
static int stale(int*e){ u32 t=e[4]; if(needrel&&e[2]==0x4000){ if(e[1]==2) needrel=0; return 1; } if(shell_key(e[2],e[1])) return 1; return mclose&&t-mopen<=mclose-mopen; }
static int key1(void*c,int*e){ return e&&stale(e)?0:CALL(0x44fc00,int,void*,int*)(c,e); } static int key2(void*c,int*e){ return e&&stale(e)?0:CALL(0x44fd60,int,void*,int*)(c,e); }
static void power_init(void){ static const u32 lp[10]={0x3c100117,0x8e0304cc,0x24620001,0x28440015,0x10800104,0xae0204cc,0x24630002,0xae0304cc,0x1000ffe0,0x24030001}; for(int i=0;i<10;i++) if(((u32*)0x4d1f6c)[i]!=lp[i]) return; if(*(u32*)0x43bc28!=0x0c10d440||*(u32*)0x43bc2c!=0x24040004||*(u32*)0x43bc20!=0x27bdffe0||strcmp((char*)0x90cafc,"poweroff")||*(u32*)0x463840!=0x2484cafc) return;
    static const u32 tb[8]={0x90932c,0x909334,0x90933c,0x909344,0x908f2c,0x908f34,0x908f3c,0x908f44}; for(int i=0;i<8;i++) if(*(u32*)tb[i]!=(i<4?0x44fc00:0x44fd60)) return; if(poke_open(0x4d1f6c,24)||poke_open(0x43bc28,4)||poke_open(0x504610,16)||poke_open(0x908f2c,0x420)) return;
    u32 f=(u32)pw_long; poke(0x4d1f6c,0x3c190000|f>>16); poke(0x4d1f70,0x37390000|(f&0xffff)); poke(0x4d1f74,0x0320f809); poke(0x4d1f78,0); poke(0x4d1f7c,0x1000ffe4); poke(0x4d1f80,0x00401821); poke_close(0x4d1f6c,24); poke_jump(0x504610,shut_begin); poke(0x43bc28,0x0c000000|0x504610>>2); poke_close(0x43bc28,4); poke_close(0x504610,16); for(int i=0;i<8;i++) poke(tb[i],(u32)(i<4?key1:key2)); }
/* ---- start ---- */
static void*q_create(void*ctx,const char*n){ home_ctx=ctx; return CALL(0x508b20,void*,void*,const char*)(ctx,n); }      /* the first thing that is made with the player's context */
static void ctx_init(void){ static const u32 at[2]={0x4d58bc,0x4d5b2c}; for(int i=0;i<2;i++) if(*(u32*)at[i]!=(0x0c000000|0x508b20>>2)) return; if(poke_open(0x504660,16)||poke_open(0x4d58bc,0x274)) return; poke_jump(0x504660,q_create); poke_close(0x504660,16); for(int i=0;i<2;i++) poke(at[i],0x0c000000|0x504660>>2); poke_close(0x4d58bc,0x274); }
static void boot_init(void){ if(*(u32*)0x4712dc!=(0x0c000000|0x4556e0>>2)||*(u32*)0x4712e4!=(0x0c000000|0x455800>>2)||poke_open(0x504750,16)||poke_open(0x4712dc,12)) return; poke_jump(0x504750,boot_begin); poke_close(0x504750,16); poke(0x4712dc,0x0c000000|0x504750>>2); poke(0x4712e4,0); poke_close(0x4712dc,12); }
void sys_init(void){ path_init(); power_init(); ctx_init(); boot_init(); conn_init(); usb_init(); lock_init(); wake_init(); if(*(u32*)0x4d3040==0x3c02004d&&!poke_open(0x4d3040,16)){ poke_jump(0x4d3040,bg_scan); poke_close(0x4d3040,16); } notes_init(); shell_init(); }
static void trim_pass(void){ static u32 t; static int done; if(!touch_idle()||booting_()||job.run){ t=msnow(); done=0; return; } if(!done&&msnow()-t>4000){ done=1; malloc_trim(0); } }
int sys_yield(void){ return 0; }
void dbg(void); void sys_pass(void){ { static int L=-99; int l=gset(5); if(l!=L){ L=l; ui_lang(); s_strs_drop(); ui_dirty(); } } static u32 t; static int first=1; wakefix(); wake_pass(); if(!home_ctx) return; notes_pass(); u32 n=msnow(); if(n-t<120) return; t=n; if(first){ first=0; if(!nav_top()) nav_open(&home_page,0,NAV_NONE); ui_lang(); ui_look(); int i=off_cur(); if(i<5&&gset(12)!=off_m[i]) off_set(i); if(gset(9)) sset(9,0); if(gset(7)!=1) sset(7,1); if(gset(19)) sset(19,0); }
    dbg(); conn_pass(); scan_pass(); stor_pass(); mm_pass(); trim_pass(); { static int pl=-1; if(pl!=cn.plug){ if(pl>=0&&n-b_t<28500) b_t=n-28500; pl=cn.plug; } } if(!b_n||n-b_t>(bt_seen&&n-bt_seen<1500?3000u:30000u)){ bat_take(); ui_dirty(); } pwr_pass(n); low_pass(); perf_pass(n); int v=vol_get(); if(v!=vol_last){ if(vol_last>=0) shell_volume(); vol_last=v; } ui_after(1000); }
#ifdef DBG
void t_bt(int on){ int e[4]={0,0,on,0}; c_bt((void*)home_ctx,e); }
#endif
