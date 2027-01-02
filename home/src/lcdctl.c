/* lcdctl: AP80 LCD runtime fixes. Nothing on flash is modified; every patch is verified against the known kernel first.
 *  lcdctl kernel          GET_EMPTY_BUF waits with usleep_range(500,1000) instead of msleep(2) (10-20 ms at HZ=100)
 *  lcdctl touch           touch drivers read the finger at once instead of 30 ms later
 *  lcdctl fast            the call that sends a picture (START_DMA) writes back both caches first when its argument is 0x46415354
 *  lcdctl spin            shutdown screen
 *  lcdctl set MAD LINE    panel address mode (36h) + TE line (44h), re-init, verify TE, roll back on failure
 *  lcdctl probe SEC       timing diagnostics */
#include <stdio.h>
#include "../ui/boot-logo.h"
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#define T44 0x4cd5b4u   /* entry 286 .. 292 */
#define T36 0x4cd634u   /* entry 302 .. 305 */
#define KFN 0x206af0u   /* wait loop tail in the GET_EMPTY_BUF ioctl */
#define PANEL 0x80044620u
#define GET_BUF 0x80044660u
#define START_DMA 0x80044661u
#define BL "/sys/class/backlight/pwm-backlight.0/brightness"
#define W 480
#define H 360
typedef unsigned u32;
static long long us(void){ struct{long s,n;}t; syscall(4263,1,&t); return t.s*1000000LL+t.n/1000; }
static volatile u32* pm(u32 a){ static int m=-1; if(m<0) m=open("/dev/mem",O_RDWR); if(m<0){ perror("/dev/mem"); return 0; }
    char*p=mmap(0,8192,PROT_READ|PROT_WRITE,MAP_SHARED,m,a&~4095u); if(p==MAP_FAILED){ perror("mmap"); return 0; } return (volatile u32*)(p+(a&4095)); }
/* ---- kernel wait loop ---- */
static int kpatch(void){
    static const u32 o[7]={0x28430002,0x1460fff5,0x24430002,0x0c01157d,0x24040002,0x1000fff0,0x00001021};
    static const u32 n[7]={0x28430002,0x1460fff4,0x240503e8,0x0c01159f,0x240401f4,0x1000fff0,0x00001021};
    volatile u32*p=pm(KFN),*f=pm(0x4567cu); if(!p||!f) return 1;
    int so=1,sn=1; for(int i=0;i<7;i++){ if(p[i]!=o[i])so=0; if(p[i]!=n[i])sn=0; }
    if(sn){ puts("kernel wait fix already active"); return 0; }
    static const u32 u[14]={0x27bdffe0,0xafbf001c,0x8f820000,0x24030002,0xac430000,0x00a42823,0x240203e8,0x70821802,0x70a22802,0x27a40010,0x24060001,0xafa30010,0x0c0f714c,0xafa00014};
    for(int i=0;i<14;i++) if(f[i]!=u[i]) so=0;
    if(!so){ puts("kernel code mismatch, nothing changed"); return 1; }
    for(int i=0;i<7;i++) p[i]=n[i];
    if(syscall(4147,(void*)p,28,3)!=0){ for(int i=0;i<7;i++) p[i]=o[i]; syscall(4147,(void*)p,28,3); puts("cacheflush failed, restored"); return 1; }
    puts("kernel wait fix active"); return 0; }
/* ---- touch: both drivers (FT6x06, GT9xx) wait 30 ms after each interrupt before they read the finger, so only ~30
 * positions a second arrive. Read at once instead; the interrupt stays off until the read is done, as before. ---- */
static int tpatch(u32 a,const u32*o,int n,int at,const char*nm){ volatile u32*p=pm(a-0x80000000u); if(!p) return 1; int ok=1; for(int i=0;i<n;i++) if(i!=at&&p[i]!=o[i]) ok=0;
    if(!ok||(p[at]!=0x2404001e&&p[at]!=0x24040000)){ printf("touch %s mismatch, unchanged\n",nm); return 1; } if(p[at]==0x24040000){ printf("touch %s already fast\n",nm); return 0; }
    p[at]=0x24040000; if(syscall(4147,(void*)(p+at),4,3)!=0){ p[at]=0x2404001e; syscall(4147,(void*)(p+at),4,3); puts("cacheflush failed, restored"); return 1; } printf("touch %s fast\n",nm); return 0; }
