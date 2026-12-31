/* ap80oc: CPU speed of the Hidizs AP80 (Ingenic X1000E). The boot loader is not touched: a restart always begins at 1008 MHz.
 *  ap80oc perf on|off        performance mode, for the settings page: 1200 MHz, 1200 mV after a short check; the answer is in /tmp/perf.res
 *  ap80oc perf boot|stop     at the start and at the end of the system (init.d/S90_perf); perf check: after a sleep
 *  ap80oc info               clocks, core voltage, delay value (changes nothing)
 *  ap80oc set MHZ [MV]       one speed, 600..1416 in steps of 24; MV 1175..1250 (default: left as it is)
 *  ap80oc stock              1008 MHz, 1175 mV
 *  ap80oc test SEC           check of arithmetic, caches and memory at the present speed
 *  ap80oc climb SEC MAXMHZ MAXMV DIR [L2DIV]   from 1200 up; 25 mV more when a step fails, also after a freeze (DIR/oc_state.txt remembers the step)
 *  ap80oc ramp SEC MV LOG    1008 -> 1056 -> 1104 -> 1152 -> 1200, tested at each step, back to 1008 at the end */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/syscall.h>
typedef unsigned u32; typedef unsigned long long u64;
#define CPCCR 0x00
#define APLL 0x10
#define MPLL 0x14
#define DDRCDR 0x2c
#define I2SCDR 0x60
#define LPCDR 0x64
#define MSC0 0x68
#define SSICDR 0x74
#define MSC1 0xa4
#define CPCSR 0xd4
#define LPJ 0x4c46a0u          /* cpu_data[0].udelay_val */
#define STOCK 1008
#define BASEMV 1175
#define MAXF 1416
#define MAXMV 1250
static FILE*lg; static volatile sig_atomic_t stop_;
#define say(...) do{ printf(__VA_ARGS__); fflush(stdout); if(lg){ fprintf(lg,__VA_ARGS__); fflush(lg); fsync(fileno(lg)); } }while(0)
#ifdef SIM
#include <time.h>
static u32 S[64]={[0]=0x9A052210,[4]=0xA9000520,[5]=0x98000081,[11]=0x80000002,[24]=0,[25]=0x8000000e,[26]=0x80000006,[29]=0xa0000005,[41]=0x080000fe,[53]=0xf0000000}; static u32 lpj_=5033164; static int mv_=1175;
static int vb; static u32 rd(int o){ return S[o/4]; }
static void wr(int o,u32 v){ if(vb) printf("   [%02x]=%08x\n",o,v); if(o==APLL) v=(v&0x100)&&!(getenv("PLL")&&24*((v>>24&127)+1)>(u32)atoi(getenv("PLL")))?v|0x400:v&~0x400u; S[o/4]=v;
    int cp=S[0]>>28&3,sa=S[0]>>30; if(cp==1&&sa==2&&!(S[4]&0x400)){ puts("SIM: CPU WITHOUT CLOCK"); exit(9); } if(sa==2&&!(S[4]&0x100)) { puts("SIM: SCLKA dead"); exit(9); } }
