/* What talks with the player program, the kernel and the chips: settings, connections, light, sleep, sound threads, memory, files, search.
 * No drawing in here. Addresses are those of hiby_player in this firmware; every place that is changed is compared first. Included by sys.c. */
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
#define SD "/mnt/sd_0"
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
extern int pthread_create(void*,const void*,void*(*)(void*),void*); extern int pthread_detach(unsigned long);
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
static void fs_ask(void){ if(__sync_val_compare_and_swap(&fs_run,1,2)) return; fs_run=1; unsigned long th; if(pthread_create(&th,0,fs_thr,0)) fs_run=0; else pthread_detach(th); }
/* ---- connections ---- */
static struct{ int plug,usb,bt; } cn;
static int q_n(void){ return !!cn.usb+cn.bt; }
static int audio_busy(void){ return cn.usb==C_DAC||cn.bt; }
extern int waitpid(int,int*,int); extern void*signal(int,void*);
#define UW(n,v) CALL(0x6e6d40,int,const char*,const char*)(n,v)      /* /sys/class/android_usb/android0/n */
static int umode(void){ return CALL(0x423e40,int,int)(8); }
static void usb_shell(void){ int p=fork(),s; if(!p){ setsid(); if(fork()) _exit(0); for(int i=1;i<32;i++) signal(i,0); { u32 m[4]={0,0,0,0}; rsc(4195,3,(long)m,0,16,0,0); }      /* else Ctrl-C may do nothing in the shell */
    for(int i=3;i<256;i++) k_close(i); execl("/usr/bin/usbdebug.sh","usbdebug.sh",(char*)0); _exit(1); } if(p>0) waitpid(p,&s,0); }
/* The mode is changed on a thread of its own, one step after the other: with a cable plugged in the kernel may take its time to let go of the old
 * function, and the screen must not wait for that. */
#define UG "/sys/class/android_usb/android0/"
extern int usleep(unsigned);
static int uread(const char*p,char*b,int n){ *b=0; int f=k_open(p,0,0); if(f<0) return -1; int r=S3(4003,f,b,n-1); k_close(f); if(r<0) r=0; b[r]=0; return r; }
static int ulive(void){ char b[32]; uread(UG "state",b,32); return !strncmp(b,"CONNECTED",9)||!strncmp(b,"CONFIGURED",10); }
static int ulun(void){ char b[80]; return (uread(UG "f_mass_storage/lun/file",b,80)>0&&b[0]=='/')||(uread(UG "f_mass_storage/lun1/file",b,80)>0&&b[0]=='/'); }
static int upid(const char*f){ char b[16]; int p=0; return uread(f,b,16)>0&&sscanf(b,"%d",&p)==1&&p>2?p:0; }
static void uend(void){ char c[40],m[40]; int p=upid("/tmp/usbdebug.pid"),q=upid("/tmp/usbsh.pid"); if(!p) return; snprintf(c,40,"/proc/%d/cmdline",p); int n=uread(c,m,40); for(int i=0;i<n-1;i++) if(!m[i]) m[i]=' '; if(n<=0||!strstr(m,"usbdebug")) return;
    S2(4037,p,15); if(q) S2(4037,q,1); for(int i=0;i<15&&(S2(4037,p,0)>=0||(q&&S2(4037,q,0)>=0));i++) usleep(50000); k_unlink("/tmp/usbdebug.pid"); k_unlink("/tmp/usbsh.pid"); }
/* The player's own way to end the USB sound card waits for its threads without a limit; when one of them hangs, every later change of the mode would hang behind it. Here it is
 * only called when they have ended */
static int dac_stop(int ms){ volatile int*quit=(int*)0x1193b14,*a=(int*)0x1193b18,*b=(int*)0x118feb0; if(!*a&&!*b) return 1; *quit=1; for(;ms>0&&(*a||*b);ms-=20) usleep(20000); return !*a&&!*b; }
/* The kernel gives new numbers to the strings of the sound card and of the serial port at every change and never takes one back: after some dozens of changes there are none
 * left and nothing can be switched on any more. The counter goes back before that; only one function is in use at a time. Everything is checked first. */
static void ustrings(void){ static volatile u32*m[3]; int f=k_open("/dev/mem",2,0); if(f<0) return; extern void*mmap(void*,unsigned long,int,int,int,long); u32 a=0x59a50c; volatile u32*p=0; for(int i=0;i<3;i++){ char*q=mmap(0,8192,3,1,f,(long)(a&~4095u)); if(q==(char*)-1) break; m[i]=(u32*)q; p=(u32*)(q+(a&4095)); if(i==2){ volatile u8*n=(u8*)p; if(*n>200&&*n<=254) *n=60; break; }
        u32 v=*p; if(i==1){ u32 en=p[2]&255,d=p[3]; if(en>1||d>3) break; } if(v<0x80600000||v>=0x83fff000||v&3) break; a=v-0x80000000+(i?52:12); } k_close(f); for(int i=0;i<3;i++) if(m[i]){ S2(4091,(u32*)m[i],8192); m[i]=0; } }
