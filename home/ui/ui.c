/* The interface kit: see ui.h */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "ime.h"
#include "movie.h"
/* ---- looks ---- */
const struct theme th_dark={ .bg=0xff0b0d10,.card=0xff181c22,.head=0xff1c2128,.press=0x20ffffff,.line=0x14ffffff,.text=0xffeef0f2,.dim=0xff8d949c,.faint=0xff59616b,.accent=0xff3e91ff,.btn=0xff2a2f36,.btn2=0xff343c46,.field=0xff0b0d10,.bar=0xff272d35,.danger=0xffff6b6b,.ok=0xff34c98a,.scrim=0x99000000,.veil=0xff20252c,.light=0 };
const struct theme th_light={ .bg=0xfff2f3f6,.card=0xffffffff,.head=0xffffffff,.press=0x12000000,.line=0x12000000,.text=0xff15181c,.dim=0xff6f767e,.faint=0xffa9afb7,.accent=0xff2f7df0,.btn=0xffe8ebef,.btn2=0xffdde2e8,.field=0xffeef0f3,.bar=0xffffffff,.danger=0xffd83a3a,.ok=0xff1f9d68,.scrim=0x66000000,.veil=0xffffffff,.light=1 };
const struct theme*th=&th_dark; int zh=1;
const char*T(const char*z,const char*e){ return zh?z:e; }
static int fsz=18; int fs(void){ return fsz; }
void ui_lang(void){ u16 w[64]; memset(w,0,sizeof w); s_ini("launcher.ini","sys_set",w,63); zh=!w[0]||(w[0]>=0x4e00&&w[0]<0x9fff); }
void ui_look(void){ int f=gset(71); fsz=f==2?22:f==1?20:18; th=s_light()?&th_light:&th_dark; ui_dirty(); }
/* ---- movement ---- */
u32 ui_now; float ui_dt; static int dirty=1; static u32 timer; static int timed;
void ui_dirty(void){ dirty=1; }
void ui_after(int ms){ u32 t=msnow()+ms; if(!timed||(int)(t-timer)<0){ timer=t; timed=1; } }
int spring(struct spring*s,float w){ float x=s->v-s->to; if(x<.0014f&&x>-.0014f&&s->vel<.03f&&s->vel>-.03f){ s->v=s->to; s->vel=0; return 0; } float d=w*ui_dt,e=1/(1+d+.48f*d*d+.235f*d*d*d),q=(s->vel+w*x)*ui_dt; s->vel=(s->vel-w*q)*e; s->v=s->to+(x+q)*e; ui_dirty(); return 1; }
float ease(float t){ t=CLAMP(t,0,1); t=1-t; return 1-t*t*t; }
/* ---- what can be touched ---- */
#define H_STOP 64
#define H_SCROLL 128
struct zone{ int id; s16 x0,y0,x1,y1; int flags; evfn*f; void*u; struct scroll*s; };
#define NZ 220
static struct zone Z[NZ]; static int nz; static evfn*own; static void*own_u; static int mute;
void hit_owner(evfn*f,void*u){ own=f; own_u=u; }
static void zone(int id,int x,int y,int w,int h,int fl,struct scroll*s){ if(mute||nz>=NZ) return; int b[4]; r_bounds(b); x+=r_x(); y+=r_y(); int x0=MAX(x,b[0]),y0=MAX(y,b[1]),x1=MIN(x+w,b[2]),y1=MIN(y+h,b[3]); if(x0>=x1||y0>=y1) return; Z[nz++]=(struct zone){id,x0,y0,x1,y1,fl,own,own_u,s}; }
void hit(int id,int x,int y,int w,int h,int fl){ zone(id,x,y,w,h,id<0?H_STOP:fl,0); }      /* id -1: nothing below can be reached here */
int touching;
static struct{ int down,moved,mode,x0,y0,x,y,lx,ly,longd; struct zone z; float vx,vy; i64 t; u32 t0; struct scroll*s; float sy; struct zone fl; u32 ft; } tc;
enum{ M_NONE,M_DRAG,M_SCROLL,M_BACK,M_PAN,M_DEAD };
static int same(const struct zone*z,int id){ return z->id==id&&z->f==own&&z->u==own_u; }
int hot(int id){ if(mute) return 0; if(tc.down&&!tc.moved&&!(tc.z.flags&(H_QUIET|H_STOP))&&same(&tc.z,id)){ int d=(int)(ui_now-tc.t0); if(d<45&&tc.z.s){ ui_after(46-d); return 0; } return 1; } if(tc.ft&&same(&tc.fl,id)) return 1; return 0; }
static struct zone*find(int x,int y,int need){ for(int i=nz-1;i>=0;i--){ struct zone*z=Z+i; if(x<z->x0||x>=z->x1||y<z->y0||y>=z->y1) continue; if(z->flags&H_STOP) return need?0:z; if(need?!(z->flags&need):z->flags&H_SCROLL) continue; return z; } return 0; }
static int tell(struct zone*z,int t){ if(!z->f) return 0; struct ev e={t,z->id,tc.x,tc.y,tc.x-tc.x0,tc.y-tc.y0,tc.vx,tc.vy,0}; e.horiz=t>=EV_PAN0&&t<=EV_PAN1&&(z->flags&H_HPAN)&&tc.longd==3; ui_dirty(); return z->f(z->u,&e); }
/* ---- pages ---- */
static struct page*top_; static struct{ struct page*p; struct spring s; int closing,drag,mv; } tr; static float nf[4]; static int nicon=-1; static u32 last; static int lm;
struct page*nav_top(void){ return top_; } int nav_moving(void){ return tr.p!=0; }
static int page_ev(void*u,struct ev*e){ struct page*p=u; return p==top_&&p->c->event?p->c->event(p,e):0; }
static void draw_page(struct page*p,int live){ int m=mute; mute=m||!live; hit_owner(page_ev,p); p->c->draw(p); mute=m; }
static void free_page(struct page*p){ if(p->c->close) p->c->close(p); free(p); }
static void tr_end(void){ if(!tr.p) return; struct page*p=tr.p; mv_stop(-1); int c=tr.closing; memset(&tr,0,sizeof tr); if(c) free_page(p); ui_dirty(); }
void nav_from(int x,int y,int w,int h,int icon){ nf[0]=x; nf[1]=y; nf[2]=w; nf[3]=h; nicon=icon; }
/* the two pictures of a movement; what hangs over the old page (control centre, menu) goes into the picture of that page and is gone afterwards */
static struct page*pA,*pB; static void shot(struct page*p,int old){ int m=mute; struct page*t=top_; mute=1; ui_dt=0; top_=p; shell_veil=!old; if(p) draw_page(p,0); shell_draw(); shell_veil=0; top_=t; mute=m; }
static void shotA(void){ shot(pA,!tr.closing); } static void shotB(void){ shot(pB,tr.closing); }
static void film(void){ struct page*p=tr.p; static const signed char k[]={MV_PUSH,MV_ZOOM,MV_SHEET,-1,-1}; int m=p->c->flags&PF_GUIDE&&p->nav==NAV_FADE?MV_MELT:k[p->nav]; tr.mv=-1; if(!p->below||m<0||!shell_quiet()) return; pA=p->below; pB=p; if(mv_start(m,shotA,shotB,p->from)) tr.mv=1; shell_hide(); last=usnow()-12000; }
struct page*nav_open(const struct pclass*c,int a,int nav){ tr_end(); struct page*p=calloc(1,sizeof *p); if(!p) return 0; p->c=c; p->a=a; p->nav=nav; memcpy(p->from,nf,sizeof nf); p->icon=nicon; p->below=top_; top_=p; tc.mode=tc.down?M_DEAD:0; tc.moved=1; if(c->open) c->open(p); if(top_!=p){ return top_; }
    if(p->below&&nav!=NAV_NONE){ tr.p=p; tr.s=(struct spring){0,1,0}; } ui_dirty(); return p; }
