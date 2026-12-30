/* Life inside the player's main loop. The player waits for its events in poll(); there the interface runs: fingers, pages, frames, background work.
 * The player goes back to its own work when a message for it has come or its waiting time is over. What it still draws by itself does not reach the panel:
 * its layers are filtered here, and only pages that have no successor yet ("guests") are collected in a picture, which is a page of ours like any other. */
#include "ui.h"
#include "loop.h"
#include "sys.h"
#include "apps.h"
#include "shell.h"
void*volatile home_ctx;
struct pfd{ int fd; short ev,re; };
/* ---- fingers: everything the driver has is taken at once; one position per frame, for the time of the frame ---- */
struct iev{ long s,us; u16 type,code; int val; }; struct smp{ int x,y; i64 t; };
static struct{ int fd,x,y,got,frame,drop,down,per; struct smp h[4]; int nh; struct{ int k; struct smp s; } q[32]; int n; int ex,ey,on; i64 et; struct iev out[8]; int no,io; } tc;
enum{ K_DOWN,K_MOVE,K_UP };
static i64 wall(void){ long t[2]; S2(4078,t,0); return t[0]*1000000LL+t[1]; }
static void push(int k,i64 t){ struct smp s={tc.x,tc.y,t}; if(k==K_MOVE){ if(tc.nh&&t-tc.h[tc.nh-1].t<1000){ tc.h[tc.nh-1].x=s.x; tc.h[tc.nh-1].y=s.y; } else { if(tc.nh){ int d=(int)(t-tc.h[tc.nh-1].t); if(d<60000) tc.per+=(d-tc.per)/8; } if(tc.nh==4){ memmove(tc.h,tc.h+1,3*sizeof s); tc.nh=3; } tc.h[tc.nh++]=s; } if(tc.n&&tc.q[tc.n-1].k==K_MOVE){ tc.q[tc.n-1].s=s; return; } }
    else if(k==K_DOWN){ tc.h[0]=s; tc.nh=1; } if(tc.n==32){ if(k==K_MOVE) return; memmove(tc.q,tc.q+2,30*sizeof tc.q[0]); tc.n=30; } tc.q[tc.n].k=k; tc.q[tc.n++].s=s; }
/* while the screen is off, and shortly after it has come on: the touch chip has just been started and may tell nonsense, or the end of a touch was never told.
 * A finger that is still there afterwards counts from then on, at the place where it is */
static int lit=1; static u32 lit_t; static int deaf(void){ return !lit||msnow()-lit_t<160; }
static void light_pass(void){ int v=s_screen()&&!*(volatile int*)0xb6dffc; if(v==lit) return; lit=v; lit_t=msnow(); tc.down=tc.on=tc.n=tc.nh=tc.got=0; tc.frame=tc.drop=0; ui_off(); }
static void event(const struct iev*e,i64 now){ if(e->type==3){ if(tc.frame) return; if(e->code==0||e->code==53){ tc.x=e->val; tc.got|=1; } else if(e->code==1||e->code==54){ tc.y=e->val; tc.got|=2; } } else if(e->type==1&&e->code==330) tc.got|=e->val?8:4; else if(e->type==0&&e->code==2) tc.frame=1; else if(e->type==0&&e->code==3) tc.drop=1;
    else if(e->type==0&&e->code==0&&deaf()){ tc.got=tc.frame=tc.drop=tc.down=0; } else if(e->type==0&&e->code==0){ i64 t=e->s*1000000LL+e->us; if(t>now||now-t>500000) t=now; if(tc.drop){ static u8 key[96]; tc.drop=0; if((int)S3(4054,tc.fd,0x40604518u,key)>=0&&!(key[330/8]>>(330%8)&1)) tc.got=4; } if(tc.got&4){ if(tc.down) push(K_UP,t); tc.down=0; } else if(tc.got){ push(tc.down?K_MOVE:K_DOWN,t); tc.down=1; } tc.got=tc.frame=0; } }
