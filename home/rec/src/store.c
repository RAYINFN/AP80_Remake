/* flash, UBI, card, archive */
#define BUFSZ 131072
static volatile u32 w_done,w_all; /* work in units of about one millisecond */
static double w_f; static void work(double u){ w_f+=u; w_done=(u32)w_f; }
#define MB(n,msmb) ((double)(n)/1048576*(msmb))
enum{ OK=0,E_FILE,E_BAD,E_CARD,E_FLASH,E_RESET };
/* ---- the card ---- */
#define SD "/sd"
static int sd_on; static char sd_dev[40];
static int sd_seen(char*o){ char*l=names("/sys/block"); int r=0; EACH(s,l){ const char*want=getenv("REC_BLK"); if(want?!strcmp(s,want):!strncmp(s,"mmcblk",6)&&!find(s,"boot")&&!find(s,"rpmb")){ strncpy(o,s,30); o[30]=0; r=1; break; } } free(l); return r; }
static void sd_off(void){ if(sd_on){ umount2(SD,2); sd_on=0; say("card gone"); } }
static int sd_try(const char*sys,const char*n){ char d[48]; snprintf(d,48,"/dev/%s",n); if(node(sys,d,BLKD)) return -1; static const char*const T[][2]={{"vfat","shortname=mixed,utf8"},{"vfat","shortname=mixed"},{"vfat",""},{"exfat",""},{"ntfs",""}}; for(int i=0;i<5;i++) if(!mount(d,SD,T[i][0],MS_NOATIME,T[i][1])||!mount(d,SD,T[i][0],MS_NOATIME|MS_RDONLY,T[i][1])){ sd_on=1; strcpy(sd_dev,n); say("card %s %s",n,T[i][0]); return 0; } return -1; }
/* 1 = mounted, 0 = no card, -1 = there is one but it cannot be read */
static int sd_poll(void){ char b[40]; static u32 t0; if(!sd_seen(b)){ sd_off(); t0=0; return 0; } if(sd_on){ if(!strncmp(sd_dev,b,strlen(b))) return 1; sd_off(); }
    if(!t0){ t0=ms()|1; return 0; } if(ms()-t0<500) return 0;      /* let the kernel read the partition table */
    char p[100],q[64]; for(int i=1;i<5;i++){ snprintf(q,64,"%s%s%d",b,strncmp(b,"mmc",3)?"":"p",i); snprintf(p,100,"/sys/block/%s/%s/dev",b,q); if(exists(p)&&!sd_try(p,q)) return 1; } snprintf(p,100,"/sys/block/%s/dev",b); return !sd_try(p,b)?1:-1; }
