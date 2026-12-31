/* The interface kit: pages, touch, movement, and the controls that all programs share.
 *
 * Drawing is immediate: draw() of whatever is visible runs for every frame that is needed and describes the whole picture; the renderer finds out what
 * changed. Things that can be touched are announced while they are drawn (hit), so there is no second description of the layout.
 * ui_dirty() asks for one more frame, a movement asks for the next one by itself. */
#pragma once
#include "gfx.h"
/* ---- language and looks ---- */
extern int zh; const char*T(const char*z,const char*e);
struct theme{ u32 bg,card,head,press,line,text,dim,faint,accent,btn,btn2,field,bar,danger,ok,scrim,veil; int light; };
extern const struct theme*th; extern const struct theme th_dark,th_light;
#define WHITE 0xffffffffu
int fs(void);                                     /* size of the texts chosen in the settings: 18, 20, 22 */
/* ---- movement ---- */
extern u32 ui_now; extern float ui_dt;            /* time of this frame in ms, seconds since the last */
void ui_dirty(void),ui_after(int ms);             /* a frame now / in so many ms */
struct spring{ float v,to,vel; };
int  spring(struct spring*s,float speed);         /* one step, critically damped; 1 while it moves (asks for the next frame itself) */
static inline int dim_(float a){ return (int)(a/9+.5f)*9; }      /* darkness over the whole screen changes in steps: what does not move need not be drawn for every frame */
float ease(float t);                              /* 0..1 -> 0..1, fast start, long end */
/* ---- touch ---- */
enum{ EV_TAP,EV_LONG,EV_DOWN,EV_UP,EV_DRAG,EV_PAN0,EV_PAN,EV_PAN1 };   /* DRAG: a slider; PAN0..1: a movement nobody else wants */
struct ev{ int t,id,x,y,dx,dy; float vx,vy; int horiz; };
typedef int evfn(void*u,struct ev*e);
enum{ H_DRAG=1,H_LONG=2,H_QUIET=4,H_VPAN=8,H_HPAN=16,H_PANONLY=256 };      /* slider / long press / no highlight / wants pans */
void hit(int id,int x,int y,int w,int h,int flags); void hit_owner(evfn*f,void*u);
int  hot(int id);                                 /* is it being pressed (for the present owner) */
extern int touching;
/* ---- scrolling ---- */
struct scroll{ float y,v; int max,y0,y1; u32 t; int on; };
void scroll_begin(struct scroll*s,int y0,int y1); void scroll_end(struct scroll*s,int height); int scroll_to(struct scroll*s,float y); int scroll_sees(int y,int h);
/* ---- pages ---- */
struct page; enum{ PF_ROOT=1,PF_PIC=2,PF_NOBAR=4,PF_FULL=8,PF_SHEET=16,PF_GUIDE=32 };   /* no way back by a swipe / picture up to the edge, white status bar */
enum{ NAV_PUSH,NAV_ZOOM,NAV_SHEET,NAV_FADE,NAV_NONE };
struct pclass{ const char*name; int flags; void(*open)(struct page*p); void(*close)(struct page*p); void(*draw)(struct page*p); int(*event)(struct page*p,struct ev*e); void(*tick)(struct page*p); };
struct page{ const struct pclass*c; struct page*below; int a,b; void*d; struct scroll s; int nav; float from[4]; int icon; };
struct page*nav_open(const struct pclass*c,int a,int nav); void nav_back(void),nav_home(void); struct page*nav_top(void); struct page*nav_find(const struct pclass*c); int nav_moving(void); void nav_replace(const struct pclass*c,int a); void nav_from(int x,int y,int w,int h,int icon); void nav_drop(struct page*p);
struct page*nav_has(const struct pclass*c);      /* only among the pages of the program in front */
/* ---- controls ---- */
enum{ HD_HOME,HD_BACK,HD_CLOSE };
#define TOP 110                                   /* end of the head */
#define ID_HEAD 0x7f00                            /* round button; head choices: +1... */
void head(int kind,const char*title,const char*sub); int head_bar(int kind,int n,const char*const*s,int on,int menu);   /* title pill / pill with choices */
void head_act(int id,int icon);                   /* round sign at the right end of the title */
/* list of rows in cards */
struct list{ int y,y0,card,n,first; }; extern struct list ls;
enum{ R_CHEV=1,R_SW=2,R_ON=4,R_CHECK=8,R_OFF=16,R_TALL=32,R_RED=64,R_PLAIN=128 };
void list_begin(struct page*p,int y1); void list_end(struct page*p); void list_gap(int h); void list_head(const char*s); void list_card(void),list_card_end(void);
int  row(int id,int icon,u32 tint,const char*title,const char*sub,const char*val,int flags);     /* gives the y of the row, -1 when out of sight */
int  row_box(int id,int h,int flags);             /* an empty row of height h */
int  row_slider(int id,int icon,float v,const char*val);
void ui_switch(int x,int y,int on,int key); void ui_check(int x,int y,int on); void ui_slider(int id,int x,int y,int w,float v,int thick); float slide_v(const struct ev*e,int x,int w);
void ui_button(int id,int x,int y,int w,int h,const char*s,int kind);     /* 0 plain, 1 blue, 2 red */
void ui_tile(int icon,int x,int y,int sz,u32 tint);                         /* sign on a coloured ground */
void ui_bar(int n,const int*id,const char*const*s,const u8*on);            /* bar with commands at the lower edge */
void ui_spin(int x,int y,int r,u32 c); void ui_empty(const char*s); void ui_press(int id,int x,int y,int w,int h,int r);
/* ---- dialogs and notices (dialog.c) ---- */
enum{ D_TEXT=1,D_CHECK,D_SLIDE,D_OPT,D_ROW,D_PROG,D_INFO,D_EDIT,D_SPIN,D_BIG,D_SEG,D_COL };
struct ditem{ u8 k,on,red,dis; short id; float v; char s[100],r[48]; };
struct dlg{ char title[200],*body; struct ditem it[24]; int n; struct{ short id; u8 kind; char s[32]; } b[3]; int nb; void(*fn)(int id,struct dlg*d); void(*chg)(int i,int end,struct dlg*d); void*u; int lock,menu,mx,my,tag; float cur; };
struct dlg*dlg_new(const char*title,const char*body); struct ditem*dlg_add(int k,int id,const char*s); void dlg_btn(int id,int kind,const char*s); void dlg_show(void(*fn)(int,struct dlg*)); void dlg_close(void); struct dlg*dlg_cur(void); int dlg_on(void);
void dlg_edit(const char*hint,const char*t,int cur,int max); int dlg_text(char*o,int z);
void toast(const char*s);
/* ---- the frame ---- */
void ui_init(void); int ui_frame(void); int ui_wait(void); int ui_pending(void); void ui_touch(int kind,int x,int y,i64 t); void ui_lang(void),ui_look(void); int ui_idle(void);
enum{
#include "icons.h"
IC_N };
