/* AP80 recovery: menu, update, factory settings. Runs as /init of the recovery kernel (and forks, the parent looks after the child). */
#include "sys.h"
#include "assets.h"
#include "store.c"
#include "update.c"
#include <poll.h>
#include <sys/wait.h>
#define W 360
#define H 480
#define C_BG 0x0b0d10
#define C_CARD 0x20252b
#define C_BLUE 0x3a86f5
#define C_RED 0xe5484d
#define C_BTN 0x353c45
#define C_TXT 0xf2f4f7
#define C_DIM 0x99a2ad
/* ---- picture: portrait canvas, the panel takes rows of 480 from the right edge on ---- */
static u32 cv[H][W],old[H][W]; static u8*fbm; static u32 fbhalf=480*360*4; static int fbf=-1; static u8 fbvar[160];
static void st_init(void);
static void fb_init(void){ if(node("/sys/class/graphics/fb0/dev","/dev/fb0",CHR)&&!getenv("REC_FB")) say("no fb0"); const char*p=getenv("REC_FB"); fbf=xopen(p?p:"/dev/fb0",RW,0); if(fbf<0){ say("fb0: %d",errno); return; } u8 fix[80]; memset(fix,0,80); if(!ioctl(fbf,0x4600,fbvar)) say("screen %ux%u %u bit",*(u32*)fbvar,*(u32*)(fbvar+4),*(u32*)(fbvar+24)); if(!ioctl(fbf,0x4602,fix)) { u32 L=*(u32*)(fix+20); say("line %u memory %u",*(u32*)(fix+44),L); if(L>=480*360*8&&L<480*360*12) fbhalf=L/2&~3u; }      /* the kernel rounds the memory of both pictures up to pages and cuts it in two: the second starts 1 KB later than 480 x 360 x 4 */
    st_init(); fbm=mmap(0,fbhalf*2,PROT_READ|PROT_WRITE,MAP_SHARED,fbf,0); if(fbm==MAP_FAILED){ fbm=0; say("mmap: %d",errno); } }
/* two pictures in turn: one is sent to the panel while the next is drawn. The kernel's queue takes the lower number first, so there is never more than one waiting. */
static volatile u32*bst; static struct{ int x0,y0,x1,y1; } dmg[2];
static void st_init(void){ xunlink("/dev/mem"); xmknod("/dev/mem",CHR|0600,1<<8|1); int m=xopen("/dev/mem",RD,0); if(m<0) return; char*q=mmap(0,4096,PROT_READ,MAP_SHARED,m,0x669000); if(q!=MAP_FAILED) bst=(volatile u32*)(q+0x4c4); close(m); }
static void wait_queue(void){ for(int i=0;bst&&i<80;i++){ u32 a=bst[0],b=bst[1]; if(a>3||b>3){ bst=0; return; } if(a!=2&&b!=2) return; usleep(400); } }
static void show(int x,int y,int w,int h){ if(x<0){ w+=x; x=0; } if(y<0){ h+=y; y=0; } if(x+w>W) w=W-x; if(y+h>H) h=H-y; if(w<=0||h<=0||!fbm) return;
    for(int i=0;i<2;i++){ if(dmg[i].x1<=dmg[i].x0){ dmg[i].x0=x; dmg[i].y0=y; dmg[i].x1=x+w; dmg[i].y1=y+h; continue; } if(x<dmg[i].x0) dmg[i].x0=x; if(y<dmg[i].y0) dmg[i].y0=y; if(x+w>dmg[i].x1) dmg[i].x1=x+w; if(y+h>dmg[i].y1) dmg[i].y1=y+h; }
    int g=0,two=ioctl(fbf,0x80044660u,&g)>=0&&g>=0&&g<2; if(!two) g=0; u8*o=fbm+(long)g*fbhalf; int Y0=dmg[g].y0,n=dmg[g].y1-Y0; static u32 row[8][H];
    for(int X=dmg[g].x0;X<dmg[g].x1;X+=8){ int c=dmg[g].x1-X<8?dmg[g].x1-X:8; for(int Y=0;Y<n;Y++){ const u32*s=&cv[Y0+Y][X]; for(int k=0;k<c;k++) row[k][Y]=s[k]|0xff000000u; } for(int k=0;k<c;k++) memcpy(o+((long)(W-1-X-k)*480+Y0)*4,row[k],n*4); }
    dmg[g].x0=dmg[g].x1=0; if(two){ wait_queue(); ioctl(fbf,0x80044661u,0); } else { dmg[1]=dmg[0]; if(ioctl(fbf,0x4606,fbvar)<0){} } }