static volatile int uw_want=-1,uw_run,uw_busy,pw_usb=-1;      /* pw_usb: is there power on the USB port (-1: not known) */
static int ufn(const char*w){ char b[40]; if(uread(UG "enable",b,40)<0) return 1; if(b[0]!='1') return 0; uread(UG "functions",b,40); return !w||!strncmp(b,w,strlen(w)); }
#define U_KICK 16        /* off and on again: the computer did not see the device */
static void uapply(int v){ char fn[40]; if(v==U_KICK){ if(ulive()) return; CALL(0x6e7280,void,void)(); usleep(500000); CALL(0x6e7240,void,void)(); return; } int live=ulive(); uread(UG "functions",fn,40); int ms=!strncmp(fn,"mass_storage",12); if(!strncmp(fn,"acm",3)) uend();
    CALL(0x468820,void,int)(0); if(dac_stop(2500)) CALL(0x6e89e0,void,void)();
    if(ms&&v!=1){ CALL(0x465080,int,void)(); for(int i=0;i<30&&ulun();i++) usleep(50000); }      /* the card goes back to the player before the drive disappears */
    if(live){ CALL(0x6e7280,void,void)(); usleep(300000); for(int i=0;i<34&&ulive();i++) usleep(50000); }      /* the computer has to see that the old device has gone */
    ustrings(); for(int k=0;k<4;k++){ if(k){ CALL(0x6e7280,void,void)(); usleep(200000*k); }
    if(v!=3){ CALL(0x4688c0,int,int)(v); if(ufn(0)) return; continue; }
    CALL(0x6e7280,void,void)(); CALL(0x464920,void,void)();
    UW("bDeviceClass","239"); UW("bDeviceSubClass","2"); UW("bDeviceProtocol","1"); UW("idVendor","0525"); UW("idProduct","a4a7"); UW("f_acm/instances","1"); UW("functions","acm"); CALL(0x6e7240,void,void)(); if(ufn("acm")) break; } if(v==3) usb_shell(); }
/* with a cable in: has the computer found the device? If not, it is taken off the line for a moment and put back, twice at most */
static void ucheck(void){ for(int k=0;k<2;k++){ for(int i=0;i<50;i++){ usleep(100000); if(uw_want>=0||pw_usb!=1||ulive()) return; } uapply(U_KICK); } }
static void*uw_thr(void*x){ for(;;){ int v=__sync_lock_test_and_set(&uw_want,-1); if(v>=0){ uw_busy=1; uapply(v); uw_busy=0; if(v!=U_KICK) ucheck(); continue; } uw_run=0; __sync_synchronize(); if(uw_want<0||!__sync_bool_compare_and_swap(&uw_run,0,1)) return 0; } }
static int usb_sel(int v){ uw_want=v; __sync_synchronize(); if(!__sync_bool_compare_and_swap(&uw_run,0,1)) return 0; unsigned long th; if(pthread_create(&th,0,uw_thr,0)) uw_thr(0); else pthread_detach(th); return 0; }
/* cable plugged in: the dock protocol stays off in this mode */
static void usb_dock(int on){ if(on&&umode()==3) return; CALL(0x468820,void,int)(on); }
#define DACF ((volatile int*)0x1170528)        /* format, its rate, page is up */
static void c_awake(void){ CALL(0x472a80,int,int,int)(20,cn.usb==C_DISK||cn.usb==C_DAC||cn.bt); }
static void c_quiet(void){ CALL(0x42e5c0,void,void)(); CALL(0x439c60,int,void*,const char*)(home_ctx,(const char*)0x908984); if(CALL(0x439a20,void*,void*,const char*)(home_ctx,"vg_dialog_headset_insert")) CALL(0x439c60,int,void*,const char*)(home_ctx,"vg_dialog_headset_insert"); }        /* music stops, radio closes, with its question for headphones */
static void bt_off(int drop){ if(!cn.bt&&!drop) return; cn.bt=0; CALL(0x4233e0,void,int,int)(37,0); void*d=CALL(0x475700,void*,void)(); if(d) CALL(0x4652c0,int,void*)(d); c_awake(); }
static void bt_on(void){ if(cn.bt) return; c_quiet(); cn.bt=1; CALL(0x4233e0,void,int,int)(37,1); c_awake(); CALL(0x43b020,void,void)(); }
/* the player's routine waits up to 5 s for the device file, with the screen standing still: it is only called when the file is there */
static int dac_wait; static void dac_go(void){ struct kst s; if(!dac_wait||k_lstat((const char*)0x98902c,&s)<0) return; dac_wait=0; CALL(0x465100,int,void)(); }
static void c_usb(int k){ if(k==cn.usb) return; int o=cn.usb; cn.usb=k;
    if(o==C_DISK){ CALL(0x465080,int,void)(); ((int*)home_ctx)[83]=0x908a30; } else if(o==C_DAC){ DACF[2]=0; dac_wait=0; if(dac_stop(400)) CALL(0x4650c0,int,void)(); } else if(o==C_DOCK) CALL(0x468820,void,int)(0);
    if(k==C_DISK){ const unsigned short*s=CALL(0x423e40,const unsigned short*,int)(81); if(s&&*s) CALL(0x4503c0,int,void*)(home_ctx); else { CALL(0x42e5c0,void,void)(); CALL(0x44f860,int,void*,const char*)(home_ctx,(const char*)0x928a14); } }
    else if(k==C_DAC){ if(cn.bt) bt_off(1); c_quiet(); CALL(0x4f1c20,void,void*)(home_ctx); DACF[0]=0; DACF[2]=1; dac_wait=1; dac_go(); }
    else if(k==C_DOCK) CALL(0x468820,void,int)(1);
    c_awake(); }
