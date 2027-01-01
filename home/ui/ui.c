/* The interface kit: see ui.h */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "ime.h"
#include "cadence.h"
static struct cadence clock60;
#include "apps.h"
#include "back.h"
/* ---- looks ---- */
const struct theme th_dark={
 .bg=0xff000000,.card=0xff000000,.head=0xff000000,.press=0x30ebd399,
 .line=0xff555555,.text=WHITE,.dim=0xffaaaaaa,.faint=0xff888888,
 .accent=0xffebd399,.btn=0xff181818,.btn2=0xff303030,.field=0xff000000,
 .bar=0xff000000,.danger=0xffff8877,.ok=0xffebd399,.scrim=0xbb000000,.veil=0xff111111
};
const struct theme th_light={ .bg=0xfff2f3f6,.card=0xffffffff,.head=0xffffffff,.press=0x12000000,.line=0x12000000,.text=0xff15181c,.dim=0xff6f767e,.faint=0xffa9afb7,.accent=0xff2f7df0,.btn=0xffe8ebef,.btn2=0xffdde2e8,.field=0xffeef0f3,.bar=0xffffffff,.danger=0xffd83a3a,.ok=0xff1f9d68,.scrim=0x66000000,.veil=0xffffffff,.light=1 };
const struct theme*th=&th_dark; int zh=1;
const char*T(const char*z,const char*e){ return zh?z:e; }
static int fsz=18; int fs(void){ return fsz; }
void ui_lang(void){ zh=gset(5)==0; }
void ui_look(void){ int f=gset(71); fsz=f==2?22:f==1?20:18; th=&th_dark; ui_dirty(); }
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
static struct{ int down,moved,mode,x0,y0,x,y,lx,ly,longd; struct zone z; float vx,vy; i64 t; u32 t0; struct scroll*s; struct zone fl; u32 ft; } tc;
enum{ M_NONE,M_DRAG,M_SCROLL,M_PAN,M_DEAD };
static int same(const struct zone*z,int id){ return z->id==id&&z->f==own&&z->u==own_u; }
int hot(int id){ if(mute) return 0; if(tc.down&&!tc.moved&&!(tc.z.flags&(H_QUIET|H_STOP))&&same(&tc.z,id)){ int d=(int)(ui_now-tc.t0); if(d<45&&tc.z.s){ ui_after(46-d); return 0; } return 1; } if(tc.ft&&same(&tc.fl,id)) return 1; return 0; }
static struct zone*find(int x,int y,int need){ for(int i=nz-1;i>=0;i--){ struct zone*z=Z+i; if(!need&&(z->flags&H_PANONLY)) continue; if(x<z->x0||x>=z->x1||y<z->y0||y>=z->y1) continue; if(z->flags&H_STOP) return need?0:z; if(need?!(z->flags&need):z->flags&H_SCROLL) continue; return z; } return 0; }
static int tell(struct zone*z,int t){ if(!z->f) return 0; struct ev e={t,z->id,tc.x,tc.y,tc.x-tc.x0,tc.y-tc.y0,tc.vx,tc.vy,0}; e.horiz=t>=EV_PAN0&&t<=EV_PAN1&&(z->flags&H_HPAN)&&tc.longd==3; ui_dirty(); return z->f(z->u,&e); }
/* ---- pages ---- */
/* One live stack, rooted at the library. Only the destination is rendered. */
static struct page *top_;
static u32 last, entered;
struct page *nav_top(void){ return top_; }
int nav_moving(void){ return entered && msnow()-entered<100; }
static int page_ev(void*u,struct ev*e){
 struct page*p=u;
 return p==top_&&p->c->event?p->c->event(p,e):0;
}
static void free_page(struct page*p){ if(p->c->close) p->c->close(p); free(p); }
static void changed(void){
 tc.mode=tc.down?M_DEAD:0;
 tc.moved=1;
 tc.ft=0;
 entered=msnow();
 ui_dirty();
}
struct page*nav_open(const struct pclass*c,int a,int nav){
 struct page*p=calloc(1,sizeof *p);
 if(!p) return 0;
 p->c=c; p->a=a; p->nav=nav; p->below=top_; top_=p;
 changed();
 if(nav==NAV_NONE) entered=0;
 if(c->open) c->open(p);
 return top_;
}
void nav_back(void){
 struct page*p=top_;
 if(!p||!p->below) return;
 top_=p->below;
 changed();
 free_page(p);
}
void nav_home(void){ while(top_&&top_->below) nav_back(); }
struct page*nav_has(const struct pclass*c){
 for(struct page*p=top_;p;p=p->below) if(p->c==c) return p;
 return 0;
}
struct page*nav_find(const struct pclass*c){ return nav_has(c); }
void nav_drop(struct page*p){
 if(!p) return;
 if(p==top_){ nav_back(); return; }
 for(struct page*q=top_;q;q=q->below) if(q->below==p&&p->below){
   q->below=p->below; free_page(p); ui_dirty(); return;
 }
}
void nav_replace(const struct pclass*c,int a){
 struct page*p=top_;
 if(nav_open(c,a,NAV_FADE)) nav_drop(p);
}
static void draw_nav(void){
 struct page*p=top_;
 if(!p) return;
 hit_owner(page_ev,p);
 p->c->draw(p);
 if(entered){
   u32 dt=msnow()-entered;
   if(dt<100){ r_rect(0,25,360,NAV_Y-25,A(0,100-dt)); ui_dirty(); }
   else entered=0;
 }
}
void ui_touch(int k,int x,int y,i64 t){ ui_now=msnow();
    if(k==0){  if(dirty) { /* the picture under the finger must be the one that is known to hit() */ ui_frame(); } memset(&tc,0,sizeof tc); touching=tc.down=1; tc.x0=tc.x=tc.lx=x; tc.y0=tc.y=tc.ly=y; tc.t=t; tc.t0=ui_now; struct zone*z=find(x,y,0); if(z) tc.z=*z; else tc.z.id=-1,tc.z.flags=H_STOP; struct zone*s=find(x,y,H_SCROLL); if(s){ tc.s=s->s; tc.z.s=s->s; if(tc.s->v>40||tc.s->v<-40) tc.moved=2; tc.s->v=0; } if(tc.moved==2) tc.z.flags=H_STOP;
        if(tc.z.flags&H_DRAG){ tc.mode=M_DRAG; tc.moved=0; tell(&tc.z,EV_DOWN); tell(&tc.z,EV_DRAG); } else if(z) tell(&tc.z,EV_DOWN); ui_dirty(); return; }
    if(!tc.down) return;
    if(k==1){ int dt=(int)(t-tc.t); if(dt>3000){ float vx=(x-tc.lx)*1e6f/dt,vy=(y-tc.ly)*1e6f/dt; if(dt>90000) tc.vx=vx,tc.vy=vy; else { tc.vx=tc.vx*.4f+vx*.6f; tc.vy=tc.vy*.4f+vy*.6f; } tc.lx=x; tc.ly=y; tc.t=t; } int px=tc.x,py=tc.y; tc.x=x; tc.y=y; if(px==x&&py==y) return;
        if(tc.mode==M_DRAG){ tell(&tc.z,EV_DRAG); return; } if(tc.mode==M_DEAD) return;
        if(!tc.mode){ int dx=x-tc.x0,dy=y-tc.y0; if(dx*dx+dy*dy<100) return; tc.moved=1; int h=(dx<0?-dx:dx)>(dy<0?-dy:dy); struct zone*z=find(tc.x0,tc.y0,h?H_HPAN:H_VPAN),*s=h?0:find(tc.x0,tc.y0,H_SCROLL);
            if(s&&(!z||z<s)){ tc.mode=M_SCROLL; tc.s=s->s; tc.s->on=1; tc.s->v=0; } else if(z){ tc.mode=M_PAN; tc.z=*z; tc.longd=h?3:0; tc.x0=x; tc.y0=y; tell(&tc.z,EV_PAN0); }
            else tc.mode=M_DEAD; tc.x0=x; tc.y0=y; ui_dirty(); return; }
        if(tc.mode==M_SCROLL){
            struct scroll*s=tc.s;
            float next=CLAMP(s->y+py-y,0,s->max);
            if(next!=s->y){ s->y=next; ui_dirty(); }
        }
        else if(tc.mode==M_PAN) tell(&tc.z,EV_PAN); return; }
    /* released */
    if(t-tc.t>80000) tc.vx=tc.vy=0; touching=tc.down=0; int m=tc.mode; tc.mode=0; ui_dirty();
    if(m==M_SCROLL){ tc.s->on=0; tc.s->v=CLAMP(-tc.vy,-4200,4200); } else if(m==M_PAN) tell(&tc.z,EV_PAN1); else if(m==M_DRAG) tell(&tc.z,EV_UP);
    else if(!m&&!tc.moved&&!tc.longd){ struct zone z=tc.z; if(!(z.flags&H_STOP)&&x>=z.x0-14&&x<z.x1+14&&y>=z.y0-14&&y<z.y1+14){ tc.fl=z; tc.ft=ui_now|1; ui_after(110); tell(&z,EV_TAP); } else if(z.flags&H_STOP) tell(&z,EV_TAP); } }