static int touch(void){
    static const u32 ft[]={0x904261c4,0x8e110078,0x14400002,0x2404000a,0x2404001e,0x0c00f7cf,0x00000000,0x00403821,0x24040001,0x02202821,0x0c01447d,0x26060044}, gt[]={0x8c51a8b4,0x0c00f7cf,0x2404001e,0x00403821,0x24040001,0x02202821,0x0c01447d,0x26060050,0x10000004};
    return tpatch(0x802e29c4,ft,sizeof ft/4,4,"ft6x06")|tpatch(0x802de29c,gt,sizeof gt/4,2,"gt9xx"); }
/* ---- the screen buffers through the cache (ui/screen.c). The 16 words go where the handler of /proc/jz/ddr/ddr_monitor3 was, which nobody uses; the
 * mutex_lock of START_DMA is called from there. ---- */
static int same(const char*n,u32 a,const u32*o,int k){ volatile u32*p=pm(a); if(!p) return 0; for(int i=0;i<k;i++) if(p[i]!=o[i]){ printf("quick screen: %s, word %d is %08x, expected %08x\n",n,i,p[i],o[i]); return 0; } return 1; }
static int fast(void){
    static const u32 o[16]={0x27bdffc8,0xafb1001c,0x3c118057,0x8e22210c,0xafb40028,0xafb30024,0xafbf0034,0xafb60030,0xafb5002c,0xafb20020,0xafb00018,0x3c14804d,0x14400010,0x3c138057,0x3c02b34f,0x24100001};
    /* mutex_lock; if the argument is the number: dma_cache_wback_inv(0x82200000, 0x150000), which is what the kernel itself does before a device reads its memory */
    static const u32 w[16]={0x27bdffe0,0xafbf001c,0xafa60018,0x0c0f7057,0x00000000,0x8fa60018,0x3c034641,0x34635354,0x14c30004,0x3c048220,0x0c009be1,0x3c050015,0x0000000f,0x8fbf001c,0x03e00008,0x27bd0020};
    static const u32 fn[12]={0x27bdffe0,0xafb10018,0xafb00014,0xafbf001c,0x00808821,0x00a08021,0x2ca20001,0x00020336,0x8f820014,0x24420001,0xaf820014,0x3c02804c}, site[4]={0x26310144,0x0c0f7057,0x02202021,0x3c02805a}, ptr=0x80026f84u;
    volatile u32*p=pm(0x13d28u),*c=pm(0x206b78u),*q=pm(0x572000u),*z=pm(0x4c4640u),*b=pm(0x4cdb14u); if(!p||!c||!q||!z||!b) return 1;
    printf("caches: dma %08x, first %08x, second %08x, sizes %x %x, board %08x\n",q[0x71c/4],q[0x7a4/4],q[0x7b8/4],z[0],z[0x108/4],b[0]);
    int sn=c[1]==0x0c004f4a; for(int i=0;i<16&&sn;i++) if(p[i]!=w[i]) sn=0; if(sn){ puts("quick screen already active"); return 0; }
    if(!same("free place",0x13d28u,o,16)||!same("call",0x206b78u,site,4)||!same("routine",0x26f84u,fn,12)||!same("pointer",0x57271cu,&ptr,1)){ puts("quick screen: kernel mismatch, unchanged"); return 1; }
    for(int i=0;i<16;i++) p[i]=w[i];
    if(syscall(4147,(void*)p,64,3)!=0){ for(int i=0;i<16;i++) p[i]=o[i]; syscall(4147,(void*)p,64,3); puts("cacheflush failed, restored"); return 1; }
    c[1]=0x0c004f4a; if(syscall(4147,(void*)(c+1),4,3)!=0){ c[1]=0x0c0f7057; syscall(4147,(void*)(c+1),4,3); puts("cacheflush failed, restored"); return 1; }
    puts("quick screen active"); return 0; }
/* ---- panel ---- */
static u32 fbhalf(void); static int fb=-1; static u32*fbm; static volatile u32*t44,*t36;
static int popen_(void){
    static const u32 a[14]={0,0xbc00,1,0x0300,0,0xbd00,1,0,0,0x4400,1,0,1,0}, b[8]={1,0x5500,0,0x3500,1,0,0,0x3600};
    t44=pm(T44); t36=pm(0x4cd62cu); if(!t44||!t36) return 1;
    for(int i=0;i<14;i++) if(i!=11&&t44[i]!=a[i]){ printf("table44 mismatch %d\n",i); return 1; }
    for(int i=2;i<8;i++) if(t36[i]!=b[i]){ printf("table36 mismatch %d\n",i); return 1; }
    if(t36[8]!=1){ puts("table36 mismatch 8"); return 1; }
    fb=open("/dev/fb0",O_RDWR); if(fb<0){ perror("fb0"); return 1; }
    fbm=mmap(0,fbhalf()*8,PROT_READ|PROT_WRITE,MAP_SHARED,fb,0); if(fbm==MAP_FAILED){ perror("fbmap"); return 1; } return 0; }