static int c_want(void){ static const u8 m[4]={C_DAC,C_DISK,C_DOCK,C_TTY}; int v=umode(); return !cn.plug||v<0||v>3?C_NONE:m[v]; }
/* messages of the player: cable in, cable out, Bluetooth audio from a phone comes or goes */
static void mm_plug(void); static int c_in(void*ctx){ home_ctx=ctx; if(!cn.plug) mm_plug(); cn.plug=1; c_usb(c_want()); return 0; }
static int c_out(void*ctx){ home_ctx=ctx; cn.plug=0; c_usb(C_NONE); return 0; }
static int c_bt(void*ctx,int*e){ home_ctx=ctx; if(!e[2]) bt_off(0); else if(cn.usb==C_DAC) bt_off(1); else bt_on(); CALL(0x497b40,void,void)(); return 0; }
/* is the device busy with something that a pop-up should not disturb / is the USB sound card in use: the player looked for the pages */
static int c_any(void*ctx){ return cn.usb==C_DISK||audio_busy(); }
static int c_dac(void*ctx,const char*n){ return cn.usb==C_DAC; }
/* everything that starts music goes through this queue: only "pause" and "stop" get by while the sound chip is taken */
void bt_toggle(void),bt_skip(int d);
static int c_cmd(int c,int a){ if(cn.bt){ u32 ra=(u32)__builtin_return_address(0); if(ra==0x4d21f4||ra==0x4d23c8) bt_toggle(); else if(c==12) goto go; return 0; }      /* the key "play" */
    if(audio_busy()&&c!=5&&c!=12) return 0; go:; int m[2]={c,a}; return CALL(0x44ee40,int,void*,void*,int)(*(void**)0xac20b8,m,8); }
static int khz(char*b,int r){ return r%1000/100?sprintf(b,"%d.%d kHz",r/1000,r%1000/100):sprintf(b,"%d kHz",r/1000); }
static void dac_line(char*b){ int f=DACF[0],r=f?DACF[1]:*(volatile int*)0x118fe8c,n=*(volatile int*)0x118fe90; char k[24]; if(r<8000){ strcpy(b,T("等待播放","Waiting for sound")); return; }
    if(r>=2800000){ sprintf(b,"DSD%d · 1 bit / %d.%d MHz · %d kbps",(r+20000)/44100,r/1000000,r/100000%10,r/500); return; } khz(k,r); if(n<8||n>32) n=24;
    b+=sprintf(b,"%d bit / %s · %d kbps",n,k,(int)((i64)r*n*2/1000)); if(f==1||f==2) strcpy(b," · MQA"); else if(f==3) strcpy(b," · OFS"); }
/* from the page 4e6e40: a source with the maker's own app (UAT) has its rate elsewhere and is started from here */
static void bt_line(char*b){ static const char*const nm[5]={"SBC","aptX","LDAC","UAT","AAC"}; const char*u=CALL(0x468fc0,const char*,void)(); int t,r; char k[24];
    if(u&&(!strcmp(u,"Open")||!strcmp(u,"Start"))){ char s[64]; memset(s,0,64); CALL(0x6eb2e0,int,char*)(s); if(strcmp(s,"connected")) CALL(0x6eb0a0,int,const char*)("connected"); t=3; r=CALL(0x468fa0,int,void)(); } else { t=CALL(0x4657e0,int,void)(); r=CALL(0x468ac0,int,void)(); }
    b+=sprintf(b,"%s",t>=0&&t<5?nm[t]:nm[0]); if(r>=8000){ khz(k,r); sprintf(b,t==3?" · %s":" · 16 bit / %s",k); } }
