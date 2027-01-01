/* Home screen: two pages of programs over the wallpaper; a long press picks an icon up to put it elsewhere. */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "apps.h"
#define HN 6
#define CW 180
#define CH 200
struct prog{ const char*id,*zh,*en; int icon; u32 c0,c1; void(*open)(void); };
static const struct prog P[HN]={{"player","播放器","Music",IC_NOTE,0xff9a8cff,0xff5746d6,player_open},{"fm","收音机","Radio",IC_RADIO,0xffffb05c,0xfff2681f,radio_open},{"book","电子书","Books",IC_BOOK,0xffff8fb4,0xffe8396f,book_open},{"sysset","系统设置","Settings",IC_GEAR,0xffa9b2bd,0xff5b6572,settings_open},{"step","文件管理","Files",IC_FOLDER,0xff7cc4ff,0xff2b78e4,files_open},{"theme","任务管理器","Tasks",IC_GAUGE,0xff6fdcb4,0xff1c9b74,tasks_open}};
static u8 ord[HN]={0,1,2,3,4,5}; static struct spring pg; static struct{ int on,drag,x,y; struct spring px[HN],py[HN]; u32 edge; } E;
void home_icon(int k,int x,int y,int sz,int a){ if(k<0||k>=HN) return; const struct prog*p=P+k; int r=sz*28/100; if(a<255) r_push(0,0,a); r_grad(x,y,sz,sz,r,ALLC,p->c0,p->c1);  int g=sz*58/100; r_icon_as(p->icon,55,x+(sz-g)/2,y+(sz-g)/2,g,WHITE); if(a<255) r_pop(); }
/* ---- wallpaper: 360 x 480, 16 bit, mapped from a file so that the kernel may drop it ---- a file of an older system is 720 wide: its middle */
static struct image wall; static u32 wall_z; static void*wall_m; int wall_ver;
static void wall_load(void){ static int have=-1; static u32 lt; if(!wall.px&&have==wall_ver){ if((int)(msnow()-lt)<700){ ui_after(750); return; } have=-1; } if(have==wall_ver) return; lt=msnow(); have=wall_ver; if(wall_m) S2(4091,wall_m,wall_z); wall_m=0; memset(&wall,0,sizeof wall); struct kst s; int f=k_open(WALL,0,0); if(f<0) return; if(!k_stat(WALL,&s)&&(s.size==720*480*2||s.size==360*480*2)){ wall_m=k_map(f,s.size); int o=s.size==720*480*2,tw=0; const u16*q=wall_m; if(wall_m&&o){ /* an upright picture stood there twice, side by side */ tw=1; for(int i=0;i<360*480&&tw;i+=37){ const u16*r=q+i/360*720+i%360; if(*r!=r[360]) tw=0; } } if(wall_m){ wall=(struct image){(u16*)wall_m+(o&&!tw?180:0),360,480,o?720:360,r_gen(),IM_565}; wall_z=s.size; } } k_close(f); }
void home_wall(int dim){ wall_load(); if(wall.px) r_image(&wall,0,0,360,480,0,255,0); else r_grad(0,0,360,480,0,0,0xff1c2c4a,0xff090c12); if(dim) r_rect(0,0,360,480,A(0,dim)); }
const struct image*home_img(void){ wall_load(); return wall.px?&wall:0; }
/* ---- order ---- */
#define HFILE "/data/home_order"
static void load(void){ static int done; if(done) return; done=1; char b[128]; if(slurp(HFILE,b,128)<=0) return; u8 o[HN]; int n=0; char*p=b; while(*p&&n<HN){ char w[16]; int l=0; while(*p==' '||*p=='\n') p++; while(*p&&*p!=' '&&*p!='\n'){ if(l<15) w[l++]=*p; p++; } w[l]=0; if(!l) break; for(int k=0;k<HN;k++) if(!strcmp(w,P[k].id)){ int d=0; for(int i=0;i<n;i++) d|=o[i]==k; if(!d) o[n++]=k; } } for(int k=0;k<HN&&n<HN;k++){ int d=0; for(int i=0;i<n;i++) d|=o[i]==k; if(!d) o[n++]=k; } memcpy(ord,o,HN); }
static void save(void){ char b[128]; int n=0; for(int i=0;i<HN;i++) n+=snprintf(b+n,128-n,"%s%c",P[ord[i]].id,i<HN-1?' ':'\n'); int f=k_open(HFILE ".tmp",0x301,0644); if(f<0) return; int r=k_write(f,b,n); S1(4118,f); k_close(f); if(r==n) k_rename(HFILE ".tmp",HFILE); }
static void slot(int i,float*x,float*y){ *x=i/4*360+i%2*CW; *y=48+i/2%2*CH; }
static int place(int k){ for(int i=0;i<HN;i++) if(ord[i]==k) return i; return 0; }
static void draw(struct page*p){ load(); spring(&pg,15); float v=pg.v,w=CLAMP(v,0,1); int off=(int)(v*360+(v<0?-.5f:.5f)); home_wall(E.on?86:0); r_grad(0,0,360,60,0,0,0x66000000,0); hit(1000,0,0,360,480,H_HPAN|H_LONG|H_QUIET);
    for(int z=0;z<2;z++) for(int i=0;i<HN;i++){ int k=ord[i]; float sx,sy; slot(i,&sx,&sy); if((E.on&&E.drag==k)!=z) continue; int lift=0; if(E.on){ E.px[k].to=sx; E.py[k].to=sy; if(E.drag==k){ E.px[k].v=E.px[k].to=E.x+off-CW/2; E.py[k].v=E.py[k].to=E.y-94; lift=1; } spring(E.px+k,16); spring(E.py+k,16); sx=E.px[k].v; sy=E.py[k].v; } int X=(int)(sx+.5f)-off,Y=(int)(sy+.5f); if(X<=-CW||X>=360) continue;
        if(E.on&&!lift) r_rrect(X+10,Y+10,CW-20,CH-28,24,ALLC,0x1cffffff); int sz=lift?106:96,o=(CW-sz)/2; int h=!E.on&&hot(k); r_shadow(X+o,Y+24-(lift?6:0),sz,sz,sz*28/100,lift?20:14,lift?14:7,lift?0x78000000:0x68000000); home_icon(k,X+o,Y+24-(lift?6:0),sz,lift?225:255); if(h) r_rrect(X+o,Y+24,sz,sz,sz*28/100,ALLC,0x40000000);
        const char*n=T(P[k].zh,P[k].en); int F=fs(); r_ctext(X+4,CW-8,Y+150,F,0x90000000,n); r_ctext(X+4,CW-8,Y+149,F,0x70000000,n); r_ctext(X+4,CW-8,Y+148,F,WHITE,n); hit(k,X+CW/2-60,Y+14,120,150,H_HPAN|H_LONG|(E.on?H_DRAG:0)); }
    if(E.on){ r_ctext(0,360,42,15,WHITE,T("拖动图标调整顺序","Drag the icons to arrange them")); ui_button(1001,114,436,132,38,T("完成","Done"),1); }
    for(int i=0;i<2;i++){ float a=i?w:1-w; int x=170+i*20; if(E.on) x=i?290:70; r_rrect(x-4,452,8,8,4,ALLC,A(0xffffff,90+(int)(160*a))); } }