static u32 mix(u32 a,u32 b,int k){ return ((((a&0xff00ff)*(256-k)+(b&0xff00ff)*k)>>8)&0xff00ff)|((((a&0xff00)*(256-k)+(b&0xff00)*k)>>8)&0xff00); }
static void box(int x,int y,int w,int h,u32 c){ for(int j=y;j<y+h;j++) if(j>=0&&j<H) for(int i=x;i<x+w;i++) if(i>=0&&i<W) cv[j][i]=c; }
static int isq(int n){ int r=0; for(int b=1<<14;b;b>>=1) if((r+b)*(r+b)<=n) r+=b; return r; }
/* rounded rectangle, y in 1/16 pixel */
static void rr16(int x,int y16,int w,int h,int r,u32 c){ int y0=y16>>4; for(int j=y0;j<=y0+h;j++){ if(j<0||j>=H) continue; int py=j*16+8-y16; if(py>=r*16+8&&py<=(h-r)*16-8&&x>=0&&x+w<=W&&r>0){ for(int i=x;i<x+w;i++) cv[j][i]=c; continue; } if(py<-8||py>h*16+8) continue; int cy=py<r*16?r*16-py:py>(h-r)*16?py-(h-r)*16:0; for(int i=x;i<x+w;i++){ if(i<0||i>=W) continue; int px=(i-x)*16+8,cx=px<r*16?r*16-px:px>(w-r)*16?px-(w-r)*16:0; int k=256; if(cx&&cy){ int d=r*16-isq(cx*cx+cy*cy); k=(d+8)*16; } else { int d=py<h*16-py?py:h*16-py; k=(d+8)*16; } if(k<=0) continue; cv[j][i]=k>=256?c:mix(cv[j][i],c,k); } } }
static void rr(int x,int y,int w,int h,int r,u32 c){ rr16(x,y*16,w,h,r,c); }
static void img(const struct img*m,int x,int y,u32 c,int a){ for(int j=0;j<m->h;j++) if(y+j>=0&&y+j<H) for(int i=0;i<m->w;i++){ int k=m->a[j*m->w+i]; if(k&&x+i>=0&&x+i<W) cv[y+j][x+i]=mix(cv[y+j][x+i],c,(k+(k>>7))*a>>8); } }
static void mid(const struct img*m,int cx,int cy,u32 c){ img(m,cx-m->w/2,cy-m->h/2,c,256); }
/* ---- pages ---- */
enum{ P_MENU,P_ASK,P_CARD,P_WORK,P_MSG }; enum{ A_OFF,A_BOOT,A_UP,A_RESET };
static int page=-1,sel,ask,msg,btn,press=-1,job; static int hl16;      /* hl16: where the highlight is right now */
#define RY(i) (72+(i)*90)
#define RH 80
static const struct{ const struct img*ic,*t; u32 c; } M[4]={{&i_off,&m_off,0xe5484d},{&i_boot,&m_boot,0x2fa866},{&i_up,&m_up,0x3a86f5},{&i_reset,&m_reset,0xf08c2e}};
/* below: the version of the system; red when something of the system is damaged */
#define VERY 453
static void d_ver(void){ char v[24]; memcpy(v,ck_ver,24); v[23]=0; int bad=ck_bad; if(!*v&&!bad) return; const struct img*a=bad?&v_bad:&v_sys; u32 c=bad?0xff5f5c:C_DIM; int w=a->w; if(*v) w+=8; const char*q; for(char*s=v;*s;s++) if((q=strchr(gl_set,*s))) w+=gl[q-gl_set]->w; int x=(W-w)/2,y=VERY-a->h/2; img(a,x,y,c,256); x+=a->w+8; for(char*s=v;*s;s++) if((q=strchr(gl_set,*s))){ const struct img*g=gl[q-gl_set]; img(g,x,y,c,256); x+=g->w; } }
static void d_menu(void){ box(0,0,W,H,C_BG); mid(&title,W/2,38,C_TXT); for(int i=0;i<4;i++) rr(16,RY(i),W-32,RH,18,C_CARD); rr16(16,hl16,W-32,RH,18,press>=0?mix(C_BLUE,0,60):C_BLUE);
    for(int i=0;i<4;i++){ rr(32,RY(i)+18,44,44,13,M[i].c); int d=hl16-RY(i)*16; if(d<0) d=-d; if(d<44*16) rr(32,RY(i)+18,44,44,13,mix(0xffffff,M[i].c,d*256/(44*16))); mid(M[i].ic,54,RY(i)+40,d<44*16?mix(M[i].c,0xffffff,d*256/(44*16)):0xffffff); img(M[i].t,92,RY(i)+40-M[i].t->h/2,C_TXT,256); }
    d_ver(); }