static void leave(int drag){ struct page*p=top_; if(!p||!p->below) return; tr_end(); top_=p->below; tr.p=p; tr.closing=1; tr.drag=drag; tr.s=(struct spring){1,drag?1:0,0}; if(p->nav==NAV_NONE) tr_end(); ui_dirty(); }
void nav_back(void){ leave(0); }
/* straight to the lowest page: what lies between is closed unseen */
void nav_home(void){ struct page*p=top_; if(!p||!p->below) return; tr_end(); while(p->below->below){ struct page*q=p->below; p->below=q->below; p->nav=q->nav; memcpy(p->from,q->from,sizeof q->from); p->icon=q->icon; free_page(q); } leave(0); }
void nav_replace(const struct pclass*c,int a){ tr_end(); struct page*p=top_; if(!p){ nav_open(c,a,NAV_NONE); return; } struct page*n=nav_open(c,a,NAV_FADE); if(n&&n->below==p&&p->below){ n->below=p->below; memcpy(n->from,p->from,sizeof p->from); n->icon=p->icon; n->nav=p->nav; free_page(p); } tr_end(); }
struct page*nav_find(const struct pclass*c){ for(struct page*p=top_;p;p=p->below) if(p->c==c) return p; return 0; }
void nav_drop(struct page*p){ if(p==top_){ nav_back(); return; } if(tr.p) tr_end(); for(struct page*q=top_;q;q=q->below) if(q->below==p){ q->below=p->below; free_page(p); return; } }
static float mixf(float a,float b,float t){ return a+(b-a)*t; }
/* 1: it has arrived */
static int tr_step(void){ return !tr.drag&&(!spring(&tr.s,tr.p->nav==NAV_ZOOM?(tr.closing?18:16):tr.p->nav==NAV_SHEET?16.5f:18)||(tr.closing?tr.s.v<.003f:tr.s.v>.997f)); }
static void draw_nav(void){ if(!top_) return; if(tr.p&&tr_step()) tr_end();
    if(!tr.p){ draw_page(top_,1); return; }
    struct page*p=tr.p,*b=p->below; float t=CLAMP(tr.s.v,0,1); int pic=b&&b->c->flags&PF_FULL; (void)pic; mute++;
    switch(p->nav){
    case NAV_PUSH:{ int x=(int)(360*(1-t)+.5f); if(b&&x>0){ r_push(-(int)(100*t),0,255); draw_page(b,0); r_pop(); r_rect(0,0,360,480,A(0,dim_(90*t))); } if(x>0&&x<360) for(int i=0;i<4;i++) r_rect(x-8+2*i,0,2,480,A(0,8+10*i)); r_push(x,0,255); r_clip(0,0,360,480,0); draw_page(p,0); r_pop(); r_pop(); break; }
    case NAV_SHEET:{ int y=(int)(480*(1-t)+.5f); if(b&&y>0){ draw_page(b,0); r_rect(0,0,360,480,A(0,dim_(120*t))); } r_push(0,y,255); r_clip(0,0,360,520,y>0?24:0); draw_page(p,0); r_pop(); r_pop(); break; }
    default: if(b) draw_page(b,0); r_push(0,0,(int)(255*t)); draw_page(p,0); r_pop(); }
    mute--; }
