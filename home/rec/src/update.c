/* the update package: an ISO 9660 image with update.txt (which file goes to which partition, md5), and what is done with it */
struct ent{ char n[40]; u32 at,len; }; struct part{ char name[24],file[40],md5[36]; struct ent*e; int kind; };
static struct{ int f,ne,np; struct ent e[24]; struct part p[8]; } pk={-1};
static volatile int touched;          /* something on the flash is no longer what the old system had */
static char*trim(char*s){ while(*s==' '||*s=='\t') s++; char*e=s+strlen(s); while(e>s&&strchr(" \t\r\n",e[-1])) *--e=0; return s; }
static struct ent*ent(const char*n){ const char*s=strrchr(n,'/'); if(s) n=s+1; for(int i=0;i<pk.ne;i++) if(!strcasecmp(pk.e[i].n,n)) return &pk.e[i]; return 0; }
static void pkg_close(void){ if(pk.f>=0) close(pk.f); memset(&pk,0,sizeof pk); pk.f=-1; }
static int pkg_text(const char*n,char*b,int max){ struct ent*e=ent(n); if(!e||(int)e->len>=max||xseek(pk.f,e->at)||rdall(pk.f,b,e->len)!=(int)e->len) return -1; b[e->len]=0; return 0; }
static u32 le(const u8*p){ return p[0]|p[1]<<8|p[2]<<16|(u32)p[3]<<24; }
static int pkg_open(void){ static const char*const N[]={"update.upt","ap80.upt"}; char p[60]; static u8 b[2048]; pkg_close(); for(int i=0;i<2&&pk.f<0;i++){ snprintf(p,60,SD "/%s",N[i]); pk.f=xopen(p,RD,0); } if(pk.f<0) return E_FILE;
    struct kst s; if(xlstat(p,&s)||s.size>0x7fffffff) return E_BAD; int found=0; u32 at=0,len=0; for(int k=16;k<32&&!found;k++){ if(xseek(pk.f,k*2048u)||rdall(pk.f,b,2048)!=2048) return E_CARD; if(memcmp(b+1,"CD001",5)||b[0]==255) break; if(b[0]==1){ found=1; at=le(b+156+2); len=le(b+156+10); } } if(!found) return E_BAD;
    for(u32 k=0;k<len&&k<65536;k+=2048){ if(xseek(pk.f,(at*2048u)+k)||rdall(pk.f,b,2048)!=2048) return E_CARD; for(int i=0;i<2014&&b[i];i+=b[i]){ int n=b[i+32]; if(b[i]<34||(b[i+25]&2)||pk.ne>=24||n>38) continue; struct ent*e=&pk.e[pk.ne++]; memcpy(e->n,b+i+33,n); e->n[n]=0; char*c=strchr(e->n,';'); if(c) *c=0; n=(int)strlen(e->n); if(n&&e->n[n-1]=='.') e->n[n-1]=0; e->at=le(b+i+2)*2048u; e->len=le(b+i+10); if((u64)e->at+e->len>(u64)s.size) return E_BAD; } }
    static char t[6000]; if(!pkg_text("version.txt",t,6000)){ char*v=find(t,"name="); if(v){ v=trim(v+5); v[strcspn(v,"\r\n \t}")]=0; if(strcasecmp(v,"ap80")){ say("for %s",v); return E_BAD; } } }
    if(pkg_text("update.txt",t,6000)) return E_BAD; struct part*q=0; char sec[20]="";
    for(char*l=t,*e;l;l=e){ e=strchr(l,'\n'); if(e) *e++=0; l=trim(l); if(!*l||*l=='#') continue; char*x=find(l,"={"); if(x){ *x=0; snprintf(sec,20,"%s",l); q=pk.np<8&&strcmp(sec,"version")?&pk.p[pk.np++]:0; continue; } if(*l=='}'){ q=0; continue; } if(!q||!(x=strchr(l,'='))) continue; *x=0; char*v=trim(x+1); l=trim(l);
        if(!strcmp(l,"name")) snprintf(q->name,24,"%s",v); if(!strcmp(l,"file_path")) snprintf(q->file,40,"%s",v); if(!strcmp(l,"md5")) snprintf(q->md5,36,"%s",v); }
    int n=0,main_=0; for(int i=0;i<pk.np;i++){ struct part*r=&pk.p[i]; r->e=r->file[0]?ent(r->file):0; int rec=!strcmp(r->name,"recovery");
        if(rec&&!r->e){ say("no recovery in the package"); continue; }                  /* the recovery is optional */
        u32 size=0; if(!r->e||strlen(r->md5)!=32||mtd_find(r->name,&size)<0||r->e->len>size||!r->e->len||!strcmp(r->name,"data")||!strcmp(r->name,"logo")){ say("package: %s %s file %u of %u, md5 %u characters",r->name,r->file,r->e?r->e->len:0,size,(u32)strlen(r->md5)); return E_BAD; }
        r->kind=!strcmp(r->name,"rootfs")?2:rec?3:1; main_|=r->kind<3; pk.p[n++]=*r; } pk.np=n; if(!n) return E_BAD; (void)main_;
    u8 h[64]; for(int i=0;i<n;i++) if(pk.p[i].kind==3||!strcmp(pk.p[i].name,"kernel")){ if(xseek(pk.f,pk.p[i].e->at)||rdall(pk.f,h,64)!=64) return E_CARD; if(h[0]!=0x27||h[1]!=5||h[2]!=0x19||h[3]!=0x56||(pk.p[i].kind==3&&pk.p[i].e->len>0x500000)){ say("%s is no boot image",pk.p[i].name); return E_BAD; } }
    return OK; }