static const char*c_title(int k){ static const char*const z[5]={"","已连接为USB大容量存储","已连接为USB DAC","已连接为USB底座","已连接为USB串口"},*const e[5]={"","Connected as USB mass storage","Connected as USB DAC","Connected as USB dock","Connected as USB serial port"}; return zh?z[k]:e[k]; }
void k_act_old(void*c,int a); __asm__(".text\n.set push\n.set noreorder\n.globl k_act_old\n.hidden k_act_old\n.ent k_act_old\nk_act_old:\n addiu $29,$29,-56\n sw $16,32($29)\n addiu $16,$0,1\n sw $18,40($29)\n lui $25,0x4d\n ori $25,$25,0x1b10\n jr $25\n nop\n.end k_act_old\n.set pop\n");
static void k_act(void*c,int a){ if(cn.bt){ if(a==2) bt_skip(1); else if(a==3) bt_skip(-1); return; } k_act_old(c,a); }
/* ---- light and automatic lock ---- */
#define BLP ((const char*)0x90d01c)      /* .../pwm-backlight.0/brightness */
#define IDLE (*(int**)0x116f418)         /* idle thread: [14] on, [16] limit s, [17] seconds without touch */
static volatile float bl_lv=1,bl_to=1; static volatile int bl_full,bl_raw=-1,bl_hold,bl_in,bl_ms=300; static volatile u32 bl_t;
static void bl_put(void){ float x=bl_lv; int v=x>=1?bl_full:x<=0?0:(int)(bl_full*x*__builtin_sqrtf(x)+.5f); if(x>0&&v<1&&bl_full) v=1; if(v==bl_raw) return; char b[16]; int f=k_open(BLP,1|0x200,0); if(f<0) return; int n=snprintf(b,16,"%d",v); if(S3(4004,f,b,n)==n) bl_raw=v; k_close(f); }
static int bl_set(const char*p,int v){ (void)p; bl_full=v; if(bl_in){ bl_in=2; bl_hold=0; bl_lv=0; bl_to=1; bl_ms=340; bl_t=msnow(); return 0; } if(bl_hold) return 0; if(bl_to>=1) bl_lv=1; bl_raw=-1; bl_put(); return 0; }
/* the player lights the screen (the page is painted already); after system sleep two threads do so at the same time */
static void bl_on(int pc){ static u32 last; static volatile int one; if(__sync_lock_test_and_set(&one,1)) return; if(msnow()-last<600&&bl_to==1&&!bl_hold&&bl_raw>0){ __sync_lock_release(&one); return; } last=msnow(); bl_in=1; CALL(0x4646a0,void,int)(pc); if(bl_in!=2) bl_set(0,bl_full?bl_full:120); bl_in=0; __sync_lock_release(&one); }
static int bl_off0(const char*p,int v){ bl_lv=0; bl_raw=0; return CALL(0x6e1240,int,const char*,int)(p,v); }
/* down to dark; w: a touch meanwhile (the idle counter starts again) takes it back */
static volatile int bl_busy;
static int bl_down_(int ms,int*w){ bl_t=msnow(); bl_hold=1; float a=bl_lv; u32 t0=msnow(); for(;;){ int d=msnow()-t0; if(d<0||d>=ms) break; float x=(float)d/ms; bl_lv=a*(1-x*x*(3-2*x)); bl_put(); if(w&&!w[17]){ bl_to=1; bl_ms=200; bl_t=msnow(); bl_hold=0; return 0; } nap(8); } bl_lv=0; bl_put(); bl_t=msnow(); return 1; }
static int bl_down(int ms,int*w){ if(*(int*)0xa74aa0||!bl_full) return 1; if(__sync_lock_test_and_set(&bl_busy,1)){ for(int i=0;i<100&&bl_busy;i++) nap(8); return bl_lv<=0; }      /* the key message arrives on two ways */
    int r=bl_down_(ms,w); __sync_lock_release(&bl_busy); return r; }
/* in the player's own "screen off", before it locks: replaces a question for setting 74 */
static int bl_key(int id){ if(bl_lv>0) bl_down(260,0); return CALL(0x423e40,int,int)(id); }
/* time is up (idle thread) */
static void bl_idle(void){ int*w=IDLE; if(w){ w[17]=1; if(!bl_down(420,w)) return; w[17]=0; } CALL(0x43b080,void,void)(); }
static const short al_s[6]={30,60,300,600,900,1800};
/* one pass of the idle thread */
static void bl_tick(int ms){ static u32 pv; static int seen; CALL(0x463340,void,int)(ms); u32 n=msnow(); int d=n-pv; pv=n; if(d<0||d>60) d=60; int*w=IDLE; int on=CALL(0x464d60,int,void)();
    if(!seen&&w&&w[16]>0){ seen=1; int i=0; while(i<5&&al_s[i]<w[16]) i++; if(al_s[i]!=w[16]) CALL(0x4233e0,void,int,int)(15,al_s[i]); }       /* old value of the slider */
    if(bl_hold){ if(!on||(int)(n-bl_t)<700) return; bl_hold=0; bl_to=1; bl_ms=200; }      /* the player refused to switch off */
    if(!on||!bl_full) return;
    int dim=w&&w[14]&&w[16]>0&&w[17]*10>=w[16]*9; if(dim){ if(bl_to!=.42f){ bl_to=.42f; bl_ms=700; } } else if(bl_to!=1){ bl_to=1; bl_ms=220; }
    if(bl_lv!=bl_to){ float s=(float)d/bl_ms*(bl_to<1?.58f:1),x=bl_lv; if(x<bl_to){ x+=s; if(x>bl_to) x=bl_to; } else { x-=s; if(x<bl_to) x=bl_to; } bl_lv=x; bl_put(); } }