static int map_(void){ return 0; } static u32 lpj(void){ return lpj_; } static void lpjset(u32 v){ lpj_=v; }
static int mv(void){ return mv_; } static int mvset(int v){ mv_=v; return 0; } static int temp(void){ return 300; } static int simbad(void){ int f=24*((S[4]>>24&127)+1); char*e=getenv("NEED"); return e&&f>=atoi(e)&&mv_<1225; }
static u64 us(void){ struct timespec t; clock_gettime(1,&t); return t.tv_sec*1000000ull+t.tv_nsec/1000; }
#else
static volatile u32*R,*L_;
static u32 rd(int o){ return R[o/4]; }
static void wr(int o,u32 v){ R[o/4]=v; __asm__ volatile("sync"); (void)R[o/4]; }
static int map_(void){ int m=open("/dev/mem",O_RDWR); if(m<0){ perror("/dev/mem"); return 1; } char*a=mmap(0,4096,3,MAP_SHARED,m,0x10000000),*b=mmap(0,4096,3,MAP_SHARED,m,LPJ&~4095u); if(a==MAP_FAILED||b==MAP_FAILED){ perror("mmap"); return 1; } R=(void*)a; L_=(void*)(b+(LPJ&4095)); return 0; }
static u32 lpj(void){ return *L_; } static void lpjset(u32 v){ *L_=v; }
static int axr(int r){ char b[64]; unsigned x,y; int f=open("/sys/class/axppower/axpreg",O_WRONLY); if(f<0) return -1; int n=sprintf(b,"%x\n",r); n=write(f,b,n)==n; close(f); if(!n||(f=open("/sys/class/axppower/axpreg",O_RDONLY))<0) return -1; n=read(f,b,63); close(f); if(n<=0) return -1; b[n]=0; char*c=strstr(b,"REG["); return c&&sscanf(c,"REG[%x]=%x",&x,&y)==2&&(int)x==r&&y<256?(int)y:-1; }
static int axw(int r,int v){ char b[16]; int f=open("/sys/class/axppower/axpreg",O_WRONLY); if(f<0) return 1; int n=sprintf(b,"%x\n",r<<8|v); n=write(f,b,n)==n; close(f); return !n||axr(r)!=v; }
static int mv(void){ int v=axr(0x23); return v<0||v>63?-1:700+25*v; }
static int mvset(int v){ int c=mv(); if(c<0) return 1; while(c!=v){ c+=c<v?25:-25; if(axw(0x23,(c-700)/25)) return 1; usleep(3000); } return 0; }      /* 25 mV at a time */
static int temp(void){ int h=axr(0x5e),l=axr(0x5f); return h<0||l<0?-1:(h<<4|(l&15))-1447; }
static u64 us(void){ struct{ long s,n; }t; syscall(4263,1,&t); return t.s*1000000ull+t.n/1000; }
#endif
static int wait_(int o,u32 m,u32 v){ for(int i=0;i<2000000;i++) if((rd(o)&m)==v) return 0; return 1; }
static int mhz(void){ return 24*((rd(APLL)>>24&127)+1)/((rd(APLL)>>18&31)+1)>>(rd(APLL)>>16&3); }
static int mpll(void){ return 24*((rd(MPLL)>>24&127)+1)/((rd(MPLL)>>18&31)+1)>>(rd(MPLL)>>16&3); }
static int known(void){ u32 c=rd(CPCCR),a=rd(APLL);
    if((c>>24)!=0x9A||(c&15)!=0){ say("CPCCR %08x is not the known layout, nothing changed\n",c); return 0; }
    if((a&0x00ff0300)!=0x100||(a&0x7c0000)){ say("APLL %08x is not the known layout, nothing changed\n",a); return 0; }
    if(rd(DDRCDR)>>30!=2){ say("memory does not run from the other PLL (%08x), nothing changed\n",rd(DDRCDR)); return 0; }
    if(mpll()!=600){ say("MPLL %d MHz, not 600, nothing changed\n",mpll()); return 0; }
    u32 l=lpj(); if(l<2000000||l>9000000){ say("delay value %u is not plausible, nothing changed\n",l); return 0; } return 1; }
/* devices hanging on the CPU's PLL: dividers so that none ever runs faster than it did at 1008 */
static const struct{ const char*n; int o,mux,by,ce,bs; }P[]={{"screen",LPCDR,LPCDR,1,28,27},{"SD (msc0)",MSC0,MSC0,2,29,28},{"wifi/SD (msc1)",MSC1,MSC0,2,29,28},{"flash (sfc)",SSICDR,SSICDR,1,29,28}};
static u32 orig[4],mine[4],lpj0; static int have;      /* a divider that is no longer what was written here was set anew by its driver, for 1008 MHz */
static int periph(int f){ for(int i=0;i<4;i++){ u32 v=rd(P[i].o); if(v!=mine[i]) orig[i]=mine[i]=v; if(rd(P[i].mux)>>31) continue; if(P[i].o==SSICDR&&!(v>>30&1)) continue;
        int d=(orig[i]&255)+1,n=(d*f+STOCK-1)/STOCK; if(n<d) n=d; if(n>256) n=256; if((int)(v&255)==n-1) continue;
        u32 w=(v&~255u&~(1u<<(P[i].ce-2)))|(n-1); wr(P[i].o,w|1u<<P[i].ce); int e=wait_(P[i].o,1u<<P[i].bs,0); wr(P[i].o,w&~(1u<<P[i].ce)); mine[i]=rd(P[i].o); if(e){ say("%s: divider does not settle\n",P[i].n); return 1; } } return 0; }
