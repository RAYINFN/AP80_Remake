/* Fixed player navigation, status, volume and power overlays. */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "apps.h"
#include "ime.h"
#include "song.h"
#include "back.h"
#define BARH 25
static struct batt B;
/* ---- status bar ---- */
static void clock_(char*o){ time_t t=time(0); struct tm m; localtime_r(&t,&m); if(gset(41)) snprintf(o,16,"%02d:%02d",m.tm_hour,m.tm_min); else snprintf(o,16,"%d:%02d %s",m.tm_hour%12?m.tm_hour%12:12,m.tm_min,m.tm_hour<12?"AM":"PM"); ui_after((60-m.tm_sec)*1000+50); }
static void battery(int x,int y,u32 c){ int pc=B.pc; r_rrect(x,y,24,12,4,ALLC,A(c,0x60)); r_rrect(x+25,y+4,2,4,1,BR|TR,A(c,0x60)); int w=pc<0?0:MAX(pc*24/100,3); u32 f=B.st==1?th->accent:pc>=0&&pc<=15?0xfff0524f:c; r_clip(x,y,w,12,0); r_rrect(x,y,24,12,4,ALLC,f); r_pop(); if(B.st==1) r_icon(IC_BOLT,x+6,y,12,WHITE); }
static void status(u32 c){ char b[24]; clock_(b); r_cbtext(0,360,18,14,c,b); int x=10; if(N.has||radio_on()){ r_icon(N.play||radio_on()?IC_PLAY:IC_PAUSE,x,6,14,c); x+=19; } if(con_bt()||bt_get()){ r_icon(IC_BT,x,5,16,con_bt()||bt_out()?c:A(c,0x90)); x+=19; } if(con_usb()){ r_icon(IC_USB,x,5,16,c); x+=19; } if(lineout()){ r_text(x+1,18,12,c,"LO",24); x+=22; } if(scan_run()) ui_spin(x+8,13,6,c); snprintf(b,24,B.pc<0?"--":"%d%%",B.pc); battery(322,7,c); r_rtext(317,18,13,c,b,50); }

