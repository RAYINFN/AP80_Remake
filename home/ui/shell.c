/* Fixed player navigation, status, volume, lock and power overlays. */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "apps.h"
#include "ime.h"
#include "song.h"
#include "back.h"
#define BARH 25
static struct batt B; static struct song S; 
/* ---- status bar ---- */
static void clock_(char*o){ time_t t=time(0); struct tm m; localtime_r(&t,&m); if(gset(41)) snprintf(o,16,"%02d:%02d",m.tm_hour,m.tm_min); else snprintf(o,16,"%d:%02d %s",m.tm_hour%12?m.tm_hour%12:12,m.tm_min,m.tm_hour<12?"AM":"PM"); ui_after((60-m.tm_sec)*1000+50); }
static void battery(int x,int y,u32 c){ int pc=B.pc; r_rrect(x,y,24,12,4,ALLC,A(c,0x60)); r_rrect(x+25,y+4,2,4,1,BR|TR,A(c,0x60)); int w=pc<0?0:MAX(pc*24/100,3); u32 f=B.st==1?th->accent:pc>=0&&pc<=15?0xfff0524f:c; r_clip(x,y,w,12,0); r_rrect(x,y,24,12,4,ALLC,f); r_pop(); if(B.st==1) r_icon(IC_BOLT,x+6,y,12,WHITE); }
static void status(u32 c){ char b[24]; clock_(b); r_cbtext(0,360,18,14,c,b); int x=10; if(S.has){ r_icon(S.play?IC_PLAY:IC_PAUSE,x,6,14,c); x+=19; } if(con_bt()||bt_get()){ r_icon(IC_BT,x,5,16,con_bt()||bt_out()?c:A(c,0x90)); x+=19; } if(con_usb()){ r_icon(IC_USB,x,5,16,c); x+=19; } if(lineout()){ r_text(x+1,18,12,c,"LO",24); x+=22; } if(scan_run()) ui_spin(x+8,13,6,c); snprintf(b,24,B.pc<0?"--":"%d%%",B.pc); battery(322,7,c); r_rtext(317,18,13,c,b,50); }
enum{ C_PREV=8,C_PLAY,C_NEXT,C_SONG };
static int W_on(void); void dlg_off(void);
void shell_song(int x,int y,int w,int ids){ u32 tx=ids?th->text:WHITE,dm=ids?th->dim:0xb0ffffff; r_rrect(x,y,w,64,20,ALLC,ids==2?th->light?0xd2ffffff:0xcc2e353d:ids?th->btn:0x2effffff); if(hot(C_SONG)) r_rrect(x,y,w,64,20,ALLC,ids?th->press:0x18ffffff); if(S.cover) r_image(S.cover,x+9,y+9,46,46,11,255,0); else { r_rrect(x+9,y+9,46,46,11,ALLC,ids==2?th->light?0x24000000:0x30ffffff:ids?th->btn2:0x30ffffff); r_icon(IC_NOTE,x+20,y+20,24,dm); }
    r_text(x+65,y+(S.has?28:38),16,S.has?tx:dm,S.has?S.t:T("无媒体","No media"),w-196); if(S.has) r_text(x+65,y+48,13,dm,S.a&&*S.a?S.a:" ",w-196); u32 c=S.has?tx:A(tx,0x60); int xs[3]={x+w-112,x+w-68,x+w-26}; static const u8 ic[3]={IC_PREV,IC_PLAY,IC_NEXT}; for(int i=0;i<3;i++){ int id=C_PREV+i; if(hot(id)) r_rrect(xs[i]-21,y+11,42,42,21,ALLC,ids?th->press:0x24ffffff); r_icon(i==1&&S.play?IC_PAUSE:ic[i],xs[i]-13,y+19,26,c); } if(S.has){ hit(C_SONG,x,y,w-134,64,H_VPAN); for(int i=0;i<3;i++) hit(C_PREV+i,xs[i]-22,y,44,64,H_VPAN); } }
