/* Dialogs, menus, notices. One dialog at a time; a program describes it with dlg_new() ... dlg_show(fn) and gets the answer: the number of a button or row, 0 when it was
 * dismissed. Ticks, sliders and choices are kept in the description (chg is told of every change). A field for text brings the keyboard with it (ime.c). */
#include "ui.h"
#include "shell.h"
#include "ime.h"
#define W 300
#define X0 30
static struct dlg cur,next; static int open_; static u32 fade_start; static int keyboard_height; static struct scroll scr;
struct dlg*dlg_new(const char*t,const char*b){ free(next.body); memset(&next,0,sizeof next); snprintf(next.title,sizeof next.title,"%s",t?t:""); next.body=b&&*b?strdup(b):0; return &next; }
struct ditem*dlg_add(int k,int id,const char*s){ struct ditem*t=next.it+(next.n<COUNT(next.it)?next.n++:COUNT(next.it)-1); memset(t,0,sizeof *t); t->k=k; t->id=id; snprintf(t->s,sizeof t->s,"%s",s?s:""); return t; }
void dlg_btn(int id,int kind,const char*s){ if(next.nb>=3) return; next.b[next.nb].id=id; next.b[next.nb].kind=kind; snprintf(next.b[next.nb++].s,32,"%s",s); }
/* The keyboard spring can outlive the 100 ms fade. Reserve space only
   for the current editor, including its last visible frame. */
static void release_keyboard(void){
    if(!keyboard_height) return;
    ime_reset();
    keyboard_height=0;
}
void dlg_show(void(*fn)(int,struct dlg*)){
    if(open_&&cur.fn&&cur.fn!=fn){
        void(*f)(int,struct dlg*)=cur.fn;
        cur.fn=0;
        struct dlg k=next;
        next.body=0;
        f(0,&cur);
        free(next.body);
        next=k;
    }
    release_keyboard();
    free(cur.body);
    cur=next;
    next.body=0;
    cur.fn=fn;
    fade_start=ui_now;
    open_=1;
    memset(&scr,0,sizeof scr);
    for(int i=0;i<cur.n;i++) if(cur.it[i].k==D_EDIT){
        ime_show(1);
        keyboard_height=ime_height();
        break;
    }
    ui_dirty();
}
void dlg_close(void){
    if(!open_) return;
    open_=0;
    fade_start=ui_now;
    cur.fn=0;
    if(keyboard_height) ime_show(0);
    ui_dirty();
}
struct dlg*dlg_cur(void){ return open_?&cur:0; } int dlg_on(void){ return open_; }
static void answer(int id){ if(cur.fn) cur.fn(id,&cur); ui_dirty(); }
void dlg_gone(void){ if(!open_) fade_start=ui_now-100; }
void dlg_ok(void){ if(open_&&cur.nb) answer(cur.b[cur.nb-1].id); }
void dlg_off(void){ if(!open_||cur.lock) return; void(*f)(int,struct dlg*)=cur.fn; dlg_close(); if(f) f(0,&cur); }
static const char*part(const char*s,int i,char*o){ while(i&&*s) if(*s++=='|') i--; if(!*s) return 0; int n=0; while(*s&&*s!='|'&&n<30) o[n++]=*s++; o[n]=0; return o; }
#define IT 0x100
#define BT 0x200
static int event(void*u,struct ev*e){ if(!open_) return 1; int i=e->id-IT; if(e->id==-1){ if(e->t==EV_TAP&&!cur.lock) { void(*f)(int,struct dlg*)=cur.fn; dlg_close(); if(f) f(0,&cur); } return 1; }
    if(e->id>=BT){ if(e->t==EV_TAP) answer(cur.b[e->id-BT].id); return 1; } if(i<0||i>=cur.n) return 1; struct ditem*t=cur.it+i;
    if(t->k==D_SLIDE&&(e->t==EV_DRAG||e->t==EV_UP)){ int w=*t->r?210:252; t->v=slide_v(e,54,w); if(cur.chg) cur.chg(i,e->t==EV_UP,&cur); return 1; } if(e->t!=EV_TAP) return 1;
    switch(t->k){ case D_ROW: answer(t->id); break; case D_CHECK: t->on^=1; if(cur.chg) cur.chg(i,1,&cur); break; case D_OPT: for(int k=0;k<cur.n;k++) if(cur.it[k].k==D_OPT) cur.it[k].on=k==i; if(cur.chg) cur.chg(i,1,&cur); break; case D_EDIT: ime_tap(e->x-X0); break;
        case D_SEG: case D_COL:{ int n=t->k==D_COL?t->red:1; if(t->k==D_SEG) for(const char*p=t->s;*p;p++) n+=*p=='|'; t->on=CLAMP((e->x-X0-20)*n/260,0,n-1); if(cur.chg) cur.chg(i,1,&cur); } } return 1; }
