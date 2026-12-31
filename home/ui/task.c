/* The programs in the background: a stack of cards, the one used last in front. To the side: through the stack; up: a program is closed; a tap: back into it. */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "apps.h"
#include "song.h"
#include "back.h"
#define X0 ((360-CARDW)/2)
#define Y0 92
static struct{ int on,drag; struct spring s; float pos,vel,to; int snap; float from[4]; int grow; float p0; int up; float dy; struct spring fly; int flying; struct spring gap; int gapi; int wipe; struct spring w; struct image gh; float gr[4]; int hide,skip; } R;
/* the ground: the wallpaper at half brightness, made once, so that it needs no mixing for every frame */
static struct image dimw; static int dim_v=-1; static void dim_free(void){ free((void*)dimw.px); dimw.px=0; } void tasks_wall(void){ if(!dimw.px||dim_v!=wall_ver){ dim_free(); dim_v=wall_ver; const struct image*wi=home_img(); const u16*w=wi?wi->px:0; u16*o=w?malloc(360*480*2):0; if(o){ for(int y=0;y<480;y++) for(int x=0;x<360;x++) o[y*360+x]=(w[y*wi->stride+x]&0xf7de)>>1; dimw=(struct image){o,360,480,360,r_gen(),IM_565}; } } if(dimw.px) r_image(&dimw,0,0,360,480,0,255,0); else home_wall(126); }
int tasks_on(void){ return R.on; } int tasks_full(void){ return R.on&&R.s.v>.995f; }
static void ghost_free(void){ free((void*)R.gh.px); R.gh.px=0; }
void tasks_off(void){ ghost_free(); dim_free(); if(!R.on&&R.s.v<=0) return; memset(&R,0,sizeof R); ui_dirty(); }
void tasks_show(const float*f){ ghost_free(); memset(&R,0,sizeof R); R.on=1; R.up=-1; R.flying=-1; R.s=(struct spring){1,1,0}; (void)f; ui_dirty(); }
/* asked for while the stack is drawn, too: done before the next frame */
void tasks_hide(void){ if(R.on){ R.hide=1; ui_dirty(); } } void tasks_tick(void){ if(!R.hide||!R.on) return; R.hide=0; if(!stack_fade()){ R.on=0; ui_dirty(); } }
void tasks_slot(float*r){ r[0]=X0; r[1]=Y0; r[2]=CARDW; r[3]=CARDH; } void tasks_scene(int skip){ R.skip=skip; tasks_draw(); R.skip=0; }
/* N reflects pending play requests, AP and BT reflect the streams.
 * Closing a page must never send a transport command to apd. */
static int task_playing(const struct bgtask *t){
    return t && t->app==0 &&
        (N.play || (!N.bt && AP.st==1) || (BT.role==1 && BT.st==3));
}

static void task_title(const struct bgtask *t){
    int end=r_btext(38,Y0-16,17,WHITE,home_name(t->app),160);
    if(task_playing(t)) r_icon(IC_PLAY,end+2,Y0-30,16,WHITE);
}

int task_trim(void){
    for(int i=task_n()-1;i>=0;--i){
        struct bgtask *t=task_at(i);
        if(task_playing(t) || (t->app==1 && radio_on())) continue;
        task_kill(i);
        return 1;
    }
    return 0;
}

static void clear_tasks(void){
    /* Removal compacts the array. A retained card must not stall the loop. */
    for(int i=task_n()-1;i>=0;--i)
        if(!task_playing(task_at(i))) task_kill(i);
    R.pos=R.to=R.vel=0;
    R.snap=R.wipe=0;
    R.flying=-1;
    R.gap.v=0;
}

static void release_card(int i, float dy, float vy){
    int close=((dy<-90 && vy<200) || (dy<-20 && vy<-450))
              && !task_playing(task_at(i));
    R.flying=close?i:-2-i;
    R.fly=(struct spring){R.dy,close?-460:0,vy};
}