/* ---- choice of the time ---- */
static const char*const al_k[7]={"al_30s","al_1m","al_5m","al_10m","al_15m","al_30m","always_on"};
static int al_cur(void){ if(!CALL(0x423e40,int,int)(14)) return 6; int v=CALL(0x423e40,int,int)(15),i=0; while(i<5&&al_s[i]<v) i++; return i; }
/* text of the present value, from sys_set.ini (two places in the settings page) */
static int al_text(const char*f,const char*k,void*o,int n){ (void)k; return CALL(0x421c20,int,const char*,const char*,void*,int)(f,al_k[al_cur()],o,n); }
/* ---- sleep and sound ---- */
static volatile int rs_busy;
static void*rs_thr(void*x){ CALL(0x466ae0,int,void)(); __sync_synchronize(); rs_busy=0; return 0; }
/* the key that woke the system is still to come and would find the light on: it must not switch it off (instead of 0x43b080) */
static volatile u32 rs_t; static volatile int rs_new;
static int scr_off(void){ if(!CALL(0x464d60,int,void)()) return 0; if(rs_new){ if(msnow()-rs_t<900) return 0; rs_new=0; } if(bl_key(74)&&CALL(0x4d2840,int,void)()) CALL(0x46fd40,int,int)(337); CALL(0x464c60,void,void)(); return CALL(0x46f260,int,int,int,u32,int)(25,3000,0x4374c0,0); }
static int rs_run(void){ rs_t=msnow(); rs_new=1; *(volatile int*)0xa74aa0=0; CALL(0x464be0,void,void)(); rs_busy=1; unsigned long th; if(pthread_create(&th,0,rs_thr,0)) rs_thr(0); else pthread_detach(th); return 0; }
static int rs_sleep(void){ return rs_busy?0:CALL(0x466be0,int,void)(); }
/* Sound: the threads that hand samples to the sound chip or the Bluetooth coder go before everything else (nice -16), and while the page is painted
 * for the screen that comes on, the user interface steps behind the decoder too. */