/* ---- MTD ---- */
static int mtd_find(const char*n,u32*size){ char b[1500]; if(slurp("/proc/mtd",b,1500)<=0) return -1; for(char*l=b;l;){ char*e=strchr(l,'\n'); if(e) *e=0; int i; u32 s,x; char m[40]; if(sscanf(l,"mtd%d: %x %x \"%39[^\"]\"",&i,&s,&x,m)==4&&!strcmp(m,n)){ if(size) *size=s; return i; } l=e?e+1:0; } return -1; }
static int mtd_open(int i){ char d[24]; snprintf(d,24,"/dev/mtd%d",i); xunlink(d); xmknod(d,CHR|0600,90<<8|i*2); return xopen(d,RW,0); }
static int mtd_bad(int f,i64 o){ return ioctl(f,MEMGETBADBLOCK,&o)>0; }
static int mtd_erase(int f,u32 o,u32 n){ struct erase_info_user e={o,n}; ioctl(f,MEMUNLOCK,&e); return ioctl(f,MEMERASE,&e); }
/* the image src(at,len) into the partition, around bad blocks; every block is read back. An equal partition is left alone. */
static int mtd_write(const char*name,int src,u32 at,u32 len){ u32 size; int n=mtd_find(name,&size),r=-1; if(n<0){ say("no partition %s",name); return -1; } int f=mtd_open(n); struct mtd_info_user I; if(f<0||ioctl(f,MEMGETINFO,&I)<0||I.erasesize>BUFSZ*2){ say("mtd%d: %d",n,errno); return -1; }
    u32 E=I.erasesize,P=I.writesize?I.writesize:1; u8*a=malloc(E),*b=malloc(E); u32 eb=0,k=0; int same=1;
    for(;k<len&&same;eb+=E){ if(eb>=size){ same=0; break; } if(mtd_bad(f,eb)) continue; u32 c=len-k<E?len-k:E; if(xseek(src,at+k)||rdall(src,a,c)!=(int)c) goto out; if(xseek(f,eb)||rdall(f,b,E)!=(int)E||memcmp(a,b,c)) same=0; k+=c; }
    if(same){ say("%s is up to date",name); work(MB(len,500)); r=0; goto out; }
    say("write %s %u",name,len);
    for(eb=k=0;k<len;){ if(eb>=size){ say("%s: no room",name); goto out; } if(mtd_bad(f,eb)){ eb+=E; continue; }
        u32 c=len-k<E?len-k:E; memset(a,255,E); if(xseek(src,at+k)||rdall(src,a,c)!=(int)c){ say("source %d",errno); goto out; } int ok=0; u32 w=(c+P-1)/P*P;
        for(int t=0;t<2&&!ok;t++){ if(mtd_erase(f,eb,E)<0) continue; if(xseek(f,eb)||wrall(f,a,(int)w)<0) continue; ok=!xseek(f,eb)&&rdall(f,b,E)==(int)E&&!memcmp(a,b,E); }
        if(!ok){ i64 o=eb; say("%s: block %x bad",name,eb); mtd_erase(f,eb,E); ioctl(f,MEMSETBADBLOCK,&o); eb+=E; continue; }
        eb+=E; k+=c; work(MB(c,500)); }
    for(;eb<size;eb+=E) if(!mtd_bad(f,eb)) mtd_erase(f,eb,E);
    r=0;
out: free(a); free(b); close(f); return r; }
static int mtd_wipe(int n){ int f=mtd_open(n); struct mtd_info_user I; if(f<0||ioctl(f,MEMGETINFO,&I)<0) return -1; for(u32 o=0;o<I.size;o+=I.erasesize) if(!mtd_bad(f,o)&&mtd_erase(f,o,I.erasesize)<0){ i64 b=o; say("erase %x failed",o); ioctl(f,MEMSETBADBLOCK,&b); } close(f); return 0; }
/* ---- UBI ---- */
static int ubi_ctrl(void){ if(node("/sys/class/misc/ubi_ctrl/dev","/dev/ubi_ctrl",CHR)) return -1; return xopen("/dev/ubi_ctrl",RW,0); }
static int ubi_of(int mtd){ char p[60]; for(int i=0;i<8;i++){ snprintf(p,60,"/sys/class/ubi/ubi%d/mtd_num",i); if(num(p)==mtd) return i; } return -1; }
static int ubi_attach(int mtd){ int u=ubi_of(mtd); if(u>=0) return u; struct ubi_attach_req r; memset(&r,0,sizeof r); r.ubi_num=-1; r.mtd_num=mtd; int f=ubi_ctrl(); if(f<0) return -1; int e=ioctl(f,UBI_IOCATT,&r); if(e<0) say("attach mtd%d: %d",mtd,errno); close(f); return e<0?-1:ubi_of(mtd); }
static int ubi_detach(int mtd){ int u=ubi_of(mtd); if(u<0) return 0; int f=ubi_ctrl(); if(f<0) return -1; int e=ioctl(f,UBI_IOCDET,&u); if(e<0) say("detach ubi%d: %d",u,errno); close(f); return e; }
static int ubi_attr(int u,int v,const char*k){ char p[80]; if(v<0) snprintf(p,80,"/sys/class/ubi/ubi%d/%s",u,k); else snprintf(p,80,"/sys/class/ubi/ubi%d_%d/%s",u,v,k); return num(p); }
static int ubi_vol(int u,const char*name){ char p[60],b[140]; for(int v=0;v<8;v++){ snprintf(p,60,"/sys/class/ubi/ubi%d_%d/name",u,v); if(slurp(p,b,140)>0&&!strcmp(b,name)) return v; } return -1; }
static int ubi_format(int mtd,const char*name){ if(ubi_detach(mtd)<0) return -1; say("format mtd%d %s",mtd,name); if(mtd_wipe(mtd)) return -1; int u=ubi_attach(mtd); if(u<0) return -1; char s[60],d[24]; snprintf(s,60,"/sys/class/ubi/ubi%d/dev",u); snprintf(d,24,"/dev/ubi%d",u); if(node(s,d,CHR)) return -1; int f=xopen(d,RW,0); if(f<0) return -1;
    struct ubi_mkvol_req q; memset(&q,0,sizeof q); q.vol_id=0; q.alignment=1; q.bytes=(i64)ubi_attr(u,-1,"avail_eraseblocks")*ubi_attr(u,-1,"eraseblock_size"); q.vol_type=UBI_DYNAMIC_VOLUME; q.name_len=(short)strlen(name); strcpy(q.name,name); int e=ioctl(f,UBI_IOCMKVOL,&q); if(e<0) say("mkvol: %d",errno); close(f); return e<0?-1:u; }