static int height(const struct ditem*t){ switch(t->k){ case D_SLIDE: return 52; case D_PROG: return 30; case D_SPIN: return 70; case D_SEG: return 56; case D_COL: return 62; case D_BIG: return 50; case D_INFO: return 38; case D_EDIT: return 60; case D_TEXT: return *t->s?30:0; } return 48; }
static int rows(const struct ditem*t){ return t->k==D_CHECK||t->k==D_OPT||t->k==D_ROW; }
void ui_dialogs(void){ u32 elapsed=ui_now-fade_start;
    if(!open_&&elapsed>=100){ release_keyboard(); return; }
    float v=MIN(elapsed,100u)*.01f;
    if(!open_) v=1-v;
    if(elapsed<100) ui_dirty();
    int F=fs(); hit_owner(event,0);
    if(cur.draw_panel){
        hit(-1,0,0,360,480,0);
        r_push(0,0,(int)(255*v));
        cur.draw_panel();
        r_pop();
        return;
    }
    if(cur.menu){ int w=150; for(int i=0;i<cur.n;i++){ int q=tw(cur.it[i].s,F)+(cur.it[i].on?64:40); if(q>w) w=q; } if(w>300) w=300; int h=12+cur.n*48,x=CLAMP(cur.mx,10,350-w),y=cur.my; r_rect(0,0,360,480,A(0,dim_(70*v))); hit(-1,0,0,360,480,0); r_push(0,0,(int)(255*v)); r_rrect(x-1,y-1,w+2,h+2,21,ALLC,0x30000000); r_rrect(x,y,w,h,20,ALLC,th->veil); hit(0,x,y,w,h,H_QUIET);
        for(int i=0;i<cur.n;i++){ struct ditem*t=cur.it+i; int Y=y+6+i*48; ui_press(IT+i,x+6,Y+2,w-12,44,14); r_text(x+18,Y+24+F*3/8,F,t->on?th->accent:th->text,t->s,w-54); if(t->on) r_icon(IC_CHECK,x+w-36,Y+13,22,th->accent); hit(IT+i,x,Y,w,48,0); } r_pop(); return; }
    int y=22,th_=0,bl=0,hi=0,big=0; if(*cur.title) th_=r_wrap(0,0,260,F+2,F+10,0,cur.title,3,0); int hd=th_*(F+10); if(cur.body){ bl=r_wrap(0,0,262,16,23,0,cur.body,30,0); } for(int i=0;i<cur.n;i++){ hi+=height(cur.it+i); big|=rows(cur.it+i); } int by=bl*23+(bl?8:0),ft=cur.nb?66:12; int kb=keyboard_height,room=(kb?478-kb-26:452)-y-hd-ft,in=by+hi+(cur.n&&th_?6:0),view=MIN(in,room); int H=y+hd+view+ft; int top=26+((kb?480-kb-4:480)-26-H)/2;

    r_rect(0,0,360,480,A(0,dim_((th->light?102:150)*v))); hit(-1,0,0,360,480,0); r_push(0,0,(int)(255*v)); r_rrect(X0,top,W,H,24,ALLC,th->veil); hit(0,X0,top,W,H,H_QUIET); if(th_) for(int k=0;k<1;k++){ char b[300]; const char*s=cur.title; int Y=top+y+F-1; for(int i=0;i<th_;i++){ s=wrap1(b,300,s,260,F+2); r_btext(X0+20,Y,F+2,th->text,b,262); Y+=F+10; } }
    int Y=top+y+hd+(cur.n&&th_&&!bl?6:0); int sc=in>view+2; if(sc){ scroll_begin(&scr,Y,Y+view); Y=0; } if(bl){ r_wrap(X0+20,Y+16,262,16,23,th->dim,cur.body,30,1); Y+=by; }
    for(int i=0;i<cur.n;i++){ struct ditem*t=cur.it+i; int h=height(t),m=Y+h/2; u32 c=t->dis?th->faint:t->red?th->danger:th->text; if(rows(t)&&!t->dis){ ui_press(IT+i,X0+8,Y+2,W-16,h-4,14); hit(IT+i,X0,Y,W,h,0); } if(i&&rows(t)&&rows(t-1)) r_rect(X0+20,Y,260,1,th->line);
        switch(t->k){ case D_TEXT: r_ctext(X0+16,268,m+6,16,t->red?th->danger:th->dim,t->s); break;
        case D_CHECK:{ int e=X0+W-20; ui_switch(e-48,m-14,t->on,IT+i); if(*t->r){ r_rtext(e-58,m+5,14,th->dim,t->r,90); } r_text(X0+20,m+F*3/8,F,c,t->s,*t->r?120:206); break; }
        case D_OPT: r_text(X0+20,m+F*3/8,F,t->on?th->accent:c,t->s,226); if(t->on) r_icon(IC_CHECK,X0+W-44,m-12,24,th->accent); break;
        case D_ROW: r_text(X0+20,m+F*3/8,F,t->on?th->accent:c,t->s,*t->r?150:t->on?210:240); if(t->on) r_icon(IC_CHECK,X0+W-42,m-11,22,th->accent); if(*t->r) r_rtext(X0+W-20,m+6,16,th->dim,t->r,110); break;
        case D_SLIDE:{ int w=*t->r?210:252; ui_slider(IT+i,X0+24,m,w,t->v,8); if(*t->r) r_rtext(X0+W-20,m+6,16,th->dim,t->r,44); break; }
        case D_PROG:{ int k=(int)(260*CLAMP(t->v,0,1)); r_rrect(X0+20,m-4,260,8,4,ALLC,th->btn2); if(k>0) r_rrect(X0+20,m-4,MAX(k,8),8,4,ALLC,th->accent); break; }
        case D_SPIN: ui_spin(180,m,18,th->accent); break; case D_BIG: r_cbtext(X0,W,m+14,38,th->text,t->s); break;
        case D_INFO: r_text(X0+20,m+6,16,th->dim,t->s,110); r_rtext(X0+W-20,m+6,16,th->text,t->r,150); break;
        case D_SEG:{ int n=1; for(const char*p=t->s;*p;p++) n+=*p=='|'; int w=(260-6)/n; char b[32]; r_rrect(X0+20,m-20,260,40,20,ALLC,th->btn); for(int k=0;k<n;k++) if(part(t->s,k,b)){ if(k==t->on) r_rrect(X0+23+k*w,m-17,w,34,17,ALLC,th->accent); r_ctext(X0+23+k*w,w,m+6,16,k==t->on?WHITE:th->text,b); } hit(IT+i,X0,Y,W,h,H_QUIET); break; }
        case D_COL:{ int n=MAX(t->red,1),w=260/n; for(int k=0;k<n;k++){ int cx=X0+20+k*w+w/2; if(k==t->on) r_rrect(cx-22,m-22,44,44,22,ALLC,th->accent); r_rrect(cx-19,m-19,38,38,19,ALLC,th->veil); r_rrect(cx-17,m-17,34,34,17,ALLC,A(((u32*)t->r)[k],255)); } hit(IT+i,X0,Y,W,h,H_QUIET); break; }
        case D_EDIT: ime_field(X0+20,m-23,260,46); hit(IT+i,X0+20,Y,260,h,H_QUIET); break; } Y+=h; }
    if(sc) scroll_end(&scr,in); if(cur.nb){ int w=(268-(cur.nb-1)*10)/cur.nb,Yb=top+H-54; for(int i=0;i<cur.nb;i++) ui_button(BT+i,X0+16+i*(w+10),Yb,w,40,cur.b[i].s,cur.b[i].kind); } r_pop(); if(keyboard_height) ime_draw(v); }