/* two buttons at the lower edge of a box */
static int by; static const struct img*bt[2]; static u32 bc;
static void d_btn(void){ box(40,by-4,280,52,C_CARD); for(int i=0;i<2;i++){ int x=i?186:46; if(btn==i) rr(x-3,by-3,134,50,16,0xffffff),rr(x-1,by-1,130,46,14,C_CARD); rr(x,by,128,44,13,press==i?mix(i?bc:C_BTN,0,70):i?bc:C_BTN); mid(bt[i],x+64,by+22,C_TXT); } }
static void d_ask(void){ press=-1; d_menu(); for(int j=0;j<H;j++) for(int i=0;i<W;i++) cv[j][i]=mix(cv[j][i],0,150); rr(24,136,312,208,24,C_CARD); int r=ask==A_RESET; mid(r?&q_rs:&q_up,W/2,172,C_TXT); mid(r?&q_rs1:&q_up1,W/2,212,C_DIM); mid(r?&q_rs2:&q_up2,W/2,238,C_DIM); by=278; bt[0]=&b_no; bt[1]=r?&b_wipe:&b_yes; bc=r?C_RED:C_BLUE; d_btn(); }
static void d_msg(void){ box(0,0,W,H,C_BG); rr(24,96,312,288,24,C_CARD); static const struct img*const T[]={0,&e_file,&e_bad,&e_card,&e_flash,&e_reset}; mid(&i_warn,W/2,170,0xf0a63a); mid(T[msg],W/2,250,C_TXT); by=316; bt[0]=&b_back; bt[1]=&b_retry; bc=C_BLUE; d_btn(); }
/* the turning ring of the shutdown screen */
#define S 72
static u8 cov[S][S],ang[S][S];
static void ring_init(void){ for(int y=0;y<S;y++) for(int x=0;x<S;x++){ float dx=x+.5f-S/2,dy=y+.5f-S/2; int d16=isq((int)((dx*dx+dy*dy)*256)); int a=(int)(3.2f*16)-(d16>29*16?d16-29*16:29*16-d16); a=a<0?0:a>16?16:a; cov[y][x]=(u8)(a*255/16); float ax=dx<0?-dx:dx,ay=dy<0?-dy:dy,q=ax<ay?ax/ay:ay/ax,t=q*(.7854f+.273f*(1-q)); if(ax>ay) t=1.5708f-t; if(dy>0) t=3.1416f-t; if(dx<0) t=6.2832f-t; ang[y][x]=(u8)(int)(t*40.743f); } }
#define RINGY 206
#define BARY 296
#define BARW 216
static void d_ring(u32 t){ int ph=(int)((u64)t*256/950)&255; for(int y=0;y<S;y++) for(int x=0;x<S;x++) if(cov[y][x]){ int k=(ph-ang[y][x])&255,v=255-k*255/215; if(v<26) v=26; cv[RINGY-S/2+y][W/2-S/2+x]=mix(C_BG,v<<16|v<<8|v,cov[y][x]+(cov[y][x]>>7)); } }
static float bar; static void d_bar(void){ int x=W/2-BARW/2; box(x-1,BARY-1,BARW+2,12,C_BG); rr(x,BARY,BARW,10,5,0x2a3037); int w=(int)(bar*BARW+.5f); if(w>0){ if(w<10) w=10; rr(x,BARY,w,10,5,C_BLUE); } }
static u32 pt;                /* when this page came */
static void d_card(u32 t){ float k=(t%2400)/2400.f; k=k<.5f?k*2:2-2*k; k=k*k*(3-2*k); box(W/2-48,180,96,120,C_BG); img(&i_sd,W/2-48,180,C_TXT,(int)(110+146*k)); }
static void draw(void){ switch(page){ case P_MENU: d_menu(); break; case P_ASK: d_ask(); break; case P_MSG: d_msg(); break; case P_CARD: box(0,0,W,H,C_BG); d_card(0); break; case P_WORK: box(0,0,W,H,C_BG); d_ring(0); d_bar(); } }
static u32 fa_t; static int fading;
static void go(int p){ int first=page<0; memcpy(old,cv,sizeof cv); page=p; press=-1; if(p==P_MENU) hl16=RY(sel)*16; if(p==P_ASK) btn=0; if(p==P_MSG) btn=1; if(p==P_WORK) bar=0; pt=ms(); draw(); if(first) memset(old,0,sizeof old); fa_t=ms(); fading=1; }
/* ---- the work goes on beside the picture ---- */
static volatile int jr,jdone; static void*jmain(void*x){ (void)x; int r=job==A_UP?do_update():do_reset(); __sync_synchronize(); jr=r; jdone=1; return 0; }
static void start(int j){ ck_end(); job=j; jdone=0; w_done=0; w_all=1; pthread_t t; go(P_WORK); if(pthread_create(&t,0,jmain,0)) jmain(0); else pthread_detach(t); }
static void leave(int off){ ck_end(); sync(); data_off(); sd_off(); sync(); if(getenv("REC_TEST")){ say(off?"power off":"restart"); exit(off?41:40); } syscall(NRC(88),0xfee1dead,672274793,off?0x4321fedc:0x01234567,0); nap(3000); syscall(NRC(88),0xfee1dead,672274793,0x01234567,0); for(;;) nap(1000); }
static void savelog(void){ if(!sd_on) return; int f=xopen(SD "/recovery_log.txt",WR|CREAT|TRUNC,0644); if(f>=0){ wrall(f,logb,logn); close(f); sync(); } }
static void unmark(void){ if(!touched&&data_mount()){ xunlink(MARK); data_off(); } }
static void act(int a){ switch(a){ case A_OFF: case A_BOOT: leave(a==A_OFF); break; case A_UP: case A_RESET: ask=a; go(P_ASK); } }
static void yes(int a){ if(a==A_RESET) start(a); else go(P_CARD); }
static void choose(int b){ if(page==P_ASK){ if(b) yes(ask); else go(P_MENU); } else if(page==P_MSG){ if(b) yes(job); else { unmark(); go(P_MENU); ck_start(); } } }
static void step(int d){ if(page==P_MENU){ sel=(sel+d+4)&3; } else if(page==P_ASK||page==P_MSG){ btn^=1; d_btn(); show(40,by-4,280,52); } }
static void key(int c){ if(fading&&ms()-fa_t<60) return; if(page==P_WORK) return; if(page==P_CARD){ if(c==116||c==164||c==28){ unmark(); go(P_MENU); } return; }
    switch(c){ case 165: case 115: case 103: case 106: step(-1); break; case 163: case 114: case 108: case 105: step(1); break;          /* 106 is the wheel turned up, like louder */ case 116: case 164: case 28: if(page==P_MENU) act(sel); else choose(btn); break; } }
