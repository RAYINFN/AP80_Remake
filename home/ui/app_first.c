/* The very first start: welcome, language, colours, done. The player shows its own question for the language below all this and waits; what goes on behind the
 * last button is what its page does when a language has been chosen. Until then nothing counts as answered: after a restart the guide begins again. */
#include "ui.h"
#include "sys.h"
#include "apps.h"
enum{ G_HI,G_LANG,G_LOOK,G_DONE }; enum{ I_BACK=ID_HEAD,I_NEXT=1,I_LANG=100,I_LOOK=200 };
static const struct pclass first_page; static int over;
int lang_first(void){ if(over) return 0; struct page*p=nav_find(&first_page); int is=home_ctx&&CALL(0x439a20,void*,void*,const char*)((void*)home_ctx,(const char*)0x923314)!=0; if(is){ if(!p) nav_open(&first_page,G_HI,NAV_NONE); return 1; }
    if(p){ over=1; struct page*t=nav_top(),*q; if(t->c==&first_page){ while((q=t->below)&&q->c==&first_page) nav_drop(q); t->nav=NAV_FADE; nav_back(); } else while((q=nav_find(&first_page))) nav_drop(q); } return 0; }
/* ---- what the four pages have in common ---- */
/* soft light in two corners */
static void ground(int k){ r_rect(0,0,360,480,th->bg); int a=th->light?4:5; for(int i=0;i<19;i++){ int r=64+i*10; r_rrect(330-r+(k?30:0),20-r,2*r,2*r,r,ALLC,A(0x3e91ff,a)); } for(int i=0;i<19;i++){ int r=44+i*10; r_rrect(10-r-(k?30:0),470-r,2*r,2*r,r,ALLC,A(k==3?0x34c98a:0x9a6bff,a)); } }
static void button(const char*s,int y,int a){ u32 c=th->accent; r_rrect(16,y,328,56,28,ALLC,A(c,a)); if(hot(I_NEXT)) r_rrect(16,y,328,56,28,ALLC,0x28ffffff); r_cbtext(26,308,y+35,19,A(0xffffff,a),s); hit(I_NEXT,10,y-6,340,68,0); }
static void back(void){ r_rrect(14,40,54,54,27,ALLC,th->head); if(hot(I_BACK)) r_rrect(18,44,46,46,23,ALLC,th->btn2); r_icon(IC_BACK,27,54,26,th->text); hit(I_BACK,0,30,76,76,0); }
static void title(int ic,u32 t,const char*a,const char*b){ ui_tile(ic,150,38,60,t); r_cbtext(20,320,134,26,th->text,a); if(b) r_ctext(16,328,160,15,th->dim,b); }
/* ---- welcome: the greeting goes round the languages ---- */
static const struct{ const char*hi,*to,*go; } hi[]={{"你好","欢迎使用","继续"},{"Hello","Welcome","Continue"},{"こんにちは","ようこそ","続ける"},{"안녕하세요","환영합니다","계속"},{"Bonjour","Bienvenue","Continuer"},{"Hallo","Willkommen","Weiter"},{"Hola","Te damos la bienvenida","Continuar"},{"Ciao","Ti diamo il benvenuto","Continua"},{"สวัสดี","ยินดีต้อนรับ","ดำเนินการต่อ"},{"Cześć","Witamy","Dalej"},{"Привет","Добро пожаловать","Продолжить"}};
#define STAY 2600
#define SWAP 620
static u32 hi0; static struct spring in;
static void d_hi(void){ ground(0); if(!hi0) hi0=ui_now|1; u32 t=ui_now-hi0; int i=t/STAY%COUNT(hi),k=t%STAY; float q=1; int d=0; if(k<SWAP/2&&t>=STAY){ q=ease(k/(SWAP/2.f)); d=(int)(22*(1-q)+.5f); } else if(k>STAY-SWAP/2){ float e=(k-(STAY-SWAP/2))/(SWAP/2.f); q=1-e*e; d=-(int)(22*e*e+.5f); }
    in.to=1; spring(&in,5); float w=CLAMP(in.v,0,1); if(q<1) ui_dirty(); else ui_after(STAY-SWAP/2-k+2); int z=54; while(z>34&&btw(hi[i].hi,z)>320) z-=2; int up=(int)(26*(1-w)+.5f);
    r_cbtext(0,360,214+d+up,z,A(th->text,(int)(255*q*w)),hi[i].hi); r_ctext(10,340,258+d/2+up,19,A(th->dim,(int)(255*q*w)),hi[i].to); button(hi[i].go,404,(int)(255*w)); }
