/* First start: welcome, language, done. */
#include "ui.h"
#include "sys.h"
#include "apps.h"
enum{ G_HI,G_LANG,G_DONE }; enum{ I_NEXT=1,I_LANG=100 };
static const struct pclass first_page; static int over;
void first_pass(void){ if(gset(3)) return; if(!over&&!nav_has(&first_page)&&nav_top()){ nav_open(&first_page,G_HI,NAV_NONE); } }
static void finish(void){ over=1; sset(3,1); struct page*t=nav_top(),*q; if(t->c==&first_page){ while((q=t->below)&&q->c==&first_page) nav_drop(q); t->nav=NAV_FADE; nav_back(); } else while((q=nav_has(&first_page))) nav_drop(q); }
/* ---- what the four pages have in common ---- */
static void ground(int k){ r_rect(0,0,360,480,th->bg); }
static void button(const char*s,int y,int a){ u32 c=th->accent; r_rrect(16,y,328,56,28,ALLC,A(c,a)); if(hot(I_NEXT)) r_rrect(16,y,328,56,28,ALLC,0x28ffffff); r_cbtext(26,308,y+35,19,A(0,a),s); hit(I_NEXT,10,y-6,340,68,0); }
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
static void d_lang(struct page*p){ r_rect(0,0,360,480,th->bg); scroll_begin(&p->s,178,480); memset(&ls,0,sizeof ls); ls.card=-1; ls.y=6; for(int i=0,c=gset(5);i<2;i++) row(I_LANG+i,-1,0,lang_z[i],0,0,p->b&&i==c?R_CHECK|R_ON:R_CHEV); list_card_end(); scroll_end(&p->s,ls.y+10);
    r_rect(0,0,360,178,th->bg); if(p->s.y>0) r_rect(0,177,360,1,th->line); title(IC_LANG,0xff3e91ff,T("选择语言","Language"),zh?"Language":"选择语言"); }
/* ---- done: the ring closes, then the tick ---- */
static struct spring ok,tick_; static void d_done(void){ ground(3); ok.to=1; spring(&ok,5.5f); if(ok.v>.8f) tick_.to=1; spring(&tick_,13); float v=CLAMP(ok.v,0,1),k=CLAMP(tick_.v,0,1); if(v>.01f) r_ring(180,168,52,7,0,v>.985f?1:v,th->ok); if(k>.02f){ int z=(int)(40+24*k); r_icon(IC_CHECK,180-z/2,168-z/2,z,A(th->ok,(int)(255*k))); }
    r_cbtext(10,340,282,30,th->text,T("设置完成","All set")); r_ctext(16,328,314,16,th->dim,T("语言可随时在系统设置中更改","You can change this later in Settings")); button(T("开始使用","Get started"),404,255); }
static void draw(struct page*p){ switch(p->a){ case G_HI: d_hi(); break; case G_LANG: d_lang(p); break;  default: d_done(); } }
static void go(int s){ nav_open(&first_page,s,NAV_PUSH); }
static int event(struct page*p,struct ev*e){ if(e->t!=EV_TAP) return 1; int id=e->id;
    if(id>=I_LANG&&id<I_LANG+2){ sset(5,id-I_LANG); ui_lang(); p->b=1; ok=tick_=(struct spring){0}; go(G_DONE); return 1; }
    if(id==I_NEXT){ if(p->a==G_DONE){ if(p->b) return 1; p->b=1; finish(); } else { go(p->a+1); } } return 1; }
static const struct pclass first_page={"first",PF_ROOT|PF_NOBAR|PF_FULL|PF_GUIDE,0,0,draw,event,0};