/* ---- the copy of the internal storage on the card ---- */
#define BK SD "/.ap80_recovery"
static int backup(u64 need){ u32 s2[24]; static const char*const W[]={"data",0}; memset(s2,0,sizeof s2); if(syscall(NRC(99),SD,s2)<0) return -1; /* o32 statfs: type, bsize, frsize, blocks, bfree */ u64 fr=(u64)s2[4]*s2[1]; if(fr<need+(4u<<20)){ say("no room for a copy, %u KB free",(u32)(fr>>10)); return -1; }
    rmtree(BK,1); if(xmkdir(BK,0755)<0){ say("card is read only"); return -1; } char h[33]; if(tar_make(BK "/data.tar","",W,h,200)){ rmtree(BK,1); return -1; } int f=xopen(BK "/ok",WR|CREAT|TRUNC,0644); if(f<0||wrall(f,h,32)<0){ if(f>=0) close(f); rmtree(BK,1); return -1; } syscall(NRC(118),f); close(f); sync(); say("copy made"); return 0; }
static int restore(void){ char h[40],g[33]; if(slurp(BK "/ok",h,40)!=32) return -1; int f=xopen(BK "/data.tar",RD,0); struct kst s; if(f<0) return -1; if(xlstat(BK "/data.tar",&s)||file_md5(f,0,(u32)s.size,g,0)||strcmp(g,h)){ close(f); say("copy is damaged"); return -1; } close(f); int r=tar_take(BK "/data.tar",""); sync(); say("copy put back: %d",r); return r; }
static int do_update(void){ w_f=0; w_done=0; w_all=1; int r=pkg_open(); if(r) return r;
    double all=0; for(int i=0;i<pk.np;i++) all+=MB(pk.p[i].e->len,120+500); int was=data_mount(),files=0; u64 dsz=data_on?weigh(DATA,&files):0; if(data_on) all+=MB(dsz,200); all+=1500; w_all=(u32)all+1;
    for(int i=0;i<pk.np;i++){ char h[33]; struct part*p=&pk.p[i]; if(file_md5(pk.f,p->e->at,p->e->len,h,120)) return E_CARD; for(int k=0;k<32;k++) if(p->md5[k]>='A'&&p->md5[k]<='F') p->md5[k]+=32; if(strcmp(h,p->md5)){ say("md5 of %s",p->file); return E_BAD; } }
    say("package ok, %d parts, data %d files %u KB",pk.np,files,(u32)(dsz>>10));
    int have=0; if(data_on){ int f=xopen(MARK,WR|CREAT|TRUNC,0644); if(f>=0){ wrall(f,"update\n",7); close(f); }        /* goes on by itself after a power cut */
        have=!backup(dsz); }
    else have=exists(BK "/ok");
    /* what the old system keeps outside of the internal storage: paired Bluetooth devices */
    int rootfs=0; for(int i=0;i<pk.np;i++) rootfs|=pk.p[i].kind==2;
    if(rootfs&&data_on&&!ubi_mount("rootfs","rootfs",ROOTFS)){ if(exists(ROOTFS "/var/lib/bluetooth")){ static const char*const W[]={"var/lib/bluetooth",0}; char h[33]; if(tar_make(KEEP ".new",ROOTFS,W,h,0)) xunlink(KEEP ".new"); else syscall(NRC(38),KEEP ".new",KEEP); } umount(ROOTFS); } sync();
    for(int kind=1;kind<4;kind++) for(int i=0;i<pk.np;i++){ struct part*p=&pk.p[i]; if(p->kind!=kind) continue; touched=1; say("%s: %s %u",p->name,p->file,p->e->len);
        if(kind!=2){ if(mtd_write(p->name,pk.f,p->e->at,p->e->len)) return xseek(pk.f,0)||rdall(pk.f,(u8[8]){0},8)!=8?E_CARD:E_FLASH; continue; }
        int n=mtd_find("rootfs",0),ok=0; for(int t=0;t<2&&!ok;t++){ double w0=w_f; int u=t?-1:ubi_attach(n),v=u<0?-1:ubi_vol(u,"rootfs"); if(v>=0&&(u64)ubi_attr(u,v,"data_bytes")<p->e->len) v=-1; if(v<0){ u=ubi_format(n,"rootfs"); v=u<0?-1:ubi_vol(u,"rootfs"); if(v<0) return E_FLASH; } ok=!vol_write(u,v,pk.f,p->e->at,p->e->len,p->md5); if(!ok){ w_f=w0; if(xseek(pk.f,0)||rdall(pk.f,(u8[8]){0},8)!=8) return E_CARD; } } if(!ok) return E_FLASH; }
    if(rootfs&&data_on&&exists(KEEP)){ if(!ubi_mount("rootfs","rootfs",ROOTFS)){ say("bluetooth back: %d",tar_take(KEEP,ROOTFS)); sync(); umount(ROOTFS); } else return E_FLASH; }
    /* is the internal storage still whole? */
    data_off(); int n2=0; if(was&&(!data_mount()||(weigh(DATA,&n2),files&&n2<files))){ say("internal storage damaged (%d of %d files)",n2,files); data_off(); int n=mtd_find("data",0); if(!data_on&&n>=0&&ubi_format(n,"data_vol")>=0&&data_mount()&&have) restore(); }
    else if(!was){ int n=mtd_find("data",0),u=n<0?-1:ubi_attach(n); if(n>=0&&(u<0||ubi_vol(u,"data_vol")<0)&&ubi_format(n,"data_vol")>=0&&data_mount()&&have) restore(); }      /* there was none; one that exists and cannot be mounted is never wiped by an update */
    if(data_on){ xunlink(KEEP); xunlink(MARK); } data_off(); rmtree(BK,1); xunlink(SD "/recovery_log.txt"); touched=0; pkg_close(); sync(); w_done=w_all; say("done"); return OK; }
static int do_reset(void){ w_f=0; w_done=0; w_all=100; if(data_mount()){ char*l=names(DATA); int c=0,k=0; EACH(n,l) c++; EACH(n,l){ char p[300]; snprintf(p,300,DATA "/%s",n); rmtree(p,1); w_done=80*++k/(c?c:1); } free(l); l=names(DATA); int left=l&&*l; free(l); data_off(); if(left) data_on=0; if(!left) goto root; }
    { int n=mtd_find("data",0); data_off(); if(data_on||n<0||ubi_format(n,"data_vol")<0) return E_RESET; }
root: w_done=85; if(!ubi_mount("rootfs","rootfs",ROOTFS)){ rmtree(ROOTFS "/var/lib/bluetooth",1); rmtree(ROOTFS "/var/lib/dbus",1); rmtree(ROOTFS "/usr/var",1); sync(); umount(ROOTFS); } sync(); w_done=100; say("factory settings"); return OK; }