#ifdef SIM
#define KEEP "/tmp/ocsim.base"
#else
#define KEEP "/tmp/ap80oc.base"
#endif
static void keep(void){ FILE*h=fopen(KEEP,"w"); if(!h) return; for(int i=0;i<4;i++) fprintf(h,"%x %x ",orig[i],mine[i]); fprintf(h,"%u\n",lpj0); fclose(h); }
static int base(void){ if(have) return 0; int ok=0; FILE*h=fopen(KEEP,"r"); if(h){ ok=1; for(int i=0;i<4;i++) if(fscanf(h,"%x %x",orig+i,mine+i)!=2) ok=0; if(fscanf(h,"%u",&lpj0)!=1) ok=0; fclose(h); }
    if(!ok){ if(mhz()!=STOCK){ say("not at 1008 MHz and no saved values: restart the player first\n"); return 1; } lpj0=lpj(); for(int i=0;i<4;i++) orig[i]=mine[i]=rd(P[i].o); keep(); } have=1; return 0; }
static int l2d=2;      /* L2 cache = CPU / this */
static int setf(int f,int v){ if(!known()||base()) return 1; int c=mhz(),up=f>c; if(f<600||f>MAXF||f%24){ say("speed must be 600..1416 in steps of 24\n"); return 1; }
    if(v&&(v<BASEMV||v>MAXMV||v%25)){ say("voltage must be 1175..1250 in steps of 25\n"); return 1; }
    if(v>0&&v>mv()&&mvset(v)){ say("voltage could not be set\n"); return 1; }
    if(f!=c||(int)(rd(CPCCR)>>4&15)!=l2d-1){ if(up&&periph(f)) return 1; keep(); u32 l=(u32)((u64)lpj0*f/STOCK); if(up) lpjset(l);
        u32 c0=rd(CPCCR)&~0x00700000u,cc=(c0&~0xf0u)|(u32)(l2d-1)<<4,a=rd(APLL)&~0x500u,a0=a,b=c0&0x0fffffff;
        wr(CPCCR,b|0xA0000000u);                                             /* CPU and L2 to the other PLL, 600 MHz */
        int e=wait_(CPCSR,0xf0000007u,0xf0000000u);
        if(!e){ wr(CPCCR,b|0x60000000u); e=wait_(CPCSR,0xf0000007u,0xf0000000u); }   /* its former users to the crystal */
        if(e){ say("clock switch does not settle\n"); wr(CPCCR,c0); if(up) lpjset((u32)((u64)lpj0*c/STOCK)); return 1; }
        if(cc!=c0){ b=cc&0x0fffffff; wr(CPCCR,b|0x60000000u|1u<<22); if(wait_(CPCSR,0xf0000007u,0xf0000000u)) say("L2 divider does not settle\n"); wr(CPCCR,b|0x60000000u); wait_(CPCSR,0xf0000007u,0xf0000000u); }
        wr(APLL,a); a=(a&0x80ffffffu)|(u32)(f/24-1)<<24; wr(APLL,a); wr(APLL,a|0x100);
        int bad=wait_(APLL,0x400,0x400);
        if(bad){ say("the PLL does not lock at %d MHz, going back to %d\n",f,c); wr(APLL,a); wr(APLL,a0); wr(APLL,a0|0x100); if(wait_(APLL,0x400,0x400)){ say("no lock there either: the player stays at 600 MHz, restart it\n"); return 1; } l=(u32)((u64)lpj0*c/STOCK); }
        wr(CPCCR,b|0xA0000000u); e=wait_(CPCSR,0xf0000007u,0xf0000000u); if(e){ say("clock switch back does not settle, restart the player\n"); return 1; }
        wr(CPCCR,cc); wait_(CPCSR,0xf0000007u,0xf0000000u); if(bad){ lpjset(l); return 2; } if(!up){ lpjset(l); if(periph(f)) return 1; keep(); } }
    if(v>0&&v<mv()&&mvset(v)){ say("voltage could not be set\n"); return 1; } return 0; }
