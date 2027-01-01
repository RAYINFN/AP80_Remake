/* Radio. apd has the tuner and does the searching; the stations are kept here. */
#include "ui.h"
#include "sys.h"
#include "apps.h"
#include "song.h"
#include "back.h"
#define FMIN 76000
#define FMAX 108000
static const struct pclass radio_page; static struct{ int f,f0,drag; struct spring n; u32 t; int st[60],n_st,busy,ok; } R; enum{ I_DIAL=1,I_PSEEK,I_PSTEP,I_SAVE,I_NSTEP,I_NSEEK,I_ROW=0x1000 };
static int on_; int radio_on(void){ return on_; }
/* it sounds as long as its page is open, also with the screen off */
void radio_leave(void){ if(!on_) return; on_=0; apd("radio off"); struct page*p=nav_find(&radio_page); if(p){ if(p==nav_top()) nav_back(); else nav_drop(p); } }
int radio_khz(void){ return R.f; } void radio_cmd(int d){ if(!on_) return; if(d){ R.t=0; apd("rseek %d",d); } else radio_leave(); }
#define STF "/data/ap80_radio"
static void st_load(void){ char b[600]; R.n_st=0; if(slurp(STF,b,600)<=0) return; for(char*p=b;*p&&R.n_st<60;){ int f=strtol(p,&p,10); if(f>=FMIN&&f<=FMAX) R.st[R.n_st++]=f; while(*p&&(*p<'0'||*p>'9')) p++; } }
static void st_save(void){ char b[600]; int n=0; for(int i=0;i<R.n_st;i++) n+=snprintf(b+n,600-n,"%d\n",R.st[i]); spit(STF,b,n); }
static void hp_cb(int id,struct dlg*d){ dlg_close(); }
void radio_open(void){ if(con_busy()){ toast(T("正在作为音频设备使用","In use as a sound device")); return; } if(bt_out()){ toast(T("请先断开蓝牙耳机","Disconnect the Bluetooth headphones first")); return; } song_pause(); memset(&R,0,sizeof R); st_load(); R.f=CLAMP(gset(72),FMIN,FMAX); R.ok=AP.ok; on_=1; apd("radio %d",R.f); nav_open(&radio_page,0,NAV_ZOOM); if(s_headset()==0){ dlg_new(T("请插入耳机","Plug in headphones"),T("耳机线是收音机的天线，没有它收不到电台。","The cable of the headphones is the antenna of the radio.")); dlg_btn(1,1,T("知道了","OK")); dlg_show(hp_cb); } }
static void closed(struct page*p){ if(on_){ on_=0; apd("radio off"); } }
static void tune(int f){ f=CLAMP((f+50)/100*100,FMIN,FMAX); apd("radio %d",f); sset(72,f); R.f=f; R.t=ui_now; ui_dirty(); }
static int idx(int f){ for(int i=0;i<R.n_st;i++) if(R.st[i]==f) return i; return -1; }
static int cmpi(const void*a,const void*b){ return *(const int*)a-*(const int*)b; }
static void tick(struct page*p){ if(!R.drag&&(int)(ui_now-R.t)>600&&AP.src==1&&AP.busy!=2&&AP.fm!=R.f&&AP.fm>=FMIN){ R.f=AP.fm; if(!AP.busy) sset(72,R.f); ui_dirty(); } if(AP.busy!=R.busy){ R.busy=AP.busy; ui_dirty(); } if(AP.ok!=R.ok){ R.ok=AP.ok; if(AP.nst){ for(int i=0;i<AP.nst&&R.n_st<60;i++){ int k=0; while(k<R.n_st&&R.st[k]!=AP.sta[i]) k++; if(k==R.n_st) R.st[R.n_st++]=AP.sta[i]; } qsort(R.st,R.n_st,4,cmpi); st_save(); char b[60]; snprintf(b,60,T("找到 %d 个电台","%d stations found"),AP.nst); toast(b); } else toast(T("没有找到电台","No stations found")); } if(R.busy==2) ui_dirty(); ui_after(120); }
static void dial(int y0){ int y=row_box(0,150,0); if(y<0) return; char s[24]; if(!R.n.v||R.drag) R.n.v=R.f; R.n.to=R.f; { float d=R.n.v-R.n.to; if(d>6000||d<-6000) R.n.v=R.n.to+(d>0?6000:-6000); if(d<4&&d>-4) R.n.v=R.f; else spring(&R.n,16); } int F=(int)R.n.v; snprintf(s,24,"%d.%d",R.f/1000,R.f%1000/100); int w=btw(s,52),u=tw("MHz",17),x=180-(w+8+u)/2; r_btext(x,y+62,52,th->accent,s,w+4); r_text(x+w+8,y+62,17,th->dim,"MHz",60);
    r_clip(22,y+76,316,70,0); for(int k=(F-1700)/100;k<=(F+1700)/100;k++){ int f=k*100; if(f<FMIN||f>FMAX) continue; int X=180+(f-F)/10,dx=X<180?180-X:X-180,al=CLAMP(235-dx*200/160,0,255),st=idx(f)>=0,h=k%10==0?24:k%5==0?17:10; r_rrect(X-1,y+82,k%5==0||st?3:2,h,1,ALLC,st?A(th->accent,al):A(th->text,k%5==0?al:al*3/5)); if(k%10==0){ snprintf(s,24,"%d",f/1000); r_ctext(X-20,40,y+128,13,A(th->dim,al),s); } } r_pop(); r_rrect(178,y+76,4,38,2,ALLC,th->accent); hit(I_DIAL,12,y+66,336,84,H_DRAG|H_QUIET); (void)y0; }