static int vol_open(int u,int v,int fl){ char s[60],d[24]; snprintf(s,60,"/sys/class/ubi/ubi%d_%d/dev",u,v); snprintf(d,24,"/dev/ubi%d_%d",u,v); if(node(s,d,CHR)) return -1; return xopen(d,fl,0); }
static int vol_write(int u,int v,int src,u32 at,u32 len,const char*md5){ int f=vol_open(u,v,RW),r=-1; if(f<0) return -1; i64 n=len; u8*b=malloc(BUFSZ); u32 k=0; if(ioctl(f,UBI_IOCVOLUP,&n)<0){ say("volup: %d",errno); goto out; } if(xseek(src,at)) goto out;
    while(k<len){ int c=len-k<BUFSZ?(int)(len-k):BUFSZ; if(rdall(src,b,c)!=c){ say("source: %d",errno); goto out; } if(wrall(f,b,c)<0){ say("volume write at %u: %d",k,errno); goto out; } k+=c; work(MB(c,330)); }
    close(f); f=vol_open(u,v,RD); if(f<0) goto out; struct md5 m; md5_init(&m); for(k=0;k<len;){ int c=len-k<BUFSZ?(int)(len-k):BUFSZ; if(rdall(f,b,c)!=c){ say("volume read at %u: %d",k,errno); goto out; } md5_add(&m,b,c); k+=c; work(MB(c,170)); } char h[33]; md5_hex(&m,h); r=strcmp(h,md5)?-1:0; if(r) say("volume differs");
out: free(b); if(f>=0) close(f); return r; }
static int ubi_mount(const char*part,const char*vol,const char*dir){ int n=mtd_find(part,0); if(n<0) return -1; int u=ubi_attach(n); if(u<0) return -1; int v=ubi_vol(u,vol); if(v<0) return -1; char s[24]; snprintf(s,24,"ubi%d_%d",u,v); if(mount(s,dir,"ubifs",MS_NOATIME,0)){ say("mount %s: %d",part,errno); return -1; } return 0; }
/* ---- is the system whole? The kernel's own checksum, and every file of the system read once (UBIFS checks what it reads). Runs beside the menu, gives way to everything else ---- */
static volatile int ck_run,ck_stop,ck_bad; static char ck_ver[24]; static u32 crct[256];
static u32 crc32_(u32 c,const u8*p,int n){ if(!crct[1]) for(u32 i=0;i<256;i++){ u32 v=i; for(int k=0;k<8;k++) v=v&1?v>>1^0xedb88320u:v>>1; crct[i]=v; } c=~c; while(n--) c=crct[(c^*p++)&255]^c>>8; return ~c; }
static u32 be(const u8*p){ return (u32)p[0]<<24|p[1]<<16|p[2]<<8|p[3]; }
static int ck_kernel(void){ u32 size; int n=mtd_find("kernel",&size); if(n<0) return -1; int f=mtd_open(n),r=-1; struct mtd_info_user I; if(f<0||ioctl(f,MEMGETINFO,&I)<0||I.erasesize>BUFSZ*2) return -1; u8*b=malloc(I.erasesize),h[64]; u32 left=0,want=0,c=0; int first=1;
    for(u32 o=0;o<size&&!ck_stop;o+=I.erasesize){ if(mtd_bad(f,o)) continue; if(xseek(f,o)||rdall(f,b,I.erasesize)!=(int)I.erasesize) break; u8*p=b; u32 k=I.erasesize; if(first){ first=0; memcpy(h,b,64); if(be(h)!=0x27051956) break; left=be(h+12); want=be(h+24); if(!left||left>size-64) break; p+=64; k-=64; } if(k>left) k=left; c=crc32_(c,p,(int)k); left-=k; if(!left){ r=c==want?0:-1; break; } } free(b); close(f); return ck_stop?0:r; }