/* ---- fingers ---- */
void ui_touch(int k,int x,int y,i64 t){ ui_now=msnow();
    if(k==0){ if(tr.p) tr_end(); if(dirty) { /* the picture under the finger must be the one that is known to hit() */ ui_frame(); } memset(&tc,0,sizeof tc); touching=tc.down=1; tc.x0=tc.x=tc.lx=x; tc.y0=tc.y=tc.ly=y; tc.t=t; tc.t0=ui_now; struct zone*z=find(x,y,0); if(z) tc.z=*z; else tc.z.id=-1,tc.z.flags=H_STOP; struct zone*s=find(x,y,H_SCROLL); if(s){ tc.s=s->s; tc.z.s=s->s; if(tc.s->v>40||tc.s->v<-40) tc.moved=2; tc.s->v=0; } if(tc.moved==2) tc.z.flags=H_STOP;
        if(tc.z.flags&H_DRAG){ tc.mode=M_DRAG; tc.moved=0; tell(&tc.z,EV_DOWN); tell(&tc.z,EV_DRAG); } else if(z) tell(&tc.z,EV_DOWN); ui_dirty(); return; }
    if(!tc.down) return;
    if(k==1){ int dt=(int)(t-tc.t); if(dt>3000){ float vx=(x-tc.lx)*1e6f/dt,vy=(y-tc.ly)*1e6f/dt; if(dt>90000) tc.vx=vx,tc.vy=vy; else { tc.vx=tc.vx*.4f+vx*.6f; tc.vy=tc.vy*.4f+vy*.6f; } tc.lx=x; tc.ly=y; tc.t=t; } int px=tc.x,py=tc.y; tc.x=x; tc.y=y; if(px==x&&py==y) return;
        if(tc.mode==M_DRAG){ tell(&tc.z,EV_DRAG); return; } if(tc.mode==M_DEAD) return;
        if(!tc.mode){ int dx=x-tc.x0,dy=y-tc.y0; if(dx*dx+dy*dy<100) return; tc.moved=1; int h=(dx<0?-dx:dx)>(dy<0?-dy:dy); struct zone*z=find(tc.x0,tc.y0,h?H_HPAN:H_VPAN),*s=h?0:find(tc.x0,tc.y0,H_SCROLL);
            if(s&&(!z||z<s)){ tc.mode=M_SCROLL; tc.s=s->s; tc.sy=s->s->y; tc.s->on=1; tc.s->v=0; } else if(z){ tc.mode=M_PAN; tc.z=*z; tc.longd=h?3:0; tc.x0=x; tc.y0=y; tell(&tc.z,EV_PAN0); }
            else if(!h&&dy>0&&top_&&top_->below&&(top_->c->flags&PF_SHEET)&&(!tc.z.f||(tc.z.f==page_ev&&tc.z.u==top_))){ tc.mode=M_BACK; tc.longd=4; top_->nav=NAV_SHEET; leave(1); }
            else if(h&&dx>0&&top_&&top_->below&&!(top_->c->flags&PF_ROOT)&&top_->nav!=NAV_ZOOM&&(!tc.z.f||(tc.z.f==page_ev&&tc.z.u==top_))){ tc.mode=M_BACK; if(top_->nav!=NAV_PUSH) top_->nav=NAV_PUSH; leave(1); } else tc.mode=M_DEAD; tc.x0=x; tc.y0=y; ui_dirty(); return; }
        if(tc.mode==M_SCROLL){ float m=tc.s->max,v=tc.sy; if(v<0) v*=3; else if(v>m) v=m+(v-m)*3; v-=y-tc.y0; if(v<0) v/=3; else if(v>m) v=m+(v-m)/3; tc.s->y=v; ui_dirty(); }
        else if(tc.mode==M_BACK){ tr.s.v=tr.s.to=1-CLAMP(tc.longd==4?(y-tc.y0)/480.f:(x-tc.x0)/360.f,0,1); ui_dirty(); } else if(tc.mode==M_PAN) tell(&tc.z,EV_PAN); return; }
    /* released */
    if(t-tc.t>80000) tc.vx=tc.vy=0; touching=tc.down=0; int m=tc.mode; tc.mode=0; ui_dirty();
    if(m==M_SCROLL){ tc.s->on=0; tc.s->v=CLAMP(-tc.vy,-4200,4200); } else if(m==M_PAN) tell(&tc.z,EV_PAN1); else if(m==M_DRAG) tell(&tc.z,EV_UP);
    else if(m==M_BACK){ tr.drag=0; int V=tc.longd==4; float q=V?tc.vy:tc.vx; int go=(tr.s.v<(V?.7f:.5f)&&q>-300)||q>400; tr.s.to=go?0:1; tr.s.vel=-q/(V?480:360); if(!go&&tr.p){ struct page*p=tr.p; tr.closing=0; top_=p; } }
    else if(!m&&!tc.moved&&!tc.longd){ struct zone z=tc.z; if(!(z.flags&H_STOP)&&x>=z.x0-14&&x<z.x1+14&&y>=z.y0-14&&y<z.y1+14){ tc.fl=z; tc.ft=ui_now|1; ui_after(110); tell(&z,EV_TAP); } else if(z.flags&H_STOP) tell(&z,EV_TAP); } }