static void draw(struct page*p){ r_rect(0,0,360,480,th->bg); list_begin(p,NAV_Y); dial(0); list_card_end(); int y=ls.y,sv=idx(R.f)>=0; static const s16 xs[5]={48,114,180,246,312}; static const u8 ic[5]={IC_PREV,IC_BACK,IC_HEART,IC_CHEV,IC_NEXT}; for(int i=0;i<5;i++){ int id=I_PSEEK+i,m=i==2; if(m) r_rrect(xs[i]-28,y,56,56,28,ALLC,th->card); if(hot(id)) r_rrect(xs[i]-26,y+2,52,52,26,ALLC,th->press); int z=m?28:i==0||i==4?32:28; r_icon(m&&sv?IC_HEARTF:ic[i],xs[i]-z/2,y+28-z/2,z,m&&sv?th->accent:th->text); hit(id,xs[i]-32,y-4,64,64,0); } ls.y+=68;
    if(R.n_st){ list_head(T("电台","Stations")); for(int i=0;i<R.n_st;i++){ int Y=row_box(I_ROW+i,54,0); if(Y<0) continue; char s[24]; snprintf(s,24,"%d.%d MHz",R.st[i]/1000,R.st[i]%1000/100); int on=R.st[i]==R.f; r_text(28,Y+27+fs()*3/8,fs(),on?th->accent:th->text,s,200); if(on) r_icon(IC_RADIO,304,Y+13,28,th->accent); } } else { list_gap(0); r_wrap(40,ls.y+30,280,15,22,th->dim,T("点心形保存当前频率，或用上方“搜台”自动搜索。","Tap the heart to keep a station, or search with the button above."),3,1); ls.y+=90; } list_end(p);
    r_rect(0,0,360,TOP,th->bg); if(p->s.y>0) r_rect(0,TOP-1,360,1,th->line); char b[40]; int hi=gset(76)!=0; snprintf(b,40,"%s%s",T("灵敏度 ","Range "),hi?T("高","high"):T("低","low")); char q[24]; if(R.busy==2) snprintf(q,24,"%d.%d",AP.at/1000,AP.at%1000/100); const char*t[2]={R.busy==2?q:T("搜台","Search"),b}; head_bar(HD_HOME,2,t,-1,0); r_rect(180,56,1,22,th->line); }
static int event(struct page*p,struct ev*e){ int id=e->id; if(id==I_DIAL){ if(e->t==EV_DOWN){ R.drag=1; R.f0=R.f; } else if(e->t==EV_DRAG){ R.f=CLAMP(R.f0-e->dx*10,FMIN,FMAX); } else if(e->t==EV_UP){ R.drag=0; if(R.f!=R.f0) tune(R.f); } return 1; } if(e->t!=EV_TAP) return 1; if(id>=I_ROW&&id<ID_HEAD){ if(id-I_ROW<R.n_st) tune(R.st[id-I_ROW]); return 1; }
    switch(id){ case ID_HEAD: nav_back(); break; case ID_HEAD+1: apd("rfind"); break; case ID_HEAD+2: sset(76,!gset(76)); break; case I_PSEEK: R.t=0; apd("rseek -1"); break; case I_NSEEK: R.t=0; apd("rseek 1"); break; case I_PSTEP: tune(R.f-100); break; case I_NSTEP: tune(R.f+100); break;
    case I_SAVE:{ int i=idx(R.f); if(i<0){ if(R.n_st>=60) break; R.st[R.n_st++]=R.f; qsort(R.st,R.n_st,4,cmpi); toast(T("已保存电台","Station kept")); } else { memmove(R.st+i,R.st+i+1,(--R.n_st-i)*4); toast(T("已移除电台","Station removed")); } st_save(); break; } } return 1; }
static const struct pclass radio_page={"radio",PF_ROOT,0,closed,draw,event,tick};