static int ck_tree(const char*p,u8*b){ struct kst s; if(ck_stop) return 0; if(xlstat(p,&s)) return -1; if(ISDIR(s.mode)){ int f=xopen(p,RD,0); if(f<0) return -1; close(f); char*l=names(p),*q=malloc(strlen(p)+300); int r=0; EACH(n,l){ sprintf(q,"%s/%s",p,n); if(ck_tree(q,b)) r=-1; if(r||ck_stop) break; } free(q); free(l); return r; } if(!ISREG(s.mode)) return 0;
    int f=xopen(p,RD,0),k; u64 t=0; if(f<0) return -1; while((k=read(f,b,65536))>0&&!ck_stop) t+=k; close(f); if(!ck_stop&&(k<0||t!=(u64)s.size)){ say("damaged: %s",p); return -1; } return 0; }
/* the first word of the shape 3.1, 3.1.1, 2.5R5, 2.4Mod9; in a longer file only behind the name of the machine */
static void ck_find(const char*file,const char*after,u8*b){ int f=xopen(file,RD,0); if(f<0) return; int n=rdall(f,b,60000); close(f); if(n<=0) return; b[n]=0; int i=0; if(after){ int l=(int)strlen(after); while(i+l<n&&memcmp(b+i,after,l)) i++; if(i+l>=n) return; i+=l; }
    for(;i+2<n&&!*ck_ver;i++) if(b[i]>='1'&&b[i]<='9'&&(!i||b[i-1]<=' ')){ int k=0,dot=0; while(k<20&&((b[i+k]>='0'&&b[i+k]<='9')||(b[i+k]>='A'&&b[i+k]<='Z')||(b[i+k]>='a'&&b[i+k]<='z')||b[i+k]=='.')) dot|=b[i+k]=='.',k++; if(!dot||b[i+k]>' '||b[i+k-1]=='.') continue; char v[24]; memcpy(v,b+i,k); v[k]=0; memcpy(ck_ver,v,24); } }
static void*ck_main(void*x){ (void)x; const char*fake=getenv("REC_VER"); if(fake){ snprintf(ck_ver,24,"%s",fake+1); __sync_synchronize(); ck_bad=*fake=='!'; ck_run=0; return 0; }
    int bad=0,n=mtd_find("rootfs",0),u=n<0?-1:ubi_attach(n),v=u<0?-1:ubi_vol(u,"rootfs"); u8*b=malloc(65537); char s[24]; snprintf(s,24,"ubi%d_%d",u,v); if(v<0||mount(s,"/root","ubifs",MS_RDONLY|MS_NOATIME,"chk_data_crc")){ say("system: mount %d",errno); bad=1; }
    else { ck_find("/root/etc/ap80_version",0,b); if(!*ck_ver) ck_find("/root/usr/bin/usbdebug.sh","AP80",b);
        if(!exists("/root/bin/busybox")) bad=1;
        if(exists("/root/usr/bin/ap80-watch") || exists("/root/usr/bin/ap80")){
            if(!exists("/root/usr/bin/ap80") || !exists("/root/usr/bin/ap80-watch") ||
               !exists("/root/usr/bin/apd") || !exists("/root/usr/bin/apbt")) bad=1;
        }else if(!exists("/root/usr/bin/hiby_player") || !exists("/root/usr/lib/libfbfast.so")) bad=1;
         if(!bad&&ck_kernel()) { say("kernel: checksum"); bad=1; } if(!bad&&ck_tree("/root",b)) bad=1; umount("/root"); } free(b); if(!ck_stop){ ck_bad=bad; say("system %s %s",ck_ver,bad?"DAMAGED":"whole"); } __sync_synchronize(); ck_run=0; return 0; }