/* the screen goes off: whatever the finger was doing is over, and nothing half done is there when it comes on again */
void ui_off(void){ if(tr.p) tr_end(); mv_stop(-1); lm=0; memset(&tc,0,sizeof tc); touching=0; shell_off(); }
/* ---- scrolling ---- */
void scroll_begin(struct scroll*s,int y0,int y1){ s->y0=y0; s->y1=y1; if(!s->on&&!mute){ float m=s->max,b=s->y<0?s->y:s->y>m?s->y-m:0; if(b!=0){ float h=ui_dt*20; b/=1+h+h*h/2; s->v=0; if(b<.6f&&b>-.6f) b=0; s->y=(s->y<0?0:m)+b; ui_dirty(); } else if(s->v!=0){ s->y+=s->v*ui_dt; s->v*=1-MIN(ui_dt*2.95f,.5f); if(s->v<30&&s->v>-30) s->v=0; if(s->y<-30||s->y>m+30) s->v=0; ui_dirty(); } }
    zone(0,0,y0,360,y1-y0,H_SCROLL,s); r_clip(0,y0,360,y1-y0,0); int y=(int)(s->y+(s->y<0?-.5f:.5f)); r_push(0,y0-y,255); }
/* the bar of a long list can be pulled */
static int bar_ev(void*u,struct ev*e){ struct scroll*s=u; static float y; if(e->t==EV_DOWN) y=s->y; else if(e->t==EV_DRAG){ int H=s->y1-s->y0,k=MAX(H*H/(s->max+H),46); s->y=CLAMP(y+e->dy*(float)s->max/(H-k),0,s->max); s->v=0; } return 1; }
void scroll_end(struct scroll*s,int h){ r_pop(); int H=s->y1-s->y0; int m=MAX(h-H,0); if(m!=s->max){ s->max=m; if(!s->on&&s->y>m){ s->y=m; ui_dirty(); } } if(m>0){ int k=MAX(H*H/(m+H),24); float y=CLAMP(s->y,0,m); int moving=s->on||s->v!=0; static struct spring a; if(!mute){ a.to=moving?1:.45f; spring(&a,9); } int big=m>3000; if(big) k=MAX(k,46); int g=big&&tc.down&&tc.mode==M_DRAG&&tc.z.f==bar_ev; r_rrect(big?353:355,s->y0+2+(int)((H-4-k)*y/m),big?5:3,k,big?2:1,ALLC,g?th->accent:A(th->dim,(int)(200*a.v))); if(big){ r_pop(); evfn*f=own; void*u=own_u; hit_owner(bar_ev,s); zone(1,338,s->y0+(int)((H-k)*y/m)-10,22,k+20,H_DRAG,0); hit_owner(f,u); return; } } r_pop(); }
int scroll_to(struct scroll*s,float y){ if(y>s->max) y=s->max; if(y<0) y=0; float d=y-s->y; if(d<.6f&&d>-.6f){ s->y=y; return 0; } float h=ui_dt*9; s->y=y-d/(1+h+h*h/2); s->v=0; ui_dirty(); return 1; }
int scroll_sees(int y,int h){ int b[4]; r_bounds(b); y+=r_y(); return y<b[3]&&y+h>b[1]; }
/* ---- controls ---- */
void ui_press(int id,int x,int y,int w,int h,int r){ if(hot(id)) r_rrect(x,y,w,h,r,ALLC,th->press); }
static void round_(int kind){ r_rrect(14,40,54,54,27,ALLC,th->head); if(hot(ID_HEAD)) r_rrect(18,44,46,46,23,ALLC,th->btn2); r_icon(kind==HD_HOME?IC_HOME:kind==HD_BACK?IC_BACK:IC_CLOSE,kind==HD_BACK?27:28,54,26,th->text); hit(ID_HEAD,0,30,76,76,0); }
void head(int kind,const char*t,const char*sub){ round_(kind); r_rrect(76,40,270,54,27,ALLC,th->head); if(sub){ r_btext(100,64,18,th->text,t,226); r_text(100,83,13,th->dim,sub,226); } else r_cbtext(88,246,74,20,th->text,t); }
void head_act(int id,int ic){ if(hot(id)) r_rrect(296,44,46,46,23,ALLC,th->btn2); r_icon(ic,307,55,24,th->text); hit(id,286,34,74,68,0); }
int head_bar(int kind,int n,const char*const*s,int on,int menu){ round_(kind); r_rrect(76,40,270,54,27,ALLC,th->head); int w=262/n; static struct spring sp; static int was=-1; int anim=on>=0&&!menu; if(anim){ if(was<0||mute) sp.v=sp.to=on; sp.to=on; was=on; if(!mute) spring(&sp,20); r_rrect(80+(int)(sp.v*w+.5f),44,w,46,23,ALLC,th->btn2); }
    for(int i=0;i<n;i++){ int x=80+i*w,z=fs(),id=ID_HEAD+1+i; if(hot(id)||(menu&&on==i)) r_rrect(x,44,w,46,23,ALLC,th->btn2); int m=w-(menu?26:12); while(z>12&&btw(s[i],z)>m) z--; int t=MIN(btw(s[i],z),m); int X=x+(w-t-(menu?14:0))/2; r_btext(X,67+z*3/8,z,i==on||menu?th->text:th->dim,s[i],m+2); if(menu) r_icon(IC_DOWN,X+t+2,60,15,th->dim); hit(id,x,34,w,68,0); } return w; }