#define GPR(id) (20-(int)S3(4096,0,id,0))
#define SPR(id,v) S3(4097,0,id,v)
static volatile u32 au_t; static volatile int au_on;
/* the player's import table: an entry leads to the loader until the first call through its stub, which puts the function there */
struct imp{ u32 slot,stub,first,f; }; static struct imp au_w={0xa51f38,0xa3dde0},au_r={0xa52034,0xa3e1d0},au_o={0xa51d38,0xa3d5e0};
static u32 au_fn(struct imp*m){ if(m->f) return m->f; *(volatile u32*)m->slot=m->first; return m->stub; }
static void au_back(struct imp*m,void*me){ u32 n=*(volatile u32*)m->slot; if(n!=(u32)me){ if(n!=m->first) m->f=n; *(volatile u32*)m->slot=(u32)me; } }
static void au_me(void){ static volatile int a,b; int id=(int)S3(4222,0,0,0); au_t=msnow(); au_on=1; if(id==a||id==b) return; b=a; a=id; if(GPR(id)>-16) SPR(id,-16); }
static long au_write(void*p,const void*b,unsigned long n){ au_me(); long r=CALL(au_fn(&au_w),long,void*,const void*,unsigned long)(p,b,n); au_back(&au_w,au_write); return r; }
static long au_read(void*p,void*b,unsigned long n){ au_me(); long r=CALL(au_fn(&au_r),long,void*,void*,unsigned long)(p,b,n); au_back(&au_r,au_read); return r; }
/* threads made in here (the Bluetooth plug-in has its own) keep the priority of the one that makes them */
static int au_open(void**p,const char*n,int s,int m){ int id=(int)S3(4222,0,0,0),o=GPR(id); if(o>-16) SPR(id,-16); int r=CALL(au_fn(&au_o),int,void**,const char*,int,int)(p,n,s,m); if(o>-16) SPR(id,o); au_back(&au_o,au_open); return r; }
static int(*wk_h)(void*,void*); static u32 wk_t; static int wk_on,wk_o;
static int wk_light(void*c,void*e){ if(!wk_on&&au_on&&msnow()-au_t<1000){ wk_o=GPR(0); SPR(0,wk_o+6); wk_on=1; wk_t=msnow(); } return wk_h(c,e); }
static void wake_pass(void){ if(wk_on&&msnow()-wk_t>900){ wk_on=0; SPR(0,wk_o); } }
static void wake_init(void){
    if(*(u32*)0x466c74==(0x0c000000|0x466ae0>>2)&&*(u32*)0x471ff0==(0x0c000000|0x466be0>>2)&&*(u32*)0x466afc==(0x0c000000|0x464be0>>2)&&!mprotect((void*)0x466000,4096,7)&&!mprotect((void*)0x471000,4096,7)&&!mprotect((void*)0x504000,4096,7)){
        poke_jump(0x504860,rs_run); poke_jump(0x504870,rs_sleep); poke(0x466afc,0); S3(4147,0x466afc,4,3); poke(0x466c74,0x0c000000|0x504860>>2); S3(4147,0x466c74,4,3); poke(0x471ff0,0x0c000000|0x504870>>2); S3(4147,0x471ff0,4,3);
        mprotect((void*)0x466000,4096,5); mprotect((void*)0x471000,4096,5); mprotect((void*)0x504000,4096,5); }
    if(*(u32*)0x43b080==0x27bdffe0&&*(u32*)0x43b0c8==0x3c060043&&*(u32*)0x43b0d4==0x24c674c0&&!mprotect((void*)0x43b000,4096,7)){ poke_jump(0x43b080,scr_off); mprotect((void*)0x43b000,4096,5); }
    if(*(u32*)0x909068==308&&*(u32*)0x90906c==0x4510e0&&!mprotect((void*)0x909000,4096,7)){ wk_h=(void*)0x4510e0; *(u32*)0x90906c=(u32)wk_light; mprotect((void*)0x909000,4096,5); }
    static struct{ struct imp*m; void*f; } t[3]={{&au_w,au_write},{&au_r,au_read},{&au_o,au_open}}; for(int i=0;i<3;i++){ struct imp*m=t[i].m; u32*q=(u32*)m->stub; if(q[0]!=(0x3c0f0000|(m->slot+0x8000)>>16)||q[1]!=(0x8df90000|(m->slot&0xffff))) continue; m->first=*(u32*)m->slot; if(m->first>=0xa3e2d0||m->first<0xa3d400) m->f=m->first; *(u32*)m->slot=(u32)t[i].f; } }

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
static const char*tk_name(const char*n){ static const char*const m[][3]={{"hiby_player","播放器与界面","Player and interface"},{"sys_server","系统服务","System service"},{"init","系统启动","System start"},{"bluetoothd","蓝牙服务","Bluetooth"},{"bluealsa","蓝牙音频","Bluetooth audio"},{"dbus-daemon","系统消息总线","Message bus"},{"udevd","设备管理","Device manager"},{"mdev","设备管理","Device manager"},{"wpa_supplicant","无线网络","Wireless network"},{"brcm_patchram_p","蓝牙驱动","Bluetooth driver"},{"hciattach","蓝牙驱动","Bluetooth driver"},{"sh","命令行","Shell"},{"adbd","调试服务","Debugging"},{"syslogd","系统日志","System log"},{"klogd","内核日志","Kernel log"},{"getty","登录终端","Login terminal"},{"usbdebug.sh","串口调试","Serial console"}}; for(u32 i=0;i<sizeof m/sizeof m[0];i++) if(!strcmp(n,m[i][0])) return zh?m[i][1]:m[i][2]; return n; }
/* ---- memory ---- */
enum{ MM_MIN=2048,MM_FREE=10240,MM_IDLE=6144,MM_CODE=5120 };
static int mm_put(const char*p,int v){ char b[16]; int f=k_open(p,1,0); if(f<0) return 0; int n=snprintf(b,16,"%d\n",v),r=S3(4004,f,b,n); k_close(f); return r==n; }
extern int malloc_trim(size_t);
static void mm_pass(void){ static u32 t; static int set=-1,first=1,was; u32 n=msnow(); int pl=CALL(0x42bec0,int,void)()==0; if(!first&&n-t<4000&&pl==was) return; t=n;
    if(first){ first=0; mm_put("/proc/self/oom_score_adj",-800); mm_put("/proc/sys/vm/min_free_kbytes",MM_MIN); }
    if(pl!=was){ was=pl; malloc_trim(0); }
    char b[2048]; if(rdfile("/proc/meminfo",b,sizeof b)<=0) return; int fr=mi_get(b,"MemFree:"),file=mi_get(b,"Buffers:")+mi_get(b,"\nCached:")-mi_get(b,"Shmem:"),map=mi_get(b,"Mapped:");
    /* pages in use as program code are left alone, and a little for the files being read */
    int keep=map>MM_CODE?map:MM_CODE,want=pl||cn.usb||cn.bt?MM_FREE:MM_IDLE,x=fr+file-keep-1024; if(want>x) want=x; int e=want-MM_MIN; e=e<0?0:e&~511; if(set>=0&&e>set-1024&&e<set+1024&&(e||!set)) return;
    if(mm_put("/proc/sys/vm/extra_free_kbytes",e)) set=e; else set=e; }
/* before the cable's other side is told anything: give back what is not needed */
static void mm_plug(void){ malloc_trim(0); mm_put("/proc/sys/vm/drop_caches",1); }

/* ---- search ---- */
static struct{ int run,re,want,save,lost; u32 t,at; } BG;      /* run: 1 music, 2 books; re: the lists on the glass are to be built again */
#define SC ((volatile int*)0xa8cd50)            /* state of the worker: [2] stop, [5] over, [9] was stopped */
static void note2(const char*a,const char*b){ char t[260]; snprintf(t,260,"%s%s%s",a,*b?"\n":"",b); sys_toast(t); }
extern int locked(void);
/* The player looks through the whole card whenever one appears, also after every start. A card that holds as much as after the last search is not searched
 * again: used and total size are kept in a file. Asking the card for them can take a while, so a thread does it. */