static void ck_start(void){ if(ck_run) return; ck_stop=ck_bad=0; *ck_ver=0; ck_run=1; pthread_t t; if(pthread_create(&t,0,ck_main,0)) ck_run=0; else pthread_detach(t); }
static void ck_end(void){ ck_stop=1; while(ck_run) nap(5); }
#define DATA "/data"
#define ROOTFS "/root"
#define MARK DATA "/.recovery"
#define KEEP DATA "/.recovery_keep.tar"
static int data_on; static int data_mount(void){ if(!data_on) data_on=!ubi_mount("data","data_vol",DATA); return data_on; }
static void data_off(void){ if(data_on){ sync(); if(umount(DATA)) say("umount data: %d",errno); else data_on=0; } }
/* ---- files ---- */
static int rmtree(const char*p,int self){ struct kst s; if(xlstat(p,&s)) return 0; if(ISDIR(s.mode)){ char*l=names(p),*q=malloc(strlen(p)+300); EACH(n,l){ sprintf(q,"%s/%s",p,n); rmtree(q,1); } free(q); free(l); return self?xrmdir(p):0; } return xunlink(p); }
static u64 weigh(const char*p,int*cnt){ struct kst s; if(xlstat(p,&s)) return 0; u64 t=1024; if(cnt) ++*cnt; if(ISREG(s.mode)) t+=s.size; if(ISDIR(s.mode)){ char*l=names(p),*q=malloc(strlen(p)+300); EACH(n,l){ sprintf(q,"%s/%s",p,n); t+=weigh(q,cnt); } free(q); free(l); } return t; }
/* tar, the plain old kind with GNU long names; any tar program can open it */
struct out{ int f; struct md5 m; double rate; int err; };
static void tw(struct out*o,const void*b,int n){ if(o->err) return; if(wrall(o->f,b,n)<0){ o->err=1; say("archive write: %d",errno); return; } md5_add(&o->m,b,n); }
static void thead(struct out*o,const char*name,const char*link,u32 mode,u32 uid,u32 gid,u64 size,u32 mt,char type){ char h[512]; memset(h,0,512); snprintf(h,100,"%s",name); sprintf(h+100,"%07o",mode&07777); sprintf(h+108,"%07o",uid&07777777); sprintf(h+116,"%07o",gid&07777777); sprintf(h+124,"%011llo",size); sprintf(h+136,"%011llo",(u64)mt); memset(h+148,' ',8); h[156]=type; if(link) snprintf(h+157,100,"%s",link); memcpy(h+257,"ustar  ",8); u32 c=0; for(int i=0;i<512;i++) c+=(u8)h[i]; sprintf(h+148,"%06o",c); h[155]=' '; tw(o,h,512); }
static void tlong(struct out*o,const char*s,char t){ int n=(int)strlen(s)+1; char z[512]; memset(z,0,512); thead(o,"././@LongLink",0,0,0,0,n,0,t); tw(o,s,n); tw(o,z,-n&511); }
static void tput(struct out*o,const char*base,const char*rel){ char*p=malloc(strlen(base)+strlen(rel)+2); sprintf(p,"%s/%s",base,rel); struct kst s; static __thread char z[512]; if(o->err||xlstat(p,&s)){ free(p); return; }
    if(ISDIR(s.mode)){ char*d=malloc(strlen(rel)+2); sprintf(d,"%s/",rel); if(strlen(d)>99) tlong(o,d,'L'); thead(o,d,0,s.mode,s.uid,s.gid,0,s.mt,'5'); free(d); char*l=names(p),*q=malloc(strlen(rel)+300); EACH(n,l){ sprintf(q,"%s/%s",rel,n); tput(o,base,q); } free(q); free(l); }
    else if(ISLNK(s.mode)){ char l[1024]; int n=(int)syscall(NRC(85),p,l,1023); if(n>=0){ l[n]=0; if(n>99) tlong(o,l,'K'); if(strlen(rel)>99) tlong(o,rel,'L'); thead(o,rel,l,0777,s.uid,s.gid,0,s.mt,'2'); } }
    else if(ISREG(s.mode)){ int f=xopen(p,RD,0); if(f<0){ o->err=2; say("open %s: %d",rel,errno); } else { if(strlen(rel)>99) tlong(o,rel,'L'); thead(o,rel,0,s.mode,s.uid,s.gid,s.size,s.mt,'0'); u8*b=malloc(65536); u64 left=s.size; while(left&&!o->err){ int c=left<65536?(int)left:65536,r=rdall(f,b,c); if(r<0){ o->err=2; say("read %s: %d",rel,errno); break; } if(r<c) memset(b+r,0,c-r); tw(o,b,c); left-=c; work(MB(c,o->rate)); } free(b); close(f); tw(o,z,(int)(-s.size&511)); } }
    free(p); }