struct list ls;
void list_begin(struct page*p,int y1){ scroll_begin(&p->s,TOP,y1); memset(&ls,0,sizeof ls); ls.card=-1; }
void list_end(struct page*p){ list_card_end(); scroll_end(&p->s,ls.y+14); }
void list_card(void){ list_card_end(); ls.y0=ls.y; ls.n=0; ls.card=r_later(12,ls.y,336,18,th->card); ls.first=1; }
void list_card_end(void){ if(ls.first==1){ r_height(ls.card,ls.y-ls.y0); ls.first=0; ls.card=-1; ls.y+=12; } }
void list_gap(int h){ list_card_end(); ls.y+=h; }
void list_head(const char*s){ list_card_end(); r_text(28,ls.y+20,15,th->dim,s,300); ls.y+=30; }
int row_box(int id,int h,int fl){ if(ls.first!=1) list_card(); int y=ls.y; ls.y+=h; int k=ls.n++; if(!scroll_sees(y,h)) return -1; if(k&&!(fl&R_PLAIN)) r_rect(28,y,304,1,th->line); if(id){ ui_press(id,15,y+3,330,h-6,15); hit(id,12,y,336,h,H_LONG); } return y; }
void ui_tile(int ic,int x,int y,int sz,u32 t){ r_grad(x,y,sz,sz,sz*9/32,ALLC,0xff000000|((t&0xff00ff)+(((0xff00ff-(t&0xff00ff))>>4)&0xf000f)*3)|((t&0xff00)+(((0xff00-(t&0xff00))>>4)&0xf00)*3),0xff000000|t); int g=sz*3/4; r_icon(ic,x+(sz-g)/2,y+(sz-g)/2,g,WHITE); }
int row(int id,int ic,u32 tint,const char*t,const char*sub,const char*val,int fl){ int h=sub?64:54,F=fs(),y=row_box(fl&R_OFF?0:id,h,fl); if(y<0) return -1; int x=28,m=y+h/2,x1=332; u32 ct=fl&R_OFF?th->faint:fl&R_RED?th->danger:th->text; if(ic>=0){ if(tint) ui_tile(ic,24,m-16,32,tint); else r_icon(ic,27,m-13,26,th->dim); x=68; }
    if(fl&R_CHEV){ r_icon(IC_CHEV,x1-15,m-10,20,th->faint); x1-=20; } if(fl&R_SW){ ui_switch(x1-48,m-14,fl&R_ON?1:0,id); x1-=58; } if(fl&R_CHECK){ if(fl&R_ON) r_icon(IC_CHECK,x1-22,m-11,22,th->accent); x1-=30; }
    int tw_=tw(t,F); if(val&&*val){ int v=MIN(tw(val,16),MAX(x1-x-tw_-14,90)); r_rtext(x1,m+6,16,th->dim,val,v); x1-=v+12; } r_text(x,sub?m-3:m+F*3/8,F,ct,t,x1-x); if(sub) r_text(x,m+19,14,th->dim,sub,x1-x); return y; }