#define FPF "/data/.scan_fp"
static volatile int fp_st; static u64 fp_v[2];          /* 1 asking, 2 known, 3 no answer */
static void*fp_thr(void*x){ u64 f=0,t=0; int r=sd_present()?freespace(SD,&f,&t):-1; fp_v[0]=t-f; fp_v[1]=t; __sync_synchronize(); fp_st=r?3:2; return 0; }
static void fp_ask(void){ if(fp_st==1) return; fp_st=1; unsigned long th; if(pthread_create(&th,0,fp_thr,0)) fp_st=3; else pthread_detach(th); }
static int fp_same(void){ u64 o[2]={0,0}; int f=k_open(FPF,0,0); if(f<0) return 0; int r=S3(4003,f,o,16); k_close(f); return r==16&&o[0]==fp_v[0]&&o[1]==fp_v[1]; }
static void*bg_scan(void*par,void*ctx,int type){ if(ctx) home_ctx=ctx; getlang(); if(!par&&type!=2){ if(BG.want!=2){ if(BG.want!=1) BG.t=msnow(); BG.want=1; } return 0; }      /* nobody asked for it */
    if(BG.run){ note2(T("正在后台扫描","Already searching"),T("进度见状态栏的转圈图标","The ring in the status bar turns until it is done")); return 0; }
    CALL(0x4225a0,int,void)(); CALL(0x4d2580,int,int)(type); BG.want=0; BG.run=type==2?2:1; BG.t=msnow(); return 0; }
static int in_player(void){ char s[80]; memset(s,0,80); CALL(0x4258a0,int,int,char*,int)(12,s,64); return !strcmp(s,"player"); }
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
        int ty=s.mode&0170000; if(ty==0040000) su_dir(w,p,n+1+l,depth+1); else if(ty==0100000){ i64 z=s.blocks*512; if(z<=0) z=s.size; SU[w].b[su_kind(nm)]+=z; } if(msnow()-t>500){ t=msnow(); su_ver++; } }
    free(b); k_close(f); p[n]=0; }
static void*su_thr(void*x){ int tid=S1(4222,0); S3(4097,0,tid,10); S3(4314,1,tid,2<<13|7); char*p=malloc(1200); for(int w=1;p&&w>=0&&!su_stop;w--){ if(SU[w].st==2) continue; if(!w&&!sd_present()) continue; memset(SU[w].b,0,sizeof SU[w].b); SU[w].st=1; strcpy(p,w?"/data":SD); su_dir(w,p,strlen(p),0); SU[w].at=msnow(); SU[w].st=su_stop?0:2; su_ver++; } free(p); __sync_synchronize(); su_run=0; return 0; }
static void su_go(void){ if(su_run) return; su_stop=0; su_run=1; unsigned long th; if(pthread_create(&th,0,su_thr,0)) su_run=0; else pthread_detach(th); }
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
/* ---- names in the language files ---- */
static struct{ int lang; char*t[2]; } SF={-1,{0,0}};
static char*sfile(int i){ static const char*const nm[2]={"sys_set.ini","exception.ini"}; int g=gset(5); if(g!=SF.lang){ for(int k=0;k<2;k++){ free(SF.t[k]); SF.t[k]=0; } SF.lang=g; } if(SF.t[i]) return SF.t[i]; char p[264]; memset(p,0,264); CALL(0x421800,void,const char*,char*)(nm[i],p); int f=k_open(p,0,0); struct kst s; if(f<0) return 0; int z=k_stat(p,&s)?0:(int)s.size; u8*b=z>4&&z<60000?malloc(z):0; int n=0; while(b&&n<z){ int r=S3(4003,f,b+n,z-n); if(r<=0) break; n+=r; } k_close(f); if(!b) return 0;
    char*o=malloc(n/2*3+1); int m=0; if(o){ for(int q=0;q+1<n;q+=2){ u32 c=b[q]|b[q+1]<<8; if(c==0xfeff||c==13) continue; if(c<0x80) o[m++]=c; else if(c<0x800){ o[m++]=0xc0|c>>6; o[m++]=0x80|(c&63); } else { o[m++]=0xe0|c>>12; o[m++]=0x80|(c>>6&63); o[m++]=0x80|(c&63); } } o[m]=0; char*r=realloc(o,m+1); if(r) o=r; } free(b); return SF.t[i]=o; }
static void sstr(char*o,int m,const char*ini,const char*k){ int id=!strcmp(ini,"sys_set.ini")?0:!strcmp(ini,"exception.ini")?1:-1; char*t=id<0?0:sfile(id); if(t){ int L=strlen(k); for(char*q=t;*q;q++) if(*q=='<'&&!strncmp(q+1,k,L)&&q[L+1]=='>'){ q+=L+2; int n=0; while(*q&&*q!='<'&&n<m-4) o[n++]=*q++; while(n&&(u8)*q>=0x80&&(*q&0xc0)==0x80&&((u8)o[n-1]&0xc0)==0x80) n--; o[n]=0; return; } }
    unsigned short w[72]; memset(w,0,sizeof w); CALL(0x421c20,int,const char*,const char*,void*,int)(ini,k,w,71); int n=0; for(int i=0;w[i]&&i<71;i++){ u32 c=w[i]; if(n+4>=m) break; if(c<0x80) o[n++]=c; else if(c<0x800){ o[n++]=0xc0|c>>6; o[n++]=0x80|(c&63); } else { o[n++]=0xe0|c>>12; o[n++]=0x80|(c>>6&63); o[n++]=0x80|(c&63); } } o[n]=0; }