static int tar_make(const char*file,const char*base,const char*const*what,char*md5,double rate){ struct out o; memset(&o,0,sizeof o); char z[1024]; memset(z,0,1024); o.f=xopen(file,WR|CREAT|TRUNC,0600); if(o.f<0) return -1; md5_init(&o.m); o.rate=rate; for(;*what;what++) tput(&o,base,*what); tw(&o,z,1024); if(syscall(NRC(118),o.f)<0) o.err=1; close(o.f); md5_hex(&o.m,md5); return o.err?-1:0; }
static u64 oct(const char*s,int n){ u64 v=0; for(int i=0;i<n&&s[i];i++) if(s[i]>='0'&&s[i]<='7') v=v*8+s[i]-'0'; return v; }
static void parents(char*p){ for(char*s=p+1;(s=strchr(s,'/'));s++){ *s=0; xmkdir(p,0755); *s='/'; } }
static int tar_take(const char*file,const char*base){ int f=xopen(file,RD,0),bad=0; if(f<0) return -1; char h[512],lname[1100]="",llink[1100]=""; u8*b=malloc(65536); while(!bad&&rdall(f,h,512)==512&&h[0]){ u32 c=8*32; for(int i=0;i<512;i++) if(i<148||i>155) c+=(u8)h[i]; if(oct(h+148,8)!=c){ bad=1; break; } u64 n=oct(h+124,12); char t=h[156];
        if(t=='L'||t=='K'){ int k=(int)((n+511)&~511ull); if(k>65536||rdall(f,b,k)!=k||n>1099){ bad=1; break; } char*d=t=='L'?lname:llink; memcpy(d,b,n); d[n]=0; continue; }
        char nm[1200],ln[1200],p[1400]; memcpy(nm,h,100); nm[100]=0; memcpy(ln,h+157,100); ln[100]=0; if(lname[0]) strcpy(nm,lname); if(llink[0]) strcpy(ln,llink); lname[0]=llink[0]=0; if(find(nm,"../")){ bad=1; break; } snprintf(p,1400,"%s/%s",base,nm); int l=(int)strlen(p); if(p[l-1]=='/') p[l-1]=0; parents(p); u32 mode=(u32)oct(h+100,8),uid=(u32)oct(h+108,8),gid=(u32)oct(h+116,8);
        if(t=='5'){ xmkdir(p,mode); syscall(NRC(15),p,mode); syscall(NRC(16),p,uid,gid); } else if(t=='2'){ xunlink(p); syscall(NRC(83),ln,p); syscall(NRC(16),p,uid,gid); }
        else if(t=='0'||!t){ xunlink(p); int g=xopen(p,WR|CREAT|TRUNC,mode); if(g<0){ say("create %s: %d",nm,errno); bad=1; break; } u64 left=(n+511)&~511ull,want=n; while(left){ int k=left<65536?(int)left:65536; if(rdall(f,b,k)!=k){ bad=1; break; } int w=want<(u64)k?(int)want:k; if(w&&wrall(g,b,w)<0){ say("write %s: %d",nm,errno); bad=1; break; } want-=w; left-=k; } syscall(NRC(94),g,mode); close(g); syscall(NRC(16),p,uid,gid); }
    } free(b); close(f); return bad?-1:0; }
static int file_md5(int f,u32 at,u32 len,char*o,double rate){ u8*b=malloc(BUFSZ); struct md5 m; md5_init(&m); if(xseek(f,at)){ free(b); return -1; } while(len){ int c=len<BUFSZ?(int)len:BUFSZ; if(rdall(f,b,c)!=c){ free(b); return -1; } md5_add(&m,b,c); len-=c; work(MB(c,rate)); } free(b); md5_hex(&m,o); return 0; }