/* the screen goes off: whatever the finger was doing is over, and nothing half done is there when it comes on again */
void ui_off(void){ clock60.active=0; entered=0; memset(&tc,0,sizeof tc); touching=0; shell_off(); }
/* ---- scrolling ---- */
static void scroll_step(struct scroll*s,float dt){
    float y=s->y+s->v*dt;
    s->y=CLAMP(y,0,s->max);
    s->v*=1-MIN(dt*2.95f,.5f);
    if(y<=0||y>=s->max||(s->v<30&&s->v>-30)) s->v=0;
}
void scroll_begin(struct scroll*s,int y0,int y1){
    s->y0=y0; s->y1=y1;
    if(!s->on&&!mute&&s->v!=0){
        scroll_step(s,ui_dt);
        if(s->v!=0) ui_dirty();
    }
    zone(0,0,y0,360,y1-y0,H_SCROLL,s); r_clip(0,y0,360,y1-y0,0); int y=(int)(s->y+(s->y<0?-.5f:.5f)); r_push(0,y0-y,255); }
/* the bar of a long list can be pulled */
static int bar_ev(void*u,struct ev*e){ struct scroll*s=u; static float y; if(e->t==EV_DOWN) y=s->y; else if(e->t==EV_DRAG){ int H=s->y1-s->y0,k=MAX(H*H/(s->max+H),46); s->y=CLAMP(y+e->dy*(float)s->max/(H-k),0,s->max); s->v=0; } return 1; }
void scroll_end(struct scroll*s,int h){ r_pop(); int H=s->y1-s->y0; int m=MAX(h-H,0); if(m!=s->max){ s->max=m; if(s->y>m){ s->y=m; s->v=0; ui_dirty(); } } if(m>0){ int k=MAX(H*H/(m+H),24); float y=CLAMP(s->y,0,m); int moving=s->on||s->v!=0; static struct spring a; if(!mute){ a.to=moving?1:.45f; spring(&a,9); } int big=m>3000; if(big) k=MAX(k,46); int g=big&&tc.down&&tc.mode==M_DRAG&&tc.z.f==bar_ev; r_rrect(big?353:355,s->y0+2+(int)((H-4-k)*y/m),big?5:3,k,big?2:1,ALLC,g?th->accent:A(th->dim,(int)(200*a.v))); if(big){ r_pop(); evfn*f=own; void*u=own_u; hit_owner(bar_ev,s); zone(1,338,s->y0+(int)((H-k)*y/m)-10,22,k+20,H_DRAG,0); hit_owner(f,u); return; } } r_pop(); }
int scroll_to(struct scroll*s,float y){ if(y>s->max) y=s->max; if(y<0) y=0; float d=y-s->y; if(d<.6f&&d>-.6f){ s->y=y; return 0; } float h=ui_dt*9; s->y=y-d/(1+h+h*h/2); s->v=0; ui_dirty(); return 1; }
int scroll_sees(int y,int h){ int b[4]; r_bounds(b); y+=r_y(); return y<b[3]&&y+h>b[1]; }
/* ---- controls ---- */
void ui_press(int id,int x,int y,int w,int h,int r){ if(hot(id)) r_rrect(x,y,w,h,r,ALLC,th->press); }
void head(int x,const char*t,const char*sub){
    r_btext(x,sub?HEAD_MID:HEAD_MID+7,sub?18:20,th->text,t,264);
    if(sub) r_text(x,HEAD_MID+18,13,th->dim,sub,264);
}
void head_act(int id,int ic){ if(hot(id)) r_rrect(296,HEAD_MID-23,46,46,23,ALLC,th->btn2); r_icon(ic,307,HEAD_MID-12,24,th->text); hit(id,286,STATUS_H,74,ROW_H,0); }
int head_bar(int n,const char*const*s,int on,int menu){

    int w=336/n;
    for(int i=0;i<n;i++){
        int x=12+i*w,z=fs(),id=ID_HEAD+1+i;
        int m=w-(menu?26:12);
        while(z>12&&btw(s[i],z)>m) z--;
        int t=MIN(btw(s[i],z),m),X=x+(w-t-(menu?14:0))/2;
        u32 color=hot(id)||i==on?th->accent:th->text;
        r_btext(X,HEAD_MID+z*3/8,z,color,s[i],m+2);
        if(menu) r_icon(IC_DOWN,X+t+2,HEAD_MID-7,15,color);
        hit(id,x,STATUS_H,w,ROW_H,0);
    }
    return w;
}
struct list ls;
void list_begin(struct page*p,int y1){ scroll_begin(&p->s,TOP,y1); memset(&ls,0,sizeof ls); ls.card=-1; }
void list_end(struct page*p){ list_card_end(); scroll_end(&p->s,ls.y+24); }
void list_card(void){ list_card_end(); ls.y0=ls.y; ls.n=0; ls.card=-1; ls.first=1; }
void list_card_end(void){ if(ls.first==1){ r_height(ls.card,ls.y-ls.y0); ls.first=0; ls.card=-1; if(!ls.dividers) ls.y+=12; } }
void list_gap(int h){ list_card_end(); ls.y+=h; }
void list_head(const char*s){ list_card_end(); r_text(28,ls.y+20,15,th->dim,s,300); ls.y+=30; }
int row_box(int id,int h,int fl){ if(ls.first!=1) list_card(); int y=ls.y; ls.y+=h; int k=ls.n++; if(!scroll_sees(y,h)) return -1;
    if(ls.dividers&&k) r_rect(SETTING_X,y,360-2*SETTING_X,1,th->line);
    if(id){ ui_press(id,15,y+3,330,h-6,15); hit(id,12,y,336,h,H_LONG); } return y; }