static void animate_card(void){
    int i=R.flying;
    if(i==-1) return;
    /* Playback may have started since the gesture ended. */
    if(i>=0 && task_playing(task_at(i))){
        R.fly.to=0;
        R.fly.vel=0;
        R.flying=i=-2-i;
    }
    int moving=spring(&R.fly,i>=0?20:18);
    if(i<0){
        if(!moving) R.flying=-1;
        return;
    }
    if(moving && R.fly.v>=-400) return;
    R.flying=-1;
    if(!task_at(i)) return;
    R.gap=(struct spring){1,0,0};
    R.gapi=i;
    task_kill(i);
    int n=task_n();
    if(!n) tasks_hide();
    if(R.pos>n-1){ R.to=MAX(n-1,0); R.snap=1; }
}
/* the place of a card that is d cards behind the front one (d < 0: already moved aside) */
static void place(float d,float*r,int*dark){ float k=1,x; if(d<=0){ x=X0-d*262; *dark=0; } else { k=1-.075f*MIN(d,4); float z=1; for(float e=d;e>0;e-=1) z*=e>=1?.62f:1-.38f*e; x=X0-96*(1-z)*1.35f+CARDW*(1-k)/2; *dark=(int)(MIN(d*46,150)); } r[2]=CARDW*k; r[3]=CARDH*k; r[0]=x; r[1]=Y0+(CARDH-r[3])/2; }
static void card(const struct bgtask*t,const float*r,int dark,int a,int sh){ int x=(int)(r[0]+400.5f)-400,y=(int)(r[1]+600.5f)-600,w=(int)(r[2]+.5f),h=(int)(r[3]+.5f); if(sh) r_shadow(x,y,w,h,20,14,7,A(0,90*a/255)); r_rrect(x-1,y-1,w+2,h+2,21,ALLC,A(0xffffff,38*a/255)); if(t->im.px) r_image(&t->im,x,y,w,h,20,a,0); else { r_rrect(x,y,w,h,20,ALLC,A(th->card,a)); home_icon(t->app,x+w/2-36,y+h/2-36,72,a); } if(dark) r_rrect(x,y,w,h,20,ALLC,A(0,dark*a/255)); }
static int event(void*u,struct ev*e){ int n=task_n(),i=e->id-100; if(!R.on||R.wipe) return 1; if(e->t==EV_PAN0){ R.drag=e->horiz||i<0||i>=n?1:2; R.p0=R.pos; R.up=i; R.dy=0; R.snap=0; return 1; }
    if(e->t==EV_PAN){ if(R.drag==1){ float p=R.p0+e->dx/200.f,m=n>0?n-1:0; R.pos=p<0?p*.3f:p>m?m+(p-m)*.3f:p; } else if(R.drag==2) R.dy=e->dy>0?e->dy*.25f:e->dy; return 1; }
    if(e->t==EV_PAN1){ int d=R.drag; R.drag=0; if(d==1){ float p=R.pos+e->vx/200.f*.16f; int k=(int)(p+.5f); R.to=CLAMP(k,0,MAX(n-1,0)); R.snap=1; R.vel=e->vx/200.f; } else if(d==2){ release_card(R.up,e->dy,e->vy); } R.up=-1; return 1; }
    if(e->t!=EV_TAP) return 1; if(e->id==2){ if(n) R.wipe=1,R.w=(struct spring){0,1,0}; else tasks_hide(); return 1; } if(i>=0&&i<n){ struct bgtask*t=task_at(i); int dk; ghost_free(); place(i-R.pos,R.gr,&dk); R.gh=t->im; t->im.px=0; int app=t->app; float r[4]={R.gr[0],R.gr[1],R.gr[2],R.gr[3]}; nav_bring(app,NAV_ZOOM,r); R.on=0; R.s=(struct spring){1,0,0}; return 1; } tasks_hide(); return 1; }
void tasks_draw(void){ int n=task_n(); if(!R.on&&R.s.v<=0) return; R.s.to=R.on; if(R.gh.px&&!nav_moving()){ tasks_off(); return; } if(R.gh.px){ /* the picture that the opened program grows out of */ tasks_wall(); static struct bgtask g; g.im=R.gh; card(&g,R.gr,0,255,0); return; } if(!spring(&R.s,R.on?15:19)&&!R.on){ tasks_off(); return; } float s=CLAMP(R.s.v,0,1);
    animate_card();
    n=task_n();
    if(R.gap.v>0) spring(&R.gap,16);
    if(R.snap&&!R.drag){ struct spring q={R.pos,R.to,R.vel}; int m=spring(&q,14); R.pos=q.v; R.vel=q.vel; if(!m) R.snap=0; }
    if(R.wipe){ int m=spring(&R.w,9); if(!m||R.w.v>.985f){ clear_tasks(); n=task_n(); tasks_hide(); } }
    int a=(int)(255*s); if(a<255) r_push(0,0,a); tasks_wall(); if(a<255) r_pop(); hit_owner(event,0); if(R.on){ hit(-1,0,0,360,480,0); hit(1,0,26,360,428,H_HPAN|H_VPAN|H_QUIET); }
    for(int i=MIN(n-1,(int)(R.pos+5));i>=0;i--){ float d=i-R.pos; if(i>=R.gapi&&R.gap.v>0) d+=R.gap.v; if(d<-1.3f) break; if(d>4.6f) continue; float r[4]; int dk; place(d,r,&dk); struct bgtask*t=task_at(i); int al=255; if(d>3.4f) al=(int)(255*CLAMP((4.6f-d)/1.2f,0,1)); if(R.grow&&!i){ for(int k=0;k<4;k++) r[k]=R.from[k]+(r[k]-R.from[k])*s; } else { r[0]-=(1-s)*(d>0?90:0); al=al*a/255; }
        float y=R.up==i&&R.drag==2?R.dy:R.flying==i||R.flying==-2-i?R.fly.v:0; if(R.wipe&&!task_playing(t)) y=-560*CLAMP(R.w.v*1.5f-.12f*i,0,1); r[1]+=y; if(y<-60) al=al*CLAMP(400+(int)y,0,340)/340; if(!(R.skip&&!i)){ int cut=0; if(i>0&&y==0&&R.gap.v<=0){ float q[4]; int z; place(d-1,q,&z); if(!(R.flying==i-1||R.flying==-1-i||(R.up==i-1&&R.drag==2)||R.wipe)&&q[0]+26<r[0]+r[2]){ cut=1; r_clip((int)r[0]-2,0,(int)(q[0]+26-r[0])+2,480,0); } } card(t,r,dk,al,d<.95f); if(cut) r_pop(); } if(R.on) hit(100+i,(int)r[0],(int)r[1],(int)r[2],(int)r[3],H_HPAN|H_VPAN|H_QUIET);
        float q=1-(d<0?-d*1.6f:d*2.2f); if(q>0){ r_push((int)r[0],(int)(r[1]-Y0),(int)(al*q*s)); home_icon(t->app,4,Y0-36,26,255); task_title(t); r_pop(); } }
    r_push(0,0,a); if(!n) r_ctext(0,360,236,18,0xc0ffffff,T("没有后台程序","Nothing in the background")); else { r_rrect(120,404,120,42,21,ALLC,0x38ffffff); if(hot(2)) r_rrect(120,404,120,42,21,ALLC,0x28ffffff); r_ctext(120,120,431,16,WHITE,T("全部清除","Close all")); if(R.on) hit(2,110,398,140,54,0); } r_pop(); }
