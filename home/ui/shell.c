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


static void usb_cb(int id,struct dlg*d){ dlg_close(); if(id) usb_mode_set(id-1); }
void shell_usb(void){ dlg_new(T("USB 模式","USB mode"),0); static const char*const z[4]={"USB DAC（声卡）","U 盘（传输文件）",0,"串口调试"},*const e[4]={"USB DAC","Mass storage",0,"Serial console"}; int m=usb_mode(); for(int i=0;i<4;i++){ if(!z[i]) continue; struct ditem*t=dlg_add(D_ROW,i+1,zh?z[i]:e[i]); t->on=i==m; } dlg_show(usb_cb); }
/* Lower-right panel, leaving the footer and the current page in place. */
enum { Q_X=62, Q_W=286, Q_H=60, Q_Y=NAV_Y-8-4*Q_H, Q_TRACK_END=280,
       Q_VOL=1, Q_LIGHT, Q_BT, Q_MORE };
static void quick_draw(void);
static int quick_open(void){
    struct dlg*d=dlg_cur();
    return d&&d->draw_panel==quick_draw;
}
static int track_x(void){ return zh?150:170; }
static int quick_event(void*u,struct ev*e){
    if(!quick_open()) return 1;
    if(e->id==Q_VOL||e->id==Q_LIGHT){
        if(e->t!=EV_DRAG&&e->t!=EV_UP) return 1;
        int x=track_x();
        float v=slide_v(e,x,Q_TRACK_END-x);
        if(e->id==Q_VOL) vol_set((int)(v*vol_max()+.5f));
        else sset(13,MAX(1,(int)(v*100+.5f)));
    }else if(e->t==EV_TAP&&(e->id==Q_BT||e->id==Q_MORE)){
        dlg_close();
        if(e->id==Q_BT) settings_bt();
        else { nav_home(); settings_open(); }
    }
    return 1;
}
static void quick_slider(int id,int x,int y,int value,int limit){
    const int radius=9, w=Q_TRACK_END-x;
    int fill=(CLAMP(value,0,limit)*w+limit/2)/limit;
    int cx=CLAMP(x+fill,x+radius,Q_TRACK_END-radius);
    r_rect(x,y-4,w,8,th->btn2);
    if(fill) r_rect(x,y-4,fill,8,th->accent);
    /* Use the cached corner mask only for the thumb. Keep the full drag area. */
    r_grad(cx-radius,y-radius,2*radius,2*radius,radius,ALLC,WHITE,WHITE);
    hit(id,x-14,y-24,w+28,48,H_DRAG);
}
static void quick_draw(void){
    const char*labels[]={T("音量","Volume"),T("亮度","Brightness"),T("蓝牙","Bluetooth"),T("更多...","More...")};
    int x=track_x(),f=zh?fs()+2:16;
    hit_owner(quick_event,0);
    hit(0,Q_X,Q_Y,Q_W,4*Q_H,H_QUIET);
    r_rect(Q_X,Q_Y,Q_W,4*Q_H,0xff777777);
    r_rect(Q_X+1,Q_Y+1,Q_W-2,4*Q_H-2,0xff111111);
    for(int i=0;i<4;i++){
        int id=i+1,y=Q_Y+i*Q_H,m=y+Q_H/2;
        if(i) r_rect(Q_X+12,y,Q_W-24,1,th->line);
        r_text(Q_X+18,m+f*3/8,f,id==Q_MORE?th->accent:WHITE,labels[i],id<=Q_LIGHT?x-Q_X-28:160);
        if(id<=Q_LIGHT){
            int n=id==Q_VOL?vol_get():gset(13);
            char b[12];
            snprintf(b,sizeof b,"%d",n);
            quick_slider(id,x,m,n,id==Q_VOL?vol_max():100);
            r_rtext(334,m+7,20,WHITE,b,48);
        }else{
            ui_press(id,Q_X+1,y+1,Q_W-2,Q_H-2,0);
            hit(id,Q_X,y,Q_W,Q_H,0);
            if(id==Q_BT) r_rtext(334,m+7,20,WHITE,con_bt()||bt_out()?T("已连接","Connected"):bt_get()?T("开启","On"):T("关闭","Off"),124);
        }
    }
}
static int can_open_player(void){ return N.has&&!radio_on(); }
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
   if(!can_open_player()) break;
   library_cancel_search();
   song_open();
   break;
 case 3: library_cancel_search(); nav_home(); break;
 case 4:
   library_cancel_search();
   dlg_new(0,0)->draw_panel=quick_draw;
   dlg_show(0);
   break;
 }
 return 1;
}
const int shell_icons[4]={IC_BACK,IC_NOW,IC_LIBRARY,IC_GEAR};
void shell_footer_base(void){
 r_rect(0,NAV_Y,360,480-NAV_Y,th->bg);
 r_rect(8,NAV_Y,344,1,0xff777777);
}
static void footer(struct page*p){
 int active=3;
 for(struct page*q=p;q;q=q->below){
   const char*n=q->c->name;
   if(!strcmp(n,"song")||!strcmp(n,"btsong")){ active=2; break; }
   if(!strcmp(n,"settings")){ active=4; break; }
 }
 if(quick_open()) active=4;
 hit_owner(nav_event,0);
 shell_footer_base();
 for(int i=1;i<=4;i++){
   int x=i*90-45,y=(NAV_Y+480)/2;
   int enabled=i!=2||can_open_player();
   u32 c=enabled?(i==active||hot(i)?th->accent:WHITE):0xff626262;
   hit(enabled?i:-1,x-45,NAV_Y,90,480-NAV_Y,0);
   r_icon(shell_icons[i-1],x-14,y-14,28,c);
 }
}
/* ---- volume ---- */
enum{ VOL_X=16,VOL_W=274,VOL_TOP=26+8,VOL_MS=1900 };
static struct{ u32 t; int on; } V;
void shell_volume(void){
    if(!s_screen()) return;
    V.t=msnow(); V.on=1;
    ui_dirty();
}
static void volume(void){
    if(!V.on) return;
    int left=VOL_MS-(int)(ui_now-V.t);
    if(left<=0){ V.on=0; return; }
    ui_after(left);
    int n=vol_get(),w=VOL_W*n/vol_max();
    char b[8];
    snprintf(b,sizeof b,"%d",n);
    /* Mask the full header, including the search field. */
    r_rect(0,26,360,54,th->bg);
    r_rect(VOL_X,VOL_TOP+19,VOL_W,6,th->btn2);
    if(w) r_rect(VOL_X,VOL_TOP+19,w,6,th->accent);
    r_rtext(344,VOL_TOP+29,18,th->text,b,48);
    hit_owner(0,0);
    hit(-1,0,26,360,54,0);
}
/* ---- power ---- */
static u32 power_deadline;
static void power_choice(int id,struct dlg*d){
    dlg_close();
    if(id==1||id==2) pw_go(id==2);
}
static int power_visible(void){
    struct dlg*d=dlg_cur();
    return d&&d->fn==power_choice;
}
void shell_power(void){
    struct dlg*d=dlg_cur();
    if(d&&d->lock) return;
    V.on=0;
    power_deadline=msnow()+10000;
    if(power_visible()) return;
    dlg_new(T("电源","Power"),0);
    dlg_add(D_ROW,1,T("关机","Power off"));
    dlg_add(D_ROW,2,T("重启","Restart"));
    dlg_btn(0,1,T("取消","Cancel"));
    dlg_show(power_choice);
}
int shell_key(int code,int down){
    if(!power_visible()) return 0;
    dlg_close();
    return 1;
}
/* ---- all together, above the pages ---- */
/* Only pages drawing a progress indicator request playback time updates. */
void shell_tick(void){
    N.watch=0;
    batt(&B);
    if(power_visible()){
        int remaining=(int)(power_deadline-ui_now);
        if(remaining>0) ui_after(remaining);
        else dlg_close();
    }
}
void shell_draw(void){
 struct page*p=nav_top();
 if(p&&!(p->c->flags&PF_NOBAR)){
   if(!(p->c->flags&PF_GUIDE)) footer(p);
   r_rect(0,0,360,26,th->bg);
   r_rect(8,25,344,1,0xff777777);
 }
 ui_dialogs();
 if(p&&!(p->c->flags&PF_NOBAR)) status(th->text);
 volume(); ui_notices();
}
void shell_off(void){ V.on=0; ui_dirty(); }
void shell_init(void){}