int row_slider(int id,int ic,float v,const char*val){ int y=row_box(0,58,0); if(y<0) return -1; r_icon(ic,27,y+16,26,th->dim); int x1=332; if(val){ r_rtext(332,y+35,16,th->dim,val,50); x1=286; } ui_slider(id,66,y+29,x1-66,v,8); return y; }
void ui_slider(int id,int x,int y,int w,float v,int t){ v=CLAMP(v,0,1); int on=hot(id)||(tc.down&&tc.mode==M_DRAG&&same(&tc.z,id)&&!mute),h=on?t+4:t,k=(int)(v*w+.5f); r_rrect(x,y-h/2,w,h,h/2,ALLC,th->btn2); if(k>0){ r_rrect(x,y-h/2,MAX(k,h),h,h/2,ALLC,th->accent); } int r=on?12:10,cx=CLAMP(x+k,x+r,x+w-r); r_rrect(cx-r-1,y-r,2*r+2,2*r+2,r+1,ALLC,0x30000000); r_rrect(cx-r,y-r,2*r,2*r,r,ALLC,WHITE); hit(id,x-14,y-24,w+28,48,H_DRAG); }
float slide_v(const struct ev*e,int x,int w){ return CLAMP((e->x-x)/(float)w,0,1); }
void ui_switch(int x,int y,int on,int key){ static struct{ u32 k,t; struct spring s; } S[24]; u32 k=(u32)key*31+(u32)(size_t)own_u; int b=0; for(int i=0;i<24;i++){ if(S[i].k==k){ b=i; goto got; } if(S[i].t<S[b].t) b=i; } S[b].k=k; S[b].s=(struct spring){on,on,0}; got: S[b].t=ui_now; S[b].s.to=on; if(!mute) spring(&S[b].s,22); float v=CLAMP(S[b].s.v,0,1); r_rrect(x,y,48,28,14,ALLC,th->btn2); if(v>0) r_rrect(x,y,48,28,14,ALLC,A(th->accent,(int)(255*v))); int X=x+3+(int)(20*v+.5f); r_rrect(X,y+3,22,22,11,ALLC,WHITE); }
void ui_check(int x,int y,int on){ r_rrect(x,y,22,22,11,ALLC,on?th->accent:th->btn2); if(on) r_icon(IC_CHECK,x+3,y+3,16,WHITE); }
void ui_button(int id,int x,int y,int w,int h,const char*s,int k){ r_rrect(x,y,w,h,h/2,ALLC,k==1?th->accent:th->btn); if(hot(id)) r_rrect(x,y,w,h,h/2,ALLC,k==1?0x28ffffff:th->press); int z=17; while(z>12&&tw(s,z)>w-16) z--; r_ctext(x+6,w-12,y+h/2+z*3/8,z,k==1?WHITE:k==2?th->danger:th->text,s); hit(id,x-3,y-5,w+6,h+10,0); }
void ui_bar(int n,const int*id,const char*const*s,const u8*on){ r_rrect(10,410,340,60,22,ALLC,th->bar); int w=340/n; for(int i=0;i<n;i++){ int x=10+i*w; if(on[i]){ if(hot(id[i])) r_rrect(x+5,415,w-10,50,17,ALLC,th->press); hit(id[i],x,404,w,76,0); } if(i) r_rect(x,430,1,20,th->line); r_ctext(x+4,w-8,446,n>4?15:16,on[i]?s[i][0]&&id[i]<0?th->danger:th->text:th->faint,s[i]); } }
void ui_spin(int x,int y,int r,u32 c){ float a=(msnow()%900)/900.f; r_ring(x,y,r,r/5.f+1,a,a+.7f,c); if(!mute) ui_dirty(); }
void ui_empty(const char*s){ r_ctext(20,320,250,18,th->dim,s); }
/* ---- the frame ---- */
void ui_init(void){ r_setup(); ui_lang(); ui_look(); }
static void base(void){ draw_nav(); shell_draw(); }
/* a frame that looks like the one before does not wait for the panel: then the clock sets the pace */
static int calm;
/* pages and the lock screen move as pictures (movie.c). Gives what ui_frame() gives, -1: nothing of that kind now, the display list is wanted */
 static void shotL(void){ shell_lockas=1; shot(top_,1); shell_lockas=0; } static void shotU(void){ shell_lockas=2; shot(top_,1); shell_lockas=0; }