void ui_tile(int ic,int x,int y,int sz,u32 t){ r_icon(ic,x+3,y+3,sz-6,th->text); }
int row(int id,const char*t,const char*sub,const char*val,int fl){ int h=sub?64:ROW_H,F=fs(),y=row_box(fl&R_OFF?0:id,h,fl); if(y<0) return -1; int x=28,m=y+h/2,x1=332; u32 ct=fl&R_OFF?th->faint:fl&R_RED?th->danger:th->text; if((fl&R_CHECK)&&(fl&R_ON)) ct=th->accent;
    if(fl&R_SW){ ui_switch(x1-48,m-14,fl&R_ON?1:0,id); x1-=58; }
    int tw_=tw(t,F); if(val&&*val){ int v=MIN(tw(val,16),MAX(x1-x-tw_-14,90)); r_rtext(x1,m+6,16,fl&R_ON?th->accent:th->dim,val,v); x1-=v+12; } r_text(x,sub?m-3:m+F*3/8,F,ct,t,x1-x); if(sub) r_text(x,m+19,14,th->dim,sub,x1-x); return y; }
int row_slider(int id,const char*label,float v,const char*val){
    int y=row_box(0,ROW_H,0);
    if(y<0) return -1;
    int z=fs();
    while(z>12&&tw(label,z)>SLIDER_X-SETTING_X-8) z--;
    r_text(SETTING_X,y+27+z*3/8,z,th->text,label,SLIDER_X-SETTING_X-8);
    r_rtext(332,y+33,16,th->dim,val,44);
    ui_slider(id,SLIDER_X,y+27,SLIDER_W,v,8);
    return y;
}
void ui_slider(int id,int x,int y,int w,float v,int t){ v=CLAMP(v,0,1); int on=hot(id)||(tc.down&&tc.mode==M_DRAG&&same(&tc.z,id)&&!mute),h=on?t+4:t,k=(int)(v*w+.5f); r_rrect(x,y-h/2,w,h,h/2,ALLC,th->btn2); if(k>0){ r_rrect(x,y-h/2,MAX(k,h),h,h/2,ALLC,th->accent); } int r=on?12:10,cx=CLAMP(x+k,x+r,x+w-r); r_rrect(cx-r-1,y-r,2*r+2,2*r+2,r+1,ALLC,0x30000000); r_rrect(cx-r,y-r,2*r,2*r,r,ALLC,WHITE); hit(id,x-14,y-24,w+28,48,H_DRAG); }
float slide_v(const struct ev*e,int x,int w){ return CLAMP((e->x-x)/(float)w,0,1); }
void ui_switch(int x,int y,int on,int key){ r_rtext(x+48,y+20,16,on?th->accent:th->dim,on?T("开启","On"):T("关闭","Off"),48); }
void ui_check(int x,int y,int on){ r_rrect(x,y,22,22,11,ALLC,on?th->accent:th->btn2); if(on) r_icon(IC_CHECK,x+3,y+3,16,WHITE); }
void ui_button(int id,int x,int y,int w,int h,const char*s,int k){ r_rrect(x,y,w,h,h/2,ALLC,k==1?th->accent:th->btn); if(hot(id)) r_rrect(x,y,w,h,h/2,ALLC,k==1?0x28ffffff:th->press); int z=17; while(z>12&&tw(s,z)>w-16) z--; r_ctext(x+6,w-12,y+h/2+z*3/8,z,k==1?th->bg:k==2?th->danger:th->text,s); hit(id,x-3,y-5,w+6,h+10,0); }
void ui_bar(int n,const int*id,const char*const*s,const u8*on){ r_push(0,-52,255); r_rrect(10,410,340,60,22,ALLC,th->bar); int w=340/n; for(int i=0;i<n;i++){ int x=10+i*w; if(on[i]){ if(hot(id[i])) r_rrect(x+5,415,w-10,50,17,ALLC,th->press); hit(id[i],x,404,w,76,0); } if(i) r_rect(x,430,1,20,th->line); r_ctext(x+4,w-8,446,n>4?15:16,on[i]?s[i][0]&&id[i]<0?th->danger:th->text:th->faint,s[i]); }  r_pop(); }
void ui_spin(int x,int y,int r,u32 c){ float a=(msnow()%900)/900.f; r_ring(x,y,r,r/5.f+1,a,a+.7f,c); if(!mute) ui_dirty(); }
void ui_empty(const char*s){ r_ctext(20,320,250,18,th->dim,s); }
/* ---- the frame ---- */
void ui_init(void){ r_setup(); ui_lang(); ui_look(); }
static void base(void){ draw_nav(); shell_draw(); }
int ui_frame(void){ if(timed&&(int)(msnow()-timer)>=0){ timed=0; dirty=1; } if(tc.ft&&(int)(msnow()-tc.ft)>100){ tc.ft=0; dirty=1; }
    if(tc.down&&!tc.moved&&!tc.mode&&!tc.longd&&(tc.z.flags&H_LONG)){ int d=(int)(msnow()-tc.t0); if(d>=480){ tc.longd=1; if(tell(&tc.z,EV_LONG)==2){ tc.mode=M_DRAG; tell(&tc.z,EV_DRAG); } } else ui_after(481-d); }
    if(!dirty) return 0; u32 n=usnow(); frame_start(&clock60,n); scr_frame_start(n,BT.st==3); float d=(n-last)/1e6f; last=n; ui_dt=d<0||d>.05f?1.f/60:d; ui_now=msnow(); dirty=0; for(struct page*p=top_,*q;p;p=q){ q=p->below; if(p->c->tick) p->c->tick(p); } shell_tick(); if(!s_screen()){ clock60.active=0; return 0; }
    nz=0; own=0; own_u=0;
    int m=-1;
    if(m<0){ r_begin(); base(); m=r_end(); }
    if(!dirty && !tc.down) clock60.active=0;
    else if(m>0) clock60.due=scr_deadline(clock60.due);
    return m;
}
/* Process input immediately, but coalesce updates before the next frame.
 * A forced hit-test redraw still calls ui_frame directly. */
int ui_pending(void){ return clock60.active && dirty; }
int ui_wait(void){
    if(dirty) return clock60.active ? frame_wait(&clock60,usnow()) : 0;
    int d=timed ? (int)(timer-msnow()) : -1;
    if(timed && d<0) d=0;
    if(tc.down){
        int touch=frame_wait(&clock60,usnow());
        if(!touch) touch=4;
        if(d<0 || touch<d) d=touch;
    }
    return d;
}
int ui_idle(void){ return !touching&&!nav_moving()&&!dirty; }