static int W_on(void); void dlg_off(void);
static void usb_cb(int id,struct dlg*d){ dlg_close(); if(id) usb_mode_set(id-1); }
void shell_usb(void){ dlg_new(T("USB 模式","USB mode"),0); static const char*const z[4]={"USB DAC（声卡）","U 盘（传输文件）",0,"串口调试"},*const e[4]={"USB DAC","Mass storage",0,"Serial console"}; int m=usb_mode(); for(int i=0;i<4;i++){ if(!z[i]) continue; struct ditem*t=dlg_add(D_ROW,i+1,zh?z[i]:e[i]); t->on=i==m; } dlg_show(usb_cb); }
static int nav_event(void*u,struct ev*e){
 if(e->t!=EV_TAP) return 1;
 struct page*p=nav_top();
 if(!p) return 1;
 switch(e->id){
 case 1:{
   struct ev back={.t=EV_TAP,.id=ID_HEAD};
   if((p->c->flags&PF_SHEET)||!p->c->event||!p->c->event(p,&back)) nav_back();
   break;
 }
 case 2:
   library_cancel_search();
   if(!radio_on()) song_open();
   break;
 case 3: library_cancel_search(); nav_home(); break;
 case 4: library_cancel_search(); nav_home(); settings_open(); break;
 }
 return 1;
}
static void footer(struct page*p){
 int active=3;
 for(struct page*q=p;q;q=q->below){
   const char*n=q->c->name;
   if(!strcmp(n,"song")||!strcmp(n,"btsong")){ active=2; break; }
   if(!strcmp(n,"settings")){ active=4; break; }
 }
 hit_owner(nav_event,0);
 r_rect(0,NAV_Y,360,480-NAV_Y,th->bg);
 r_rect(8,NAV_Y,344,1,0xff777777);
 for(int i=1;i<=4;i++){
   int x=i*90-45,y=(NAV_Y+480)/2;
   u32 c=i==active||hot(i)?th->accent:WHITE;
   hit(i,x-45,NAV_Y,90,480-NAV_Y,0);
   static const int icon[]={IC_BACK,IC_NOW,IC_LIBRARY,IC_GEAR};
   r_icon(icon[i-1],x-14,y-14,28,c);
 }
}
/* ---- volume ---- */
static struct{ u32 t; int on; struct spring s,v; } V;
void shell_volume(void){ if(!s_screen()) return; V.t=msnow(); if(!V.on&&V.s.v<.01f) V.v.v=vol_get()/(float)vol_max(); V.on=1; V.s.to=1; ui_dirty(); }
static int vol_ev(void*u,struct ev*e){ if(e->t==EV_DRAG||e->t==EV_UP){ float v=CLAMP((286-e->y)/186.f,0,1); vol_set((int)(v*vol_max()+.5f)); V.t=msnow(); } return 1; }
static void volume(void){ if(V.on&&(int)(ui_now-V.t)>1900){ V.on=0; V.s.to=0; } if(V.on) ui_after(1910-(int)(ui_now-V.t)); if(!spring(&V.s,17)&&!V.on) return; int n=vol_get(); V.v.to=n/(float)vol_max(); spring(&V.v,24); hit_owner(vol_ev,0); float q=CLAMP(V.s.v,0,1); r_push((int)(70*(1-q)),0,(int)(255*q)); r_rrect(291,39,60,289,30,ALLC,0x1c000000); r_rrect(292,40,58,286,29,ALLC,th->light?0xfaffffff:0xf4262c34); char b[8]; snprintf(b,8,"%d",n); r_cbtext(292,58,68,18,th->text,b); r_rrect(303,82,36,206,18,ALLC,th->btn2); r_clip(303,82,36,206,18); int h=(int)(206*CLAMP(V.v.v,0,1)+.5f); r_rect(303,288-h,36,h,th->accent); r_pop(); r_icon(n?IC_VOL:IC_VOL0,310,295,22,th->dim); hit(1,288,40,66,286,H_DRAG); r_pop(); }
/* ---- power ---- */
static struct{ int on,go,at; u32 t; struct spring s; } W;
static int W_on(void){ return W.on; } void shell_power(void){ if(W.on) return; W.on=1; W.t=msnow(); W.s.to=1; ui_dirty(); } static void power_end(void){ if(!W.on) return; W.on=0; W.s.to=0; pw_free(); ui_dirty(); }
static int power_ev(void*u,struct ev*e){ W.t=msnow(); if(e->t==EV_TAP){ if(e->id==1||e->id==2){ W.go=e->id; W.t=msnow(); } else power_end(); } return 1; }
static void power(void){ if(W.on&&!W.go&&(int)(ui_now-W.t)>10000) power_end(); if(W.on) ui_after(500); if(!spring(&W.s,17)&&!W.on) return; float q=CLAMP(W.s.v,0,1); hit_owner(power_ev,0); r_push(0,0,(int)(255*q)); r_rect(0,0,360,480,W.go?0xff000000:0xd8080a0d); hit(-1,0,0,360,480,0); if(!W.go){ static const u32 c[2]={0xffe0504c,0xff2f7df0}; for(int i=0;i<2;i++){ int x=i?258:102,y=205; r_rrect(x-38,y-38,76,76,38,ALLC,c[i]); if(hot(i+1)) r_rrect(x-38,y-38,76,76,38,ALLC,0x30ffffff); r_icon(i?IC_RESTART:IC_POWER,x-20,y-20,40,WHITE); r_ctext(x-75,150,y+74,18,WHITE,i?T("重启","Restart"):T("关机","Power off")); hit(i+1,x-60,y-60,120,150,0); } r_rrect(156,366,48,48,24,ALLC,WHITE); r_icon(IC_CLOSE,168,378,24,0xff101216); hit(3,110,340,140,100,0); } r_pop(); if(W.go&&++W.at>2){ int g=W.go; pw_go(g==2); W.go=0; } if(W.go) ui_dirty(); }
int shell_key(int code,int down){ if(!W.on) return 0; if(down!=2) power_end(); return 1; }
/* ---- all together, above the pages ---- */
/* Only pages drawing a progress indicator request playback time updates. */
void shell_tick(void){ N.watch=0; batt(&B); }
void shell_draw(void){
 struct page*p=nav_top();
 if(p&&!(p->c->flags&(PF_GUIDE|PF_NOBAR))&&!W_on()){
   footer(p);
   r_rect(0,0,360,26,th->bg);
   r_rect(8,25,344,1,0xff777777);
 }
 ui_dialogs();
 if(p&&!(p->c->flags&PF_NOBAR)) status(th->text);
 volume(); ui_notices(); power();
}
void shell_off(void){ V.on=0; V.s=(struct spring){0,0,0}; ui_dirty(); }
void shell_init(void){}