static long te(void){ char l[256]; long n=-1; FILE*f=fopen("/proc/interrupts","r"); if(!f) return -1;
    while(fgets(l,sizeof l,f)) if(strstr(l,"slcd_vsync")){ char*c=strchr(l,':'); if(c) n=strtol(c+1,0,10); }
    fclose(f); return n; }
static int hz(void){ long a=te(); long long t=us(); usleep(400000); long b=te(); t=us()-t; if(a<0||b<0||t<=0) return -1; return (int)(((b-a)*1000000LL+t/2)/t); }
static char bls[16]; static void bl_off(void){ int f=open(BL,O_RDWR); if(f<0) return; if(!bls[0]){ int n=read(f,bls,15); bls[n>0?n:0]=0; } if(bls[0]&&write(f,"0",1)<0){} close(f); }
static void bl_on(void){ int f=open(BL,O_WRONLY); if(f<0) return; if(bls[0]&&write(f,bls,strlen(bls))<0){} close(f); }
static void cycle(void){ int v=1; ioctl(fb,PANEL,&v); usleep(50000); v=0; ioctl(fb,PANEL,&v); }
static u32 fbhalf(void){ static u32 h; if(!h){ unsigned char x[80]; memset(x,0,80); h=W*H; if(!ioctl(fb,0x4602,x)){ u32 l; memcpy(&l,x+20,4); if(l>=W*H*8&&l<W*H*12) h=l/8; } } return h; }     /* in pixels; the kernel rounds to pages */
static u32* getbuf(void){ int i=0; if(ioctl(fb,GET_BUF,&i)<0||i<0||i>1) return 0; return fbm+i*fbhalf(); }
static void flip(void){ ioctl(fb,START_DMA,0); }
/* backlight stays off on return */
static int apply(int mad,int line){ u32 ol=t44[11],om=t36[9]; if((int)ol==line&&om==(u32)mad<<8) return 0;
    bl_off(); t44[11]=line; t36[9]=(u32)mad<<8; cycle(); int r=hz(); if(r>=50&&r<=70) return 0;
    printf("mad %02x line %d gave %d Hz, restored\n",mad,line,r); t44[11]=ol; t36[9]=om; cycle(); usleep(100000); return 1; }
static int set(int mad,int line){ if(popen_()) return 1; int r=apply(mad,line); for(int k=0;k<2;k++){ u32*o=getbuf(); if(o){ boot_logo(o,1); flip(); } } usleep(40000); bl_on(); if(!r) printf("mad %02x line %d active\n",mad,line); return r; }
/* ---- diagnostics: real-time sampling, so delayed interrupts are not hidden ---- */
static int cmp(const void*a,const void*b){ long x=*(long*)a,y=*(long*)b; return x<y?-1:x>y; }
static int probe(int sec){ int m=open("/dev/mem",O_RDONLY|O_SYNC); if(m<0) return 1; volatile u32*l=mmap(0,4096,PROT_READ,MAP_SHARED,m,0x13050000),*g=mmap(0,4096,PROT_READ,MAP_SHARED,m,0x10010000); if(l==MAP_FAILED||g==MAP_FAILED) return 1;
    int pr=90; if(syscall(4160,0,1,&pr)<0) puts("no realtime");
    static long long te_[64]; static long st[2000],ln[2000]; int nt=0,n=0; long gap=0;
    for(int r=0;r<2;r++){ /* exact TE edges: 100 ms spin before and after */
        long long e=us()+100000; int p=1; while(us()<e){ int t=g[0x100/4]>>19&1; if(t&&!p&&nt<64) te_[nt++]=us(); p=t; }
        if(r) break; long long end=us()+sec*1000000LL,pv=us(),ts=0; int pb=1;
        while(us()<end){ struct{long s,n;} q={0,100000}; syscall(4166,&q,0); int b=l[0xa8/4]&1; long long t=us(); if(t-pv>gap) gap=t-pv;
            if(b&&!pb) ts=t; if(!b&&pb&&ts&&n<2000){ st[n]=(long)(ts-te_[0]); ln[n++]=(long)(t-ts); } pb=b; pv=t; } }
    pr=0; syscall(4160,0,0,&pr);
    if(nt<4||!n){ printf("TE edges %d, transfers %d\n",nt,n); return 1; }
    int k=(int)((te_[nt-1]-te_[0]+8313)/16627); double T=(double)(te_[nt-1]-te_[0])/k;
    printf("TE period %d us, %d edges, transfers %d in %d s, worst wake gap %ld us\nTE jitter us:",(int)(T+.5),nt,n,sec,gap);
    for(int i=0;i<nt;i++){ double x=(te_[i]-te_[0])/T; printf(" %d",(int)((x-(int)(x+.5))*T)); }
    int h[17]={0}; for(int i=0;i<n;i++){ double x=st[i]/T; int q=(int)((x-(int)x)*T/1000); if(q>=0&&q<17) h[q]++; }
    printf("\nstart after TE, per ms:"); for(int i=0;i<17;i++) printf(" %d",h[i]);
    qsort(ln,n,sizeof ln[0],cmp); printf("\ntransfer length us: min %ld median %ld p90 %ld max %ld\n",ln[0],ln[n/2],ln[n*9/10],ln[n-1]); return 0; }