/* ---- check ---- */
#define N1 (3000)
#define N2 (24*1024)
#define N3 (768*1024)
static u32 *B;
static u32 mix(u32 h,u32 x){ h^=x; h*=0x9E3779B1u; h=h<<13|h>>19; return h+0x7F4A7C15u; }
static u32 work(int n,int rep){ u32 h=n; for(int i=0;i<n;i++) B[i]=h=mix(h,i); for(int r=0;r<rep;r++){ for(int i=0;i<n;i++){ B[i]=B[i]*5+(B[(i*7+r)%n]>>3); h^=B[i]; } h=mix(h,r); } for(int i=0;i<n;i++) h=mix(h,B[n-1-i]); return h; }
static u32 divs(void){ u32 a=0xfedcba98u,h=1; for(int i=1;i<60000;i++){ a=a*1664525u+1013904223u; h=mix(h,a/(i|1)+a%(i+7)); u64 m=(u64)a*h; h^=(u32)(m>>32); } return h; }
static u32 flt(void){ double x=1.25,y=.75; float z=1.5f; for(int i=1;i<60000;i++){ x=x*1.0000001+y/i; y=y*.9999+1.0/(x+i); z=z*.999f+(float)y; if(x>1e6) x*=.001; } u32 a[2],b[2],c; memcpy(a,&x,8); memcpy(b,&y,8); memcpy(&c,&z,4); return a[0]^a[1]*3^b[0]*5^b[1]*7^c; }
static u32 K[5]; static int refs(void){ for(int p=0;p<3;p++){ u32 q[5]={work(N1,40),work(N2,6),work(N3,1),divs(),flt()}; if(p&&memcmp(q,K,20)) return 1; memcpy(K,q,20); } return 0; }
static int check(int sec){
#ifdef SIM
    if(simbad()){ if(getenv("HANG")) exit(7); return 1; }
#endif
    u64 t=us(),e=t+sec*1000000ull; int n=0; u64 mark=t+10000000; do{ u32 q[5]={work(N1,40),work(N2,6),work(N3,1),divs(),flt()}; static const char*nm[5]={"L1 cache","L2 cache","memory","integer","floating point"}; for(int i=0;i<5;i++) if(q[i]!=K[i]){ say("  ERROR in %s: %08x, expected %08x\n",nm[i],q[i],K[i]); return 1; } n++; if(us()>mark){ mark+=10000000; printf("."); fflush(stdout); } }while(us()<e&&!stop_); printf("\n"); say("  %d rounds without an error, %d.%02d rounds a second\n",n,(int)(n*1000000ull/(us()-t)),(int)(n*100000000ull/(us()-t)%100)); return 0; }
static int points(void){ u64 t=us(); for(int i=0;i<60;i++) work(N1,40); return (int)(1000000000ull/(us()-t+1)); }
static void speed(void){ u64 t=us(); u32 h=0; for(int i=0;i<60;i++) h+=work(N1,40); u64 a=us()-t; t=us(); for(int i=0;i<12;i++) memcpy(B+(i&1?0:N3/2),B+(i&1?N3/2:0),N3*2); u64 b=us()-t; say("  speed: arithmetic %d points, memory copy %d MB/s%s\n",(int)(1000000000ull/(a+1)),(int)(12ull*N3*2/(b+1)),h==1?" ":""); }
static void info(void){ int t=temp(); say("CPU %d MHz, L2 %d MHz, bus PLL %d MHz, core %d mV, delay value %u",mhz(),mhz()/(int)((rd(CPCCR)>>4&15)+1),mpll(),mv(),lpj()); if(t>-1000) say(", power chip %d.%d C",t/10,abs(t%10)); say("\n  CPCCR %08x APLL %08x MPLL %08x DDR %08x I2S %08x CPCSR %08x\n",rd(CPCCR),rd(APLL),rd(MPLL),rd(DDRCDR),rd(I2SCDR),rd(CPCSR));
    for(int i=0;i<4;i++){ u32 v=rd(P[i].o); int m=rd(P[i].mux)>>31,x=P[i].o==SSICDR&&!(v>>30&1); say("  %s %08x: %s /%d\n",P[i].n,v,x?"crystal":m?"bus PLL":"CPU PLL",x?1:(int)((v&255)+1)*P[i].by); }
    if((rd(I2SCDR)>>30&3)==1) say("  note: the I2S divider is on the CPU PLL; listen whether the pitch of music is right\n"); }
