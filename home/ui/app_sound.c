/* Equaliser: ten bands for each of nine kinds. The effect is made by apd; the curves are kept in a file. */
#include "ui.h"
#include "sys.h"
#include "apps.h"
#include "song.h"
#include "back.h"
static const struct pclass eq_page; enum{ I_ON=1,I_KIND,I_BANDS,I_PRE,I_RESET };
#define EQF "/data/ap80_eq"
/* in half dB; the last one is the preamplifier in dB */
static const signed char std_[9][11]={{0},{6,2,0,-4,-8,-8,-4,0,2,4},{-4,0,4,2,0,0,0,0,-4,-8},{0,16,16,8,0,0,0,0,4,4},{0,0,0,8,8,8,0,4,6,8},{-4,0,4,8,-4,-4,0,0,8,8},{-4,6,8,2,-4,-4,0,0,8,8},{-12,0,0,0,0,0,4,0,4,0},{-8,0,4,2,0,0,0,0,-8,-12}}; static signed char E_[9][11]; static void eq_load(void){ static int have; if(have) return; have=1; memcpy(E_,std_,sizeof E_); int f=k_open(EQF,0,0); if(f>=0){ signed char t[9][11]; if(k_read(f,t,sizeof t)==sizeof t) memcpy(E_,t,sizeof t); k_close(f); } }
int eq_at(int k,int i){ eq_load(); return E_[k][i]; } int eq_pre(int k){ eq_load(); return E_[k][10]; }
static float g[10]; static int gt,band=-1,pre; static u32 at;
static void g_get(void){ eq_load(); gt=CLAMP(gset(24),0,8); for(int i=0;i<10;i++) g[i]=E_[gt][i]/2.f; pre=E_[gt][10]; } static void apply(void){ for(int i=0;i<10;i++) E_[gt][i]=(signed char)(int)(g[i]*2+(g[i]<0?-.5f:.5f)); E_[gt][10]=pre; snd_eq(); at=msnow(); } static void keep(void){ spit(EQF,(char*)E_,sizeof E_); }
void eq_open(void){ g_get(); nav_open(&eq_page,0,NAV_PUSH); }
static const char*kname(int k){ static const char*const z[9]={"自定义","流行","蓝调","古典","爵士","摇滚","舞曲","金属","人声"},*const e[9]={"Custom","Pop","Blues","Classical","Jazz","Rock","Dance","Metal","Vocal"}; return zh?z[k]:e[k]; }
#define GMAX 12.f
static void eq_draw(struct page*p){ r_rect(0,0,360,480,th->bg); int on=gset(57)!=0; list_begin(p,NAV_Y); row(I_ON,IC_EQ,0,T("均衡器","Equaliser"),0,0,R_SW|(on?R_ON:0)); row(I_KIND,-1,0,T("预设","Preset"),0,kname(gt),R_CHEV); list_gap(0); int y=row_box(0,244,0); if(y>=0){ static const char*const f[10]={"31","62","125","250","500","1k","2k","4k","8k","16k"}; int Y=y+38,H=160; for(int i=0;i<=4;i++) r_rect(28,Y+H*i/4,304,1,i==2?th->faint:th->line); u32 c=on?th->accent:th->faint; int px=0,py=0; static struct spring s[10]; for(int k=0;k<10;k++){ s[k].to=g[k]; if(band==k) s[k].v=g[k]; else spring(s+k,18); int x=43+k*304/10,v=Y+H/2-(int)(CLAMP(s[k].v,-GMAX,GMAX)*H/2/GMAX),z=Y+H/2; r_rrect(x-2,Y,4,H,2,ALLC,th->btn2); if(v<z) r_rrect(x-2,v,4,z-v,2,ALLC,c); else r_rrect(x-2,z,4,v-z,2,ALLC,c); if(k){ int n=x-px; int o=py; for(int i=0;i<n;i+=2){ float t=i/(float)n; t=t*t*(3-2*t); int q=py+(int)((v-py)*t); r_rect(px+i,MIN(o,q)-1,2,MAX(o,q)-MIN(o,q)+2,A(c,0x80)); o=q; } } px=x; py=v; }
            for(int k=0;k<10;k++){ int x=43+k*304/10,v=Y+H/2-(int)(CLAMP(s[k].v,-GMAX,GMAX)*H/2/GMAX),r=band==k?10:8; r_rrect(x-r-1,v-r,2*r+2,2*r+2,r+1,ALLC,0x30000000); r_rrect(x-r,v-r,2*r,2*r,r,ALLC,on?WHITE:th->dim); r_ctext(x-16,32,y+224,12,th->dim,f[k]); char b[12]; int q=(int)(g[k]*10+(g[k]<0?-.5f:.5f)); if(q%10) snprintf(b,12,"%s%d.%d",q>0?"+":"-",(q<0?-q:q)/10,(q<0?-q:q)%10); else snprintf(b,12,"%s%d",q>0?"+":"",q/10); r_ctext(x-16,32,y+22,12,band==k?th->accent:th->dim,b); } hit(I_BANDS,20,y+26,320,186,H_DRAG|H_QUIET); }
    list_gap(0); y=row_box(0,64,0); if(y>=0){ char b[12]; r_text(28,y+38,fs(),th->text,T("前级增益","Preamp"),90); snprintf(b,12,"%+d dB",pre); r_rtext(332,y+37,15,th->dim,b,60); ui_slider(I_PRE,124,y+32,150,(pre+12)/24.f,8); } row(I_RESET,IC_RESTART,0,T("恢复这个预设","Reset this preset"),0,0,R_RED); list_card_end(); r_wrap(28,ls.y+16,304,13,18,th->dim,T("提升频段时会自动降低总音量，避免失真。","Raised bands lower the whole a little, so that nothing is distorted."),2,1); ls.y+=44; list_end(p);
    r_rect(0,0,360,TOP,th->bg); if(p->s.y>0) r_rect(0,TOP-1,360,1,th->line); head(HD_BACK,T("均衡器","Equaliser"),0); }