static int hit(int x,int y){ if(page==P_MENU){ for(int i=0;i<4;i++) if(x>=16&&x<W-16&&y>=RY(i)-4&&y<RY(i)+RH+4) return i; } else if(page==P_ASK||page==P_MSG){ if(y>=by-10&&y<by+54) return x<W/2?0:1; } return -1; }
static void repress(int p){ press=p; if(page==P_MENU){ if(p>=0) sel=p; d_menu(); show(16,RY(0)-4,W-32,RY(3)+RH+8-RY(0)); } else if(page==P_ASK||page==P_MSG){ if(p>=0) btn=p; d_btn(); show(40,by-4,280,52); } }
/* ---- keys and touch ---- */
static int in[8],nin; static struct{ int f,x,y,down,was,swap; } ts={-1};
static void in_open(void){ char*l=names("/sys/class/input"); xmkdir("/dev/input",0755); EACH(n,l) if(!strncmp(n,"event",5)&&nin<8){ char s[80],d[60],nm[80]="?"; snprintf(s,80,"/sys/class/input/%s/dev",n); snprintf(d,60,"/dev/input/%s",n); if(node(s,d,CHR)) continue; int f=xopen(d,RD|NONB,0); if(f<0) continue; struct input_absinfo a,b; u8 bits[8]; memset(bits,0,8); ioctl(f,EVIOCGNAME(79),nm); int abs=ioctl(f,EVIOCGBIT(EV_ABS,8),bits)>=0&&((bits[0]&3)==3||(bits[6]&0x60)==0x60); in[nin++]=f; if(abs&&ts.f<0){ int c=(bits[6]&0x60)==0x60?0x35:0; ts.f=f; if(!ioctl(f,EVIOCGABS(c),&a)&&!ioctl(f,EVIOCGABS(c+1),&b)){ ts.swap=a.maximum>b.maximum&&b.maximum>0; say("touch %s %d x %d",nm,a.maximum,b.maximum); } } else say("keys %s",nm); } free(l); const char*t=getenv("REC_IN"); if(t){ int f=xopen(t,RW|NONB,0); if(f>=0){ in[nin++]=f; ts.f=f; } } }
static void touch(void){ int x=ts.swap?ts.y:ts.x,y=ts.swap?ts.x:ts.y; if(fading&&ms()-fa_t<60) return; if(ts.down&&!ts.was){ int p=hit(x,y); if(page==P_CARD||page==P_WORK) p=-1; if(p>=0) repress(p); } else if(ts.down&&press>=0){ if(hit(x,y)!=press) repress(-1); } else if(!ts.down&&ts.was&&press>=0){ int p=press; repress(-1); if(page==P_MENU) act(p); else choose(p); } ts.was=ts.down; }
/* The wheel's contacts chatter: one click arrives as a handful of turns, some of them backwards. The first of a group counts, the rest of it (less than 70 ms
 * apart) does not; when the wheel is turned on and on, there is a step every 220 ms. A turn the other way needs a pause before it. 1 = leave it out */