/* performance mode */
#ifndef PFD
#define PFD "/data/ap80_perf"
#endif
#define PERF 1200
#define PERFMV 1200          /* at 1175 mV it was not stable in daily use */
static int put(const char*n,const char*t){ int f=open(n,O_WRONLY|O_CREAT|O_TRUNC,0644); if(f<0) return 1; int l=strlen(t),r=write(f,t,l)!=l||fsync(f); close(f); return r; }
static int perf(const char*c){
    if(!strcmp(c,"boot")){ if(access(PFD,F_OK)) return 0; if(!access(PFD "_try",F_OK)){ unlink(PFD); unlink(PFD "_try"); put(PFD "_off","1\n"); sync(); say("the last start did not get through, performance mode is off\n"); return 1; }
        if(put(PFD "_try","1\n")) return 1; sync(); if(setf(PERF,PERFMV)) return 1; for(int i=0;i<60&&!stop_;i++) sleep(1); if(!stop_){ unlink(PFD "_try"); sync(); } return 0; }
    if(!strcmp(c,"stop")){ if(!access(PFD "_try",F_OK)) unlink(PFD "_try"); int r=mhz()!=STOCK||mv()!=BASEMV?setf(STOCK,BASEMV):0; sync(); return r; }
    if(!strcmp(c,"check")) return !access(PFD,F_OK)&&(mhz()!=PERF||mv()!=PERFMV)?setf(PERF,PERFMV):0;
    int r=1; if(!strcmp(c,"off")){ unlink(PFD); unlink(PFD "_try"); r=mhz()!=STOCK||mv()!=BASEMV?setf(STOCK,BASEMV):0; sync(); }
    if(!strcmp(c,"on")){ if(mhz()!=STOCK&&setf(STOCK,BASEMV)) r=1; else if(refs()) say("not stable at 1008 MHz\n"); else { sync(); r=setf(PERF,PERFMV)||check(4)||mhz()!=PERF||mv()!=PERFMV||put(PFD,"1200 1200\n"); if(r){ unlink(PFD); setf(STOCK,BASEMV); } else unlink(PFD "_off"); sync(); } }
    put("/tmp/perf.tmp",r?"failed\n":"ok\n"); rename("/tmp/perf.tmp","/tmp/perf.res"); return r; }