/* ---- shutdown screen: a turning ring until the power is cut. Runs on its own, the player is being closed meanwhile. ---- */
#include <signal.h>
#include <math.h>
static volatile int term; static void onterm(int s){ (void)s; term=1; }
static int spin(void){ signal(SIGTERM,onterm); signal(SIGHUP,SIG_IGN); signal(SIGINT,SIG_IGN); fb=open("/dev/fb0",O_RDWR); if(fb<0) return 1; fbm=mmap(0,fbhalf()*8,PROT_READ|PROT_WRITE,MAP_SHARED,fb,0); if(fbm==MAP_FAILED) return 1;
    enum{ S=72 }; static unsigned char cov[S][S],ang[S][S];
    for(int y=0;y<S;y++) for(int x=0;x<S;x++){ float dx=x+.5f-S/2,dy=y+.5f-S/2,d=sqrtf(dx*dx+dy*dy),a=3.2f-fabsf(d-29); a=a<0?0:a>1?1:a; cov[y][x]=(unsigned char)(a*255);
        /* clockwise angle 0..255 from the top, without atan */
        float ax=fabsf(dx),ay=fabsf(dy),q=ax<ay?ax/ay:ay/ax,t=q*(.7854f+.273f*(1-q)); if(ax>ay) t=1.5708f-t; if(dy>0) t=3.1416f-t; if(dx<0) t=6.2832f-t; ang[y][x]=(unsigned char)(int)(t*40.743f); }
    long long t0=us(),tt=0; for(int n=0;;n++){ long long t=us()-t0; if(term&&!tt) tt=t; int dim=t<250000?(int)(t*256/250000):256; if(tt){ long long e=t-tt; if(e>900000) dim=0; else if(e>650000) dim=(int)((900000-e)*256/250000); }
        u32*o=getbuf(); if(!o){ usleep(16000); continue; } if(n<2) memset(o,0,W*H*4); int ph=(int)(t*256/950000)&255;
        for(int y=0;y<S;y++) for(int x=0;x<S;x++) if(cov[y][x]){ int k=(ph-ang[y][x])&255,v=255-k*255/215; if(v<26)v=26; v=v*cov[y][x]/255*dim>>8; int X=180-S/2+x,Y=240-S/2+y; o[W*(H-1-X)+Y]=0xff000000|v<<16|v<<8|v; }
        flip(); if(tt&&t-tt>1000000) for(;;) pause(); usleep(4000); } }
int main(int c,char**v){ setvbuf(stdout,0,_IOLBF,0);
    if(c==2&&!strcmp(v[1],"kernel")) return kpatch();
    if(c==2&&!strcmp(v[1],"fast")) return fast();
    if(c==2&&!strcmp(v[1],"spin")) return spin();
    if(c==2&&!strcmp(v[1],"touch")) return touch();
    if(c==4&&!strcmp(v[1],"set")){ int m=atoi(v[2]),l=atoi(v[3]); if(m<0||m>255||l<0||l>=360) return 2; return set(m,l); }
    if(c==3&&!strcmp(v[1],"probe")) return probe(atoi(v[2]));
    return 2; }