/* ---- language ---- */
static void d_lang(struct page*p){ r_rect(0,0,360,480,th->bg); scroll_begin(&p->s,178,480); memset(&ls,0,sizeof ls); ls.card=-1; ls.y=6; for(int i=0,c=lang_now();i<12;i++) row(I_LANG+i,-1,0,lang_z[i],0,0,p->b&&i==c?R_CHECK|R_ON:R_CHEV); list_card_end(); scroll_end(&p->s,ls.y+10);
    r_rect(0,0,360,178,th->bg); if(p->s.y>0) r_rect(0,177,360,1,th->line); back(); title(IC_LANG,0xff3e91ff,T("选择语言","Language"),zh?"Language":"选择语言"); }
/* ---- colours: a small page in either look ---- */
static void look(int k,int x,int y){ const struct theme*o=k?&th_dark:&th_light; int on=th->light?!k:k; r_rrect(x-4,y-4,142,176,28,ALLC,on?th->accent:th->btn2); r_rrect(x-1,y-1,136,170,25,ALLC,th->bg); r_rrect(x+2,y+2,130,164,22,ALLC,o->bg);
    r_rrect(x+12,y+13,22,22,11,ALLC,o->head); r_rrect(x+40,y+13,82,22,11,ALLC,o->head); r_rrect(x+60,y+21,42,6,3,ALLC,o->text); static const u32 c[4]={0xffff5c7a,0xfff6a01f,0xff34b98a,0xff9a6bff}; for(int j=0;j<2;j++){ int Y=y+44+j*56; r_rrect(x+12,Y,110,49,12,ALLC,o->card); for(int i=0;i<2;i++){ int m=Y+6+i*22; r_rrect(x+19,m,15,15,5,ALLC,c[j*2+i]); r_rrect(x+41,m+5,44+14*((i+j)&1),5,2,ALLC,A(o->text,210)); if(i) r_rect(x+41,Y+24,74,1,o->line); } }
    r_cbtext(x-10,154,y+196,18,th->text,k?T("黑色","Black"):T("白色","White")); ui_check(x+56,y+207,on); hit(I_LOOK+k,x-10,y-10,154,250,0); }
static void d_look(void){ r_rect(0,0,360,480,th->bg); back(); title(IC_SUN,0xfff6a01f,T("选择主题色","Theme"),0); look(0,32,162); look(1,196,162); button(T("继续","Continue"),410,255); }
/* ---- done: the ring closes, then the tick ---- */
static struct spring ok,tick_; static void d_done(void){ ground(3); ok.to=1; spring(&ok,5.5f); if(ok.v>.8f) tick_.to=1; spring(&tick_,13); float v=CLAMP(ok.v,0,1),k=CLAMP(tick_.v,0,1); if(v>.01f) r_ring(180,168,52,7,0,v>.985f?1:v,th->ok); if(k>.02f){ int z=(int)(40+24*k); r_icon(IC_CHECK,180-z/2,168-z/2,z,A(th->ok,(int)(255*k))); }
    r_cbtext(10,340,282,30,th->text,T("设置完成","All set")); r_ctext(16,328,314,16,th->dim,T("语言与主题色可随时在系统设置中更改","You can change this later in Settings")); button(T("开始使用","Get started"),404,255); }
static void draw(struct page*p){ switch(p->a){ case G_HI: d_hi(); break; case G_LANG: d_lang(p); break; case G_LOOK: d_look(); break; default: d_done(); } }
static void go(int s){ nav_open(&first_page,s,NAV_PUSH); }
static int event(struct page*p,struct ev*e){ if(e->t!=EV_TAP) return 1; int id=e->id; if(id==I_BACK){ nav_back(); return 1; }
    if(id>=I_LANG&&id<I_LANG+12){ sset(5,lang_code(id-I_LANG)); s_strs_drop(); ui_lang(); p->b=1; go(G_LOOK); return 1; }
    if(id==I_LOOK||id==I_LOOK+1){ int w=id==I_LOOK; if(w!=!!th->light){ s_light_set(w); ui_look(); } return 1; }
    if(id==I_NEXT){ if(p->a==G_DONE){ if(p->b) return 1; p->b=1; sset(98,gset(5)!=0); sset(3,0); s_strs_drop(); CALL(0x43bcc0,void,void)(); } else { if(p->a==G_LOOK) ok=tick_=(struct spring){0,0,0}; go(p->a+1); } } return 1; }
static const struct pclass first_page={"first",PF_ROOT|PF_NOBAR|PF_FULL|PF_GUIDE,0,0,draw,event,0};