static const u8 off_m[6]={10,15,30,60,120,0}; static const char*const off_k[6]={"al_10m","al_15m","al_30m","off_1h","off_2h","always_on"};
static int off_cur(void){ int v=gset(12),i=0; if(!gset(11)) return 5; while(i<4&&off_m[i]<v) i++; return i; }
static void off_set(int i){ if(i<5) CALL(0x4233e0,void,int,int)(12,off_m[i]); CALL(0x4233e0,void,int,int)(11,i<5); }
/* ---- internal storage and updates ---- */
static int up_skip; static i64 up_sum; static int up_n;
static void up_scan(char*p,int depth){ char*l; int c; if(depth>20||listdir(p,&l,&c)<0) return; char*q=malloc(PMAX); if(q) for(char*n=l;c-->0;n+=strlen(n+1)+2){ struct kst s; if(join(q,p,n+1)||k_lstat(q,&s)<0) continue; up_n++; up_sum+=1024; if(ISDIR(s.mode)) up_scan(q,depth+1); else up_sum+=s.size+512; } free(q); free(l); }
/* cable plugged in / setting 8: the change runs on a thread of its own */
static void usb_init(void){ static const u32 o[][2]={{0x423588,0x0c000000|0x4688c0>>2},{0x424270,0x0c000000|0x4688c0>>2},{0x4503f8,0x0c000000|0x468820>>2}}; for(u32 i=0;i<3;i++) if(*(u32*)o[i][0]!=o[i][1]) return; if(poke_open(0x504770,32)||poke_open(0x423588,4)||poke_open(0x424270,4)||poke_open(0x4503f8,4)) return;
    poke_jump(0x504770,usb_sel); poke_jump(0x504780,usb_dock); poke_close(0x504770,32); for(int i=0;i<3;i++){ poke(o[i][0],0x0c000000|(i<2?0x504770:0x504780)>>2); poke_close(o[i][0],4); } }
static void conn_pass(void){ static u32 t; u32 n=msnow(); if(!home_ctx||booting_()||n-t<250) return; t=n; int k=cn.usb*2+cn.bt; if(tc_idle()&&!uw_busy&&uw_want<0) c_usb(c_want()); dac_go(); if(k!=cn.usb*2+cn.bt) ui_dirty(); }
static void conn_init(void){ static const u32 o[][2]={{0x908f60,0x1003},{0x908f64,0x4503c0},{0x908f68,0x1004},{0x908f6c,0x4504e0},{0x909030,0x126},{0x909034,0x450f00},{0x42b0e0,0x27bdffd8},{0x42b0ec,0x8c4420b8},{0x44f1e0,0x1080002c},{0x44f1ec,0x27bdffc8},{0x472e1c,0x0c000000|0x439a20>>2}}; for(u32 i=0;i<sizeof o/8;i++) if(*(u32*)o[i][0]!=o[i][1]) return;
    if(poke_open(0x908f60,0x100)||poke_open(0x42b0e0,16)||poke_open(0x44f1e0,16)||poke_open(0x472e1c,4)||poke_open(0x504850,16)||poke_open(0x4d1b00,16)) return; *(u32*)0x908f64=(u32)c_in; *(u32*)0x908f6c=(u32)c_out; *(u32*)0x909034=(u32)c_bt; poke_jump(0x42b0e0,c_cmd); poke_close(0x42b0e0,16);
    if(*(u32*)0x4d1b00==0x27bdffc8&&*(u32*)0x4d1b04==0xafb00020&&*(u32*)0x4d1b08==0x24100001&&*(u32*)0x4d1b0c==0xafb20028) poke_jump(0x4d1b00,k_act); poke_close(0x4d1b00,16); poke_jump(0x44f1e0,c_any); poke_close(0x44f1e0,16); poke_jump(0x504850,c_dac); poke_close(0x504850,16); poke(0x472e1c,0x0c000000|0x504850>>2); poke_close(0x472e1c,4); }
/* backlight, idle time; the page for the lock stays the player's, but nothing of it is painted */
static void lock_init(void){ static const u32 o[][2]={{0x46472c,0x0c000000|0x6e1240>>2},{0x464c20,0x0c000000|0x4646a0>>2},{0x464c98,0x0c000000|0x6e1240>>2},{0x43b0a0,0x0c000000|0x423e40>>2},{0x471d40,0x0c000000|0x463340>>2},{0x471e70,0x0c000000|0x43b080>>2}}; for(int i=0;i<6;i++) if(*(u32*)o[i][0]!=o[i][1]) return; const void*const f[6]={bl_set,bl_on,bl_off0,bl_key,bl_tick,bl_idle}; u32 p=0x5047d0; if(poke_open(p,96)) return; for(int i=0;i<6;i++) poke_jump(p+16*i,f[i]); poke_close(p,96); for(int i=0;i<6;i++){ if(poke_open(o[i][0],4)) return; poke(o[i][0],0x0c000000|(p+16*i)>>2); poke_close(o[i][0],4); }
    if(*(u32*)0x513b80&&!poke_open(0x513b80,8)){ poke(0x513b80,0x03e00008); poke(0x513b84,0); poke_close(0x513b80,8); } }