static int wheel(int c,const struct input_event*e){ static unsigned last,took; static int dir; if(c!=105&&c!=106) return 0; const unsigned*q=(const unsigned*)e; unsigned t=q[0]||q[1]?q[0]*1000u+q[1]/1000:(unsigned)ms(); unsigned gap=t-last,since=t-took; last=t; if(dir){ if(gap<70&&since<220) return 1; if(c!=dir&&(gap<180&&since<450)) return 1; if(since<110) return 1; } dir=c; took=t; return 0; }
static void input(void){ struct input_event e[32]; for(int i=0;i<nin;i++){ int n; while((n=read(in[i],e,sizeof e))>=16){ static int mt,pos; for(int k=0;k<n/16;k++){ int t=e[k].type,c=e[k].code,v=e[k].value; if(t==EV_KEY){ if(c==BTN_TOUCH){ ts.down=v!=0; if(!v) pos=0; } else if(v==1&&!wheel(c,e+k)) key(c); } else if(in[i]==ts.f&&t==EV_ABS){ if(c==0||c==0x35){ ts.x=v; pos=1; } if(c==1||c==0x36){ ts.y=v; pos=1; } if(c==0x39){ if(v<0) ts.down=0,pos=0; else pos=1; } } else if(in[i]==ts.f&&t==EV_SYN){ if(c==SYN_MT_REPORT){ mt=1; } else if(c==SYN_REPORT){ if(pos) ts.down=1; else if(mt) ts.down=0; mt=pos=0; touch(); } } } } } }
static int ui(void){ logf_=xopen("/dev/console",WR,0); ring_init(); fb_init(); in_open(); char m[32]=""; if(data_mount()){ slurp(MARK,m,32); data_off(); } else say("internal storage not readable"); say("start: %s",m[0]?m:"menu"); sel=0; job=A_UP; if(!strncmp(m,"update",6)) go(P_CARD); else { go(P_MENU); ck_start(); }
    u32 lt=0,lc=0; for(;;){ u32 t=ms(); int busy=fading||page==P_WORK||(page==P_MENU&&hl16!=RY(sel)*16); struct pollfd pf[8]; for(int i=0;i<nin;i++) pf[i]=(struct pollfd){in[i],POLLIN,0}; poll(pf,nin,busy?10:page==P_CARD?30:200); input(); u32 dt=t-lt; lt=t; if(dt>100) dt=100;
        if(fading){ int e=(int)(ms()-fa_t); if(e>=190){ fading=0; draw(); show(0,0,W,H); } else { static u32 keep[H][W]; int k=190-e; k=256-(int)((i64)k*k*k*256/(190*190*190)); memcpy(keep,cv,sizeof cv); for(int j=0;j<H;j++) for(int i=0;i<W;i++) if(old[j][i]!=keep[j][i]) cv[j][i]=mix(old[j][i],keep[j][i],k); show(0,0,W,H); memcpy(cv,keep,sizeof cv); } continue; }
        if(page==P_MENU){ static u32 vs; u32 k=1; for(char*s=ck_ver;*s;s++) k=k*31+(u8)*s; k=k*2+ck_bad; if(k!=vs){ vs=k; d_menu(); show(0,VERY-14,W,30); } } if(page==P_MENU){ int to=RY(sel)*16; if(hl16!=to){ int a=hl16,d=to-hl16; int s=(int)(d*(1-1/(1+dt*.018f+dt*dt*.00016f))); if(!s) s=d>0?1:-1; if(d>-10&&d<10) hl16=to; else hl16+=s; d_menu(); int y0=(a<hl16?a:hl16)/16-2,y1=(a>hl16?a:hl16)/16+RH+3; /* the neighbours change their icon colour */ y0=y0<RY(0)-2?RY(0)-2:y0; show(16,y0-44>RY(0)-2?y0-44:RY(0)-2,W-32,y1-y0+88); } }
        if(page==P_CARD){ if(t-lc>300){ lc=t; int r=sd_poll(); if(r>0) { start(A_UP); continue; } if(r<0&&t-pt>4000){ msg=E_CARD; go(P_MSG); continue; } } d_card(t-pt); show(W/2-48,180,96,120); }
        if(page==P_WORK){ d_ring(t-pt); show(W/2-S/2,RINGY-S/2,S,S); float to=w_all?(float)w_done/w_all:0; if(to>1) to=1; if(jdone&&!jr) to=1; float d=to-bar; if(d>0){ int w0=(int)(bar*BARW+.5f); bar+=d*(1-1/(1+dt*.006f)); if(d<.002f) bar=to; if((int)(bar*BARW+.5f)!=w0){ d_bar(); show(W/2-BARW/2,BARY,BARW,10); } }
            if(jdone){ if(jr){ msg=jr; savelog(); data_off(); say("error %d",jr); if(jr==E_CARD) sd_off(); go(P_MSG); } else if(bar>=.999f){ d_bar(); show(W/2-BARW/2,BARY,BARW,10); nap(250); leave(0); } } }
    } }
int main(int c,char**v){ (void)c; (void)v; if(getpid()!=1&&!getenv("REC_TEST")) return 1; xmkdir("/proc",0755); xmkdir("/sys",0755); xmkdir("/dev",0755); xmkdir(SD,0755); xmkdir(DATA,0755); xmkdir(ROOTFS,0700); if(getenv("REC_TEST")) return ui(); mount("proc","/proc","proc",0,0); mount("sysfs","/sys","sysfs",0,0); int f=xopen("/proc/sys/kernel/printk",WR,0); if(f>=0){ if(write(f,"4",1)<0){} close(f); }
    for(int n=0;;n++){ int p=fork(); if(!p){ setsid(); _exit(ui()); } int s; for(;;){ int r=(int)waitpid(-1,&s,0); if(r==p||(r<0&&errno!=EINTR)) break; } if(n>=4) syscall(NRC(88),0xfee1dead,672274793,0x01234567,0); nap(700); } }