static void drain(void){ static struct iev b[64]; struct pfd p={tc.fd,1,0}; for(int k=0;k<8;k++){ p.re=0; if((int)S3(4188,&p,1,0)<=0||!(p.re&1)) return; int r=k_read(tc.fd,b,sizeof b); if(r<16) return; i64 now=wall(); for(int i=0;i<r/16;i++) event(b+i,now); } }
static void where(i64 t,int*x,int*y){ int n=tc.nh; const struct smp*l=&tc.h[n-1]; *x=l->x; *y=l->y; if(n<2) return; const struct smp*a=l-1,*b=l; if(t<l->t){ while(a>tc.h&&t<a->t){ a--; b--; } if(t<a->t) t=a->t; } else { if(t-l->t>20000+tc.per) return; if(t-l->t>8000) t=l->t+8000; } int d=(int)(b->t-a->t),u=(int)(t-a->t); if(d<2000||d>60000) return; *x=CLAMP(a->x+(b->x-a->x)*u/d,0,359); *y=CLAMP(a->y+(b->y-a->y)*u/d,0,479); }
int touch_idle(void){ return !tc.on&&!tc.down&&!tc.n&&tc.io>=tc.no; }
static void raw(int type,int code,int val){ if(tc.no<8) tc.out[tc.no++]=(struct iev){0,0,type,code,val}; }
static void out(int k,int x,int y,i64 t){ tc.on=k!=K_UP; if(k!=K_UP){ tc.ex=x; tc.ey=y; } tc.et=t; ui_touch(k,tc.ex,tc.ey,t); }
/* a guest takes the finger from ui_touch() and gets raw events: one at a time */
void guest_touch(int k,int x,int y){ if(tc.io>=tc.no) tc.no=tc.io=0; if(k==K_UP){ raw(1,330,0); raw(0,0,0); } else { raw(3,53,x); raw(3,54,y); raw(0,0,0); } }
/* 1: something was told */
static int fingers(void){ drain(); if(tc.n||tc.down) s_awake(); i64 now=wall(); if(now<tc.et) tc.et=0; int since=(int)MIN(now-tc.et,1000000LL);
    while(tc.n&&tc.q[0].k!=K_MOVE){ int k=tc.q[0].k; struct smp s=tc.q[0].s; tc.n--; memmove(tc.q,tc.q+1,tc.n*sizeof tc.q[0]); if(k==K_UP){ if(tc.on) out(K_UP,s.x,s.y,s.t); } else out(K_DOWN,s.x,s.y,s.t); if(tc.io<tc.no) return 1; }
    if(tc.n>1){ struct smp s=tc.q[0].s; tc.n--; memmove(tc.q,tc.q+1,tc.n*sizeof tc.q[0]); if(tc.on&&(s.x!=tc.ex||s.y!=tc.ey)) out(K_MOVE,s.x,s.y,s.t); return 1; }
    if(!tc.on){ if(tc.n&&!tc.down) tc.n=0; return 0; } if(!tc.nh) return 0; if(since<11000) return 0; int lag=CLAMP(tc.per-6000,5000,30000),x,y; where(now-lag,&x,&y); if(now-lag>=tc.h[tc.nh-1].t) tc.n=0; if(x==tc.ex&&y==tc.ey) return 0; out(K_MOVE,x,y,now-lag); return 1; }
__attribute__((visibility("default"))) long read(int fd,void*b,size_t n){ if(fd>0&&fd==tc.fd&&tc.io<tc.no&&n>=16){ *(struct iev*)b=tc.out[tc.io++]; return 16; } return S3(4003,fd,b,n); }
/* ---- layers of the player ---- */
static struct image G; static u32*gpx; static int g_on,g_seen; static u32 g_t;
int guest_on(void){ return g_on; } const struct image*guest_image(void){ return gpx?&G:0; }
static int pre(const char*s,const char*p){ while(*p&&*s==*p) s++,p++; return !*p; }
/* never seen: they have successors here */
static int gone(const int*l){ const char*n=(const char*)l[0]; static const char*const k[]={"vg_topbar","vg_pull_up_menu","vg_launcher","vg_screensavers","vg_dialog","vg_step_hiby","vg_ap_mini","vg_keyboard","vg_radio","vg_listview_fm","vg_listview_bt","vg_set_sub_back","vg_language_topbar","vg_listview_language","vg_exception"}; if(!n) return 1; if(l[3]<2||l[4]<2) return 1; for(int i=0;i<COUNT(k);i++) if(pre(n,k[i])) return 1; return 0; }
static int cull(int*a,int*o){ if(a[14]>=o[14]) return 0; return !gone(o); }
static int*order(int*root){ int*h=(int*)root[11],*o=0,*tail=0,*nx; for(int*n=h;n;n=nx){ nx=(int*)n[3]; if(gone((int*)((int*)n[0])[8])) continue; n[2]=(int)tail; n[3]=0; if(tail) tail[3]=(int)n; else o=n; tail=n; } return o; }
static int*order_d(int*root){ int*h=order(root); int any=0; for(int*n=h;n;n=(int*)n[3]){ const int*l=(const int*)((int*)n[0])[8]; if(l[1]<355&&l[1]>-355&&l[2]<475&&l[2]+l[4]>5) any=1; } if(any&&!gpx){ gpx=calloc(SW*SH,4); G=(struct image){gpx,SW,SH,SW,r_gen(),IM_RGB}; } g_on=any&&gpx; if(any) g_seen=1; return h; }
struct rect{ int x,y,w,h; const u32*src; int r5,stride,r7; };
static int blit(void*u,int n,const struct rect*r){ (void)u; if(!g_on) return 0; for(;n>0;n--,r++){ if(!r->src) continue; int x0=MAX(r->x,0),y0=MAX(r->y,0),x1=MIN(r->x+r->w,SW),y1=MIN(r->y+r->h,SH); for(int y=y0;y<y1;y++) if(x1>x0) memcpy(gpx+y*SW+x0,r->src+(long)(y-r->y)*(r->stride/4)+(x0-r->x),(x1-x0)*4); } G.gen=r_gen(); ui_dirty(); return 0; }
static void guest_free(void){ if(gpx&&!g_on&&msnow()-g_t>1500){ free(gpx); gpx=0; } if(g_on) g_t=msnow(); }
/* ---- the loop ---- */
__attribute__((visibility("default"))) int ioctl(int fd,unsigned long rq,void*arg){ if((rq&0xff00)==0x4600) { if(rq==0x80044660u||rq==0x80044661u||rq==0x80044620u) return scr_player(rq,arg); r_forget(); } return kioctl(fd,rq,arg); }
__attribute__((visibility("default"))) int poll(struct pfd*p,unsigned long n,int t){ if(n!=2||!p||p[0].fd!=*(int*)0xb6e478||p[0].fd<=0||!scr_ready()) return (int)S3(4188,p,n,t);
    if(tc.fd!=p[0].fd){ memset(&tc,0,sizeof tc); tc.fd=p[0].fd; tc.per=12000; } u32 t0=msnow(); p[0].re=p[1].re=0;
    for(;;){ sys_pass(); light_pass(); song_pass(); guest_pass(); guest_free(); if(tc.io<tc.no){ p[0].re=1; return 1; } fingers(); if(tc.io<tc.no) continue;
        if(home_ctx) ui_frame(); struct pfd q={p[1].fd,p[1].ev,0}; int w=tc.on?4:ui_wait(),left=t<0?250:t-(int)(msnow()-t0); if(left<0) left=0; if(w<0||w>left) w=left; if(g_on&&w>8) w=8; if(w>100) w=100;
        struct pfd two[2]={q,{tc.fd,1,0}}; int r=(int)S3(4188,two,2,w); if(r>0&&two[0].re){ p[1].re=two[0].re; return 1; } if(r>0&&(two[1].re&8)){ p[0].re=two[1].re; return 1; } if((t>=0&&(int)(msnow()-t0)>=t)||sys_yield()) return 0; } }