static int movie(void){ float q=shell_lockq(); if(q>0){ if(tr.p) tr_end(); if(!lm){ lm=shell_lockfree()&&mv_start(MV_FADE,shotL,shotU,0)?1:2; last=usnow()-12000; } if(lm==1&&!shell_lockfree()){ mv_stop(-1); lm=2; } if(lm==2) return -1; shell_lockzone(); return mv_frame(q); }
    if(lm){ if(lm==1) mv_stop(q<0); lm=0; dirty=1; }
    if(!tr.p) return -1; if(!tr.mv) film(); if(tr.mv!=1) return -1; if(!shell_quiet()){ if(!tr.drag) tr_end(); else { mv_stop(-1); tr.mv=-1; } return -1; } if(tr_step()){ mv_stop(!tr.closing); tr_end(); return -1; } return mv_frame(tr.s.v); }
int ui_frame(void){ if(timed&&(int)(msnow()-timer)>=0){ timed=0; dirty=1; } if(tc.ft&&msnow()-tc.ft>100){ tc.ft=0; dirty=1; }
    if(tc.down&&!tc.moved&&!tc.mode&&!tc.longd&&(tc.z.flags&H_LONG)){ int d=(int)(msnow()-tc.t0); if(d>=480){ tc.longd=1; if(tell(&tc.z,EV_LONG)==2){ tc.mode=M_DRAG; tell(&tc.z,EV_DRAG); } } else ui_after(481-d); }
    if(!dirty) return 0; u32 n=usnow(); float d=(n-last)/1e6f; last=n; ui_dt=d<0||d>.05f?.016f:d; ui_now=msnow(); dirty=0; for(struct page*p=top_,*q;p;p=q){ q=p->below; if(p->c->tick) p->c->tick(p); } shell_tick(); if(!s_screen()){ if(tr.p) tr_end(); mv_stop(-1); lm=0; calm=1; return 0; } if(mv_on()&&ui_dt>.021f) ui_dt=.021f;
    nz=0; own=0; own_u=0; int m=movie(); if(m>=0){ calm=!m; return m; } r_begin(); base(); int k=r_end(); calm=!k; return k; }
int ui_wait(void){ if(dirty){ if(!calm||tc.down) return 0; int d=15-(int)((usnow()-last)/1000); return d<0?0:d>15?15:d; } if(!timed) return -1; int d=(int)(timer-msnow()); return d<0?0:d; }
int ui_idle(void){ return !touching&&!tr.p&&!dirty; }