static void con_card(int x,int y,int w,int bt,int pic){ char s[96]; u32 tx=pic?WHITE:th->text,dm=pic?0xb0ffffff:th->dim; con_line(bt,s); r_rrect(x,y,w,54,18,ALLC,pic?0x2effffff:th->btn); r_icon(bt?con_bt()?IC_BT:IC_HEAD:IC_USB,x+14,y+15,24,tx); const char*t=bt?con_bt()?T("已连接为蓝牙音频","Connected as Bluetooth audio"):BT.name:con_title(con_usb()); r_text(x+50,*s?y+24:y+33,16,tx,t,w-62); if(*s) r_text(x+50,y+43,13,dm,s,w-62); }
static void usb_cb(int id,struct dlg*d){ dlg_close(); if(id) usb_mode_set(id-1); }
void shell_usb(void){ dlg_new(T("USB 模式","USB mode"),0); static const char*const z[4]={"USB DAC（声卡）","U 盘（传输文件）",0,"串口调试"},*const e[4]={"USB DAC","Mass storage",0,"Serial console"}; int m=usb_mode(); for(int i=0;i<4;i++){ if(!z[i]) continue; struct ditem*t=dlg_add(D_ROW,i+1,zh?z[i]:e[i]); t->on=i==m; } dlg_show(usb_cb); }
static char m_n[24]; static void m_cmd(int c){ if(radio_on()) radio_cmd(c); else song_cmd(c); }
static void m_take(void){ song_now(&S); if(radio_on()){ int f=radio_khz(); snprintf(m_n,24,"%d.%d MHz",f/1000,f%1000/100); memset(&S,0,sizeof S); S.has=S.play=1; S.t=m_n; S.a=T("收音机","Radio"); } }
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
   if(!strcmp(p->c->name,"search")) nav_back();
   if(!radio_on()) song_open();
   break;
 case 3: nav_home(); break;
 case 4: nav_home(); settings_open(); break;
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
/* ---- lock screen ---- */
/* behind the clock: the wallpaper, the cover of the song (setting 74 = 1) or a picture out of the folder "screensavers" of the card (2), another one every time */
static struct image lkim; static u32 lk_ino; static void lock_next(void){ if(lockbg()!=2||!sd_there()) return; char*l; int c; if(f_list(SD "/screensavers",&l,&c)<0) return; const char*n=l; int m=0; static int last=-1; const char*v[200]; for(int i=0;i<c&&m<200;i++,n+=strlen(n+1)+2){ const char*e=strrchr(n+1,'.'); if(n[1]!='.'&&e&&(!strcasecmp(e,".jpg")||!strcasecmp(e,".jpeg")||!strcasecmp(e,".png")||!strcasecmp(e,".bmp"))) v[m++]=n+1; } if(m){ int k=usnow()/977%m; if(m>1&&k==last) k=(k+1)%m; last=k; char q[1400],*o=q; o+=sprintf(o,"(/usr/bin/wallconv -p '%s/screensavers/",SD); for(const char*s=v[k];*s&&o<q+1200;s++) if(*s=='\'') o+=sprintf(o,"'\\''"); else *o++=*s; strcpy(o,"' /tmp/lock.tmp 1 && mv -f /tmp/lock.tmp /tmp/lock.565) >/dev/null 2>&1 &"); s_cmd(q); } free(l); }
static void lock_ground(void){ int m=lockbg(); const struct image*im=m==1?song_pic():0; if(m==2){ struct kst s; if(!k_stat("/tmp/lock.565",&s)&&s.size==360*480*2&&(u32)s.ino!=lk_ino){ lk_ino=s.ino; if(lkim.px) S2(4091,lkim.px,360*480*2); lkim.px=0; int f=k_open("/tmp/lock.565",0,0); if(f>=0){ void*p=k_map(f,360*480*2); k_close(f); if(p) lkim=(struct image){p,360,480,360,r_gen(),IM_565}; } } if(lkim.px) im=&lkim; else ui_after(200); } if(!im){ home_wall(70); return; } if(im==&lkim) r_image(im,0,0,360,480,0,255,0); else r_part(im,26,0,156,208,0,0,360,480,0,255); r_grad(0,0,360,240,0,0,0x90000000,0x38000000); r_grad(0,240,360,240,0,0,0x38000000,0x90000000); }
static struct{ int on; struct spring s; int drag; } K; int shell_locked(void){ return K.on; }
static int lock_ev(void*u,struct ev*e){ if(e->t==EV_PAN0) K.drag=1; else if(e->t==EV_PAN) K.s.v=CLAMP(-e->dy/280.f,0,1); else if(e->t==EV_PAN1){ K.drag=0; int go=e->vy<-350||(K.s.v>.42f&&e->vy<250); K.s.to=go; K.s.vel=-e->vy/280; if(go){ K.on=0; s_unlock(); } } else if(e->t==EV_TAP) switch(e->id){ case C_PREV: m_cmd(-1); break; case C_PLAY: m_cmd(0); break; case C_NEXT: m_cmd(1); break; } return 1; }
static float lq=-1; int shell_lockas,shell_veil;       /* lockas: for the pictures of a movement: 1 closed, 2 away */
static void lock_step(void){ int on=s_locked(); lq=-1; if(on&&!K.on&&K.s.to<.5f){ K.on=1; lock_next(); K.s=(struct spring){0,0,0}; K.drag=0;  } if(!on&&K.on){ K.on=0; K.s.to=1; } if(!K.on&&K.s.v>=.995f){ if(!on) K.s=(struct spring){0,0,0}; return; } if(!K.on&&K.s.v<=0) return; if(!K.drag) spring(&K.s,14); float q=CLAMP(K.s.v,0,1); if(!K.on&&q>.99f){ K.s=(struct spring){0,0,0}; ui_dirty(); return; } lq=q; }
#define LON (shell_lockas?shell_lockas==1:K.on)
static void lock(void){ float q=shell_lockas==1?0:shell_lockas==2?-1:lq; if(q<0) return;
    hit_owner(lock_ev,0); r_push(0,0,(int)(255*(1-q))); lock_ground(); hit(-1,0,0,360,480,0); hit(1,0,0,360,480,H_VPAN|H_QUIET); r_push(0,-(int)(90*q),255); char b[24],d[48]; clock_(b); r_cbtext(0,360,132,64,WHITE,b); time_t t=time(0); struct tm m; localtime_r(&t,&m); static const char*const wz[7]={"星期日","星期一","星期二","星期三","星期四","星期五","星期六"},*const we[7]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"}; if(zh) snprintf(d,48,"%d月%d日 %s",m.tm_mon+1,m.tm_mday,wz[m.tm_wday]); else snprintf(d,48,"%s, %d/%d",we[m.tm_wday],m.tm_mon+1,m.tm_mday); r_ctext(0,360,164,17,0xd0ffffff,d);
    int y=394; if(con_usb()){ y-=62; con_card(16,y,328,0,1); } if(con_bt()||bt_out()){ y-=62; con_card(16,y,328,1,1); } if(S.has){ y-=72; shell_song(16,y,328,0); } r_pop(); r_push(0,-(int)(60*q),255); r_icon(IC_UP,170,418,20,0xd0ffffff); r_icon(IC_LOCK,167,436,26,WHITE); r_pop(); r_pop(); }