/* ---- text ---- */
void dlg_edit(const char*hint,const char*t,int c,int max){ dlg_add(D_EDIT,0,""); ime_text(hint,t,c,max); }
int dlg_text(char*o,int z){ return ime_get(o,z); }
/* ---- notices ---- */
static struct{ char s[300]; u32 t; struct spring v; int on; } N;
void toast(const char*s){ if(!s||!*s) return; snprintf(N.s,300,"%s",s); N.t=msnow(); N.on=1; N.v.to=1; ui_dirty(); }
void ui_notices(void){ if(N.on&&(int)(ui_now-N.t)>2300){ N.on=0; N.v.to=0; } if(N.on) ui_after(2310-(int)(ui_now-N.t)); if(!spring(&N.v,16)&&!N.on) return; float v=CLAMP(N.v.v,0,1); int w=0; char b[200]; const char*s=N.s; int n=r_wrap(0,0,284,16,22,0,N.s,4,0); while(*s){ s=wrap1(b,200,s,284,16); w=MAX(w,tw(b,16)); } w=MIN(w+44,336); int h=n*22+18,y=400-h+(int)(16*(1-v)); u32 g=th->light?0xee2a3038:0xf03a424c; r_push(0,0,(int)(255*v)); r_rrect(180-w/2,y,w,h,MIN(h/2,20),ALLC,g); s=N.s; for(int i=0;i<n;i++){ s=wrap1(b,200,s,284,16); r_ctext(20,320,y+26+i*22,16,WHITE,b); } r_pop(); }