static int event(struct page*p,struct ev*e){ static float p0; int page=pg.to>.5f; if(e->t==EV_PAN0){ p0=pg.v; } else if(e->t==EV_PAN){ float v=p0-e->dx/360.f; if(v<0) v*=.3f; if(v>1) v=1+(v-1)*.3f; pg.v=pg.to=v; pg.vel=0; } else if(e->t==EV_PAN1){ int t=e->vx<-250?1:e->vx>250?0:pg.v>.5f; pg.to=t; pg.vel=-e->vx/360; }
    else if(e->t==EV_LONG&&!E.on){ memset(&E,0,sizeof E); E.on=1; E.drag=-1; for(int k=0;k<HN;k++){ float x,y; slot(place(k),&x,&y); E.px[k].v=x; E.py[k].v=y; } return e->id<HN?2:1; } else if(e->t==EV_TAP){ if(e->id==1001){ E.on=0; save(); } else if(e->id<HN&&!E.on){ int i=place(e->id); nav_from(i%2*CW+42-0,48+i/2%2*CH+24,96,96,e->id); app_go(e->id); } }
    else if(E.on&&e->id<HN){ if(e->t==EV_DRAG){ E.drag=e->id; E.x=e->x; E.y=e->y; int side=e->x>336&&!page?1:e->x<24&&page?-1:0; if(!side) E.edge=0; else if(!E.edge) E.edge=ui_now|1; int c=e->x<CW?0:1,r=e->y<48+CH?0:1,s=MIN(page*4+r*2+c,HN-1),o=place(e->id); if(s!=o&&!side){ int v=ord[o]; if(o<s) memmove(ord+o,ord+o+1,s-o); else memmove(ord+s+1,ord+s,o-s); ord[s]=v; } } else if(e->t==EV_UP) E.drag=-1; } return 1; }
/* where a program goes to when it is left: to its icon, or, when that lies on the other page, to the middle of the screen (0). -1: only an end to arranging */
void home_first(void){
    pg.to=0;
    pg.vel=0;
    ui_dirty();
}

int home_show(int k,float*f){ load(); if(E.on){ E.on=0; save(); } if(k<0||k>=HN) return 0; int i=place(k); if(i/4!=(pg.to>.5f)){ f[0]=132; f[1]=184; f[2]=96; f[3]=128; return 0; } pg=(struct spring){i/4,i/4,0}; f[0]=i%2*CW+42; f[1]=48+i/2%2*CH+24; f[2]=f[3]=96; return 1; } int home_busy(void){ return E.on; }
void home_start(int k){ if(k>=0&&k<HN) P[k].open(); } const char*home_name(int k){ return k<0||k>=HN?"":T(P[k].zh,P[k].en); }
static void tick(struct page*p){ if(E.on&&E.edge&&E.drag>=0){ if(ui_now-E.edge>550){ pg.to=pg.to>.5f?0:1; E.edge=0; } else ui_after(100); } }
const struct pclass home_page={"home",PF_ROOT|PF_PIC,0,0,draw,event,tick};