static void kind_cb(int id,struct dlg*d){ dlg_close(); if(!id) return; sset(24,id-1); g_get(); }
static int off(int s){ if(gset(s)) return 0; toast(T("请先打开开关","Switch it on first")); return 1; }
static int eq_ev(struct page*p,struct ev*e){ int id=e->id; if(id==I_BANDS){ static int no; static float g0; if(e->t==EV_DOWN){ no=!gset(57); band=no?-1:CLAMP((e->x-28)*10/304,0,9); g0=band<0?0:g[band]; return 1; } if(e->t==EV_UP){ if(no) off(57); else { apply(); keep(); } band=-1; return 1; } if(no||band<0) return 1; if(e->t==EV_DRAG){ float v=g0-e->dy*GMAX/80; v=CLAMP(v,-GMAX,GMAX); int q=(int)(v*2+(v<0?-.5f:.5f)); v=q/2.f; if(v!=g[band]){ g[band]=v; if((int)(msnow()-at)>90) apply(); } } return 1; }
    if(id==I_PRE&&(e->t==EV_DRAG||e->t==EV_UP)){ int v=(int)(slide_v(e,124,150)*24+.5f)-12; if(v!=pre||e->t==EV_UP){ pre=v; if(e->t==EV_UP||(int)(msnow()-at)>90) apply(); if(e->t==EV_UP) keep(); } return 1; }
    if(e->t!=EV_TAP) return 1; switch(id){ case ID_HEAD: nav_back(); break; case I_ON: sset(57,!gset(57)); break; case I_KIND: if(off(57)) break; dlg_new(T("预设","Preset"),0); { static const u8 o[9]={0,1,5,3,4,6,8,2,7}; for(int i=0;i<9;i++) dlg_add(D_ROW,o[i]+1,kname(o[i]))->on=o[i]==gt; } dlg_show(kind_cb); break; case I_RESET: if(off(57)) break; memcpy(E_[gt],std_[gt],11); g_get(); apply(); keep(); toast(T("已恢复","Done")); break; } return 1; }
static const struct pclass eq_page={"eq",0,0,0,eq_draw,eq_ev,0};