/* ---- power ---- */
static struct{ int on,go,at; u32 t; struct spring s; } W;
static int W_on(void){ return W.on; } void shell_power(void){ if(W.on) return; W.on=1; W.t=msnow(); W.s.to=1; ui_dirty(); } static void power_end(void){ if(!W.on) return; W.on=0; W.s.to=0; pw_free(); ui_dirty(); }
static int power_ev(void*u,struct ev*e){ W.t=msnow(); if(e->t==EV_TAP){ if(e->id==1||e->id==2){ W.go=e->id; W.t=msnow(); } else power_end(); } return 1; }
static void power(void){ if(W.on&&!W.go&&(int)(ui_now-W.t)>10000) power_end(); if(W.on) ui_after(500); if(!spring(&W.s,17)&&!W.on) return; float q=CLAMP(W.s.v,0,1); hit_owner(power_ev,0); r_push(0,0,(int)(255*q)); r_rect(0,0,360,480,W.go?0xff000000:0xd8080a0d); hit(-1,0,0,360,480,0); if(!W.go){ static const u32 c[2]={0xffe0504c,0xff2f7df0}; for(int i=0;i<2;i++){ int x=i?258:102,y=205; r_rrect(x-38,y-38,76,76,38,ALLC,c[i]); if(hot(i+1)) r_rrect(x-38,y-38,76,76,38,ALLC,0x30ffffff); r_icon(i?IC_RESTART:IC_POWER,x-20,y-20,40,WHITE); r_ctext(x-75,150,y+74,18,WHITE,i?T("重启","Restart"):T("关机","Power off")); hit(i+1,x-60,y-60,120,150,0); } r_rrect(156,366,48,48,24,ALLC,WHITE); r_icon(IC_CLOSE,168,378,24,0xff101216); hit(3,110,340,140,100,0); } r_pop(); if(W.go&&++W.at>2){ int g=W.go; pw_go(g==2); W.go=0; } if(W.go) ui_dirty(); }
int shell_key(int code,int down){ if(!W.on) return 0; if(down!=2) power_end(); return 1; }
/* ---- all together, above the pages ---- */
void shell_tick(void){ m_take(); lock_step(); batt(&B); }
void shell_draw(void){
 struct page*p=nav_top();
 if(p&&!(p->c->flags&(PF_GUIDE|PF_NOBAR))&&!LON&&!W_on()){
   footer(p);
   r_rect(0,0,360,26,th->bg);
   r_rect(8,25,344,1,0xff777777);
 }
 ui_dialogs(); lock();
 if(LON) status(WHITE);
 else if(p&&!(p->c->flags&PF_NOBAR)) status(th->text);
 volume(); ui_notices(); power();
}
void shell_off(void){ K.drag=0; if(K.on) K.s=(struct spring){0,0,0}; V.on=0; V.s=(struct spring){0,0,0}; ui_dirty(); }
void shell_init(void){}