/* card pulled while files were open: the system's unmount fails and the dead mount would block the next card */
extern int umount2(const char*,int);
static void*watch(void*x){ int stale=0; static char m[4096]; for(;;){ nap(1000); slurp("/proc/mounts",m,4096); if(strstr(m," /mnt/sd_0 ")&&S2(4033,"/sys/block/mmcblk0",0)<0){ if(++stale==4) umount2("/mnt/sd_0",2); } else stale=0; } return x; }
extern int mallopt(int,int),unsetenv(const char*);
static void hooks(void){ static const u32 o[6]={0x3c020117,0x8c42e530,0x104000c8,0x00000000,0x27bdffe0,0x3c020117},w[8]={0x8e820038,0x8ec30038,0x0043102a,0x1040003c,0x8e55002c,0x8fbc0010,0x8e16002c,0x8fbc0010}; u32*p=(u32*)0x46e680,*q=(u32*)0x893c50,*d=(u32*)0x894390,*t=(u32*)0x8945a0,*c=(u32*)0x504680; for(int i=0;i<6;i++) if(p[i]!=o[i]) return; for(int k=0;k<4;k++) if(q[k]!=w[k]) return; if(d[0]!=w[4]||d[1]!=w[5]||t[0]!=w[6]||t[1]!=w[7]) return;
    if(poke_open(0x46e680,16)||poke_open(0x893c50,0xa00)||poke_open(0x504680,256)) return; poke_jump(0x46e680,blit); poke_close(0x46e680,16);
    { u32 a=(u32)cull; const u32 z[12]={0x27bdffe0,0xafbf001c,0xafbc0018,0x02802021,0x3c190000|a>>16,0x37390000|(a&0xffff),0x0320f809,0x02c02821,0x8fbc0018,0x8fbf001c,0x03e00008,0x27bd0020}; memcpy(c,z,48); } q[0]=0x0c000000|(u32)c>>2; q[1]=0; q[2]=0;
    for(int v=1;v<3;v++){ u32 a=v==1?(u32)order_d:(u32)order,*e=c+12*v; const u32 z[12]={0x27bdffe0,0xafbf001c,0xafbc0018,0x3c190000|a>>16,0x37390000|(a&0xffff),0x0320f809,v==1?0x02402021:0x02002021,v==1?0x0040a821:0x0040b021,0x8fbc0030,0x8fbf001c,0x03e00008,0x27bd0020}; memcpy(e,z,48); } poke_close(0x504680,256);
    d[0]=0x0c000000|(u32)(c+12)>>2; d[1]=0; t[0]=0x0c000000|(u32)(c+24)>>2; t[1]=0; poke_close(0x893c50,0xa00); sys_init(); poke_seal(); ui_init(); spawn(watch,0); }
__attribute__((constructor)) static void init(void){ unsetenv("LD_PRELOAD"); char l[64]; long n=S3(4085,"/proc/self/exe",l,63); static const char w[]="hiby_player"; if(n<11||memcmp(l+n-11,w,11)) return; mallopt(-3,128*1024); mallopt(-1,64*1024); mallopt(-8,1); scr_init(); hooks(); }