static void onsig(int s){ (void)s; stop_=1; }
int main(int n,char**a){ const char*c=n>1?a[1]:"";
#ifdef SIM
    vb=getenv("V")!=0;
#endif
    signal(SIGINT,onsig); signal(SIGTERM,onsig); signal(SIGHUP,onsig); if(strcmp(c,"test")&&map_()) return 1; if(!strcmp(c,"perf")&&n>2&&strcmp(a[2],"on")) return perf(a[2]); B=malloc(N3*4); if(!B) return 1; memset(B,1,N3*4); if(!strcmp(c,"perf")&&n>2) return perf("on");
    if(!strcmp(c,"info")){ info(); return 0; }
    if(!strcmp(c,"set")&&n>2){ sync(); int r=setf(atoi(a[2]),n>3?atoi(a[3]):0); info(); return r; }
    if(!strcmp(c,"stock")){ int r=setf(STOCK,BASEMV); info(); return r; }
    if(!strcmp(c,"test")&&n>2){ if(refs()){ say("results differ from run to run: not stable\n"); return 1; } int r=check(atoi(a[2])); speed(); return r; }
    if(!strcmp(c,"ramp")&&n>4){ int sec=atoi(a[2]),v=atoi(a[3]),best=0,r=0; lg=fopen(a[4],"a"); if(!lg){ perror(a[4]); return 1; } static const int F[]={1008,1056,1104,1152,1200}; say("---- ramp, %d s a step, %d mV\n",sec,v); info(); if(!known()||base()) return 1; if(mhz()!=STOCK&&setf(STOCK,BASEMV)) return 1; if(refs()){ say("not stable at 1008 MHz\n"); return 1; }
        for(int i=0;i<5&&!stop_;i++){ say("%d MHz: starting (if this is the last line, the player froze here)\n",F[i]); sync(); if((r=setf(F[i],i?v:BASEMV))) break; if((r=check(sec))) break; if(stop_) break; best=F[i]; speed(); int t=temp(); say("  core %d mV, power chip %d.%d C\n%d MHz: passed\n",mv(),t/10,abs(t%10),F[i]); }
        setf(STOCK,BASEMV); sync(); say("back at %d MHz, %d mV. Highest speed passed: %d MHz\n",mhz(),mv(),best); fclose(lg); return r; }
    if(!strcmp(c,"climb")&&n>5){ int sec=atoi(a[2]),mf=atoi(a[3]),mx=atoi(a[4]),v=BASEMV,best=0,bv=0,f=1200,r=0,F0=0,V0=0; char sf[256]; if(strlen(a[5])>200) return 2; if(n>6&&atoi(a[6])==3) l2d=3; int ld=l2d; if(mf>MAXF) mf=MAXF; if(mx>MAXMV) mx=MAXMV;
        snprintf(sf,256,"%s/oc_log.txt",a[5]); if(!(lg=fopen(sf,"a"))){ perror(sf); return 1; } snprintf(sf,256,"%s/oc_state.txt",a[5]);
        say("---- climb to %d MHz, %d s a step, at most %d mV, L2 = CPU/%d\n",mf,sec,mx,ld); l2d=2; info(); if(!known()||base()) return 1; if(setf(STOCK,BASEMV)) return 1; if(refs()){ say("not stable at 1008 MHz\n"); return 1; } int p0=points(),q=points(); if(q>p0) p0=q; say("  1008 MHz = %d points\n",p0);
        FILE*h=fopen(sf,"r"); if(h){ if(fscanf(h,"%d %d",&F0,&V0)==2&&F0>=1200&&F0<=MAXF&&V0>=BASEMV&&V0<=MAXMV&&F0%24==0){ say("the last run froze at %d MHz, %d mV\n",F0,V0); f=F0; v=V0+25; } fclose(h); unlink(sf); sync(); }
        while(!stop_&&f<=mf){ if(v>mx){ say("%d MHz does not work with %d mV: limit reached\n",f,mx); break; }
            say("%d MHz, %d mV: starting (if this is the last line, the player froze here)\n",f,v); if((h=fopen(sf,"w"))){ fprintf(h,"%d %d\n",f,v); fflush(h); fsync(fileno(h)); fclose(h); } sync(); usleep(300000);
            l2d=ld; r=setf(f,v); if(!r) r=check(sec); int pt=0; if(!r){ pt=points(); q=points(); if(q>pt) pt=q; } int t=temp(); l2d=2; int e=setf(STOCK,BASEMV); unlink(sf); sync(); if(e){ say("could not go back to 1008 MHz: restart the player\n"); return 1; } if(stop_) break; if(r==2){ say("limit of the PLL reached\n"); break; }
            if(r){ say("%d MHz, %d mV: failed\n",f,v); v+=25; continue; }
            int real=(int)((long long)pt*STOCK/p0); say("%d MHz, %d mV: passed, %d points = about %d MHz really, power chip %d.%d C\n",f,v,pt,real,t/10,abs(t%10)); if(real<f*95/100) say("  slower than it should be: the clock is not what was asked for\n"); best=f; bv=v; if(t>750){ say("power chip above 75 C, stopped\n"); break; } if(f==mf) break; f+=48; if(f>mf) f=mf; }
        say("back at %d MHz, %d mV. Highest passed: %d MHz at %d mV\n",mhz(),mv(),best,bv); fclose(lg); return 0; }
    puts("ap80oc info | perf on/off | set MHZ [MV] | climb SEC MAXMHZ MAXMV DIR [L2DIV] | stock | test SEC | ramp SEC MV LOG"); return 2; }
