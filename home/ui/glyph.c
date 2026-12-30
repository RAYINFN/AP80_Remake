/* Letters and line icons as coverage bitmaps, kept in one cache with a fixed budget. What was used in the present frame is never thrown out. */
#include "gfx.h"
static double flr(double x){ int i=(int)x; return i>x?i-1:i; }
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#define STBTT_ifloor(x) ((int)flr(x))
#define STBTT_iceil(x) ((int)-flr(-(x)))
#define STBTT_sqrt(x) __builtin_sqrt(x)
#define STBTT_pow(x,y) (0.0*(x)*(y))
#define STBTT_fmod(x,y) ((x)-(y)*flr((x)/(y)))
#define STBTT_cos(x) (0.0*(x))
#define STBTT_acos(x) (0.0*(x))
#define STBTT_fabs(x) ((x)<0?-(x):(x))
#define STBTT_assert(x)
#include "stb/stb_truetype.h"
#define FD "/usr/resource/fonts/"
static struct{ stbtt_fontinfo f; int ok; } F[4];          /* 0..2: every character; 3: bold */
int fonts_ok(void){ static int tried; if(tried) return F[0].ok; tried=1; static const char*const n[4]={FD"msyh.ttf",FD"Korean.ttf",FD"Thai.ttf",FD"bold.ttf"};
    for(int i=0;i<4;i++){ struct kst s; int f=k_open(n[i],0,0); if(f<0) continue; if(!k_stat(n[i],&s)){ u8*p=k_map(f,s.size); if(p) F[i].ok=stbtt_InitFont(&F[i].f,p,stbtt_GetFontOffsetForIndex(p,0)); } k_close(f); } return F[0].ok; }
/* ---- cache: open hashing, 4 ways ---- */
#define SETS 512
#define BUDGET (320*1024)
static struct mask C[SETS][4]; static int bytes; u32 g_stamp=1;
static struct mask spare[64]; static int nspare;          /* when a set is full of things that are on the screen right now */
static struct mask*slot(u32 key,int*hit){ struct mask*s=C[(key*2654435761u>>12)%SETS],*o=0; for(int i=0;i<4;i++) if(s[i].key==key&&s[i].used){ s[i].used=g_stamp; *hit=1; return s+i; } *hit=0;
    for(int i=0;i<4;i++) if(s[i].used!=g_stamp&&(!o||s[i].used<o->used)) o=s+i; if(!o){ for(int i=0;i<64;i++) if(spare[i].key==key&&spare[i].used==g_stamp){ *hit=1; return spare+i; } for(int i=0;i<64&&!o;i++,nspare++) if(spare[nspare&63].used!=g_stamp) o=spare+(nspare&63); if(!o) o=spare+(nspare++&63); } return o; }
static void trim(int need){ if(bytes+need<=BUDGET) return; for(int age=600;age>=1&&bytes+need>BUDGET*3/4;age/=4) for(int i=0;i<SETS*4;i++){ struct mask*m=&C[i>>2][i&3]; if(m->b&&g_stamp-m->used>=(u32)age){ bytes-=m->w*m->h; free(m->b); memset(m,0,sizeof *m); } } }
static void renew(struct mask*m,u32 key,int w,int h){ if(m->b){ bytes-=m->w*m->h; free(m->b); } memset(m,0,sizeof *m); trim(w*h); m->key=key; m->used=g_stamp; if(w>0&&h>0&&(m->b=calloc(w,h))){ m->w=w; m->h=h; bytes+=w*h; } }
/* light on dark looks thinner than it is: the coverage is lifted a little, which also keeps the thin strokes of small characters whole */
static u8 lift[256]; static void lift_init(void){ for(int i=0;i<256;i++){ float v=i/255.f,s=__builtin_sqrtf(v); lift[i]=(u8)((v*.5f+s*.5f*(.5f+.5f*v)+v*.25f*(1-v))*255+.5f); } }
struct mask*glyph(u32 cp,int sz,int ph,int bold){ u32 key=cp|(u32)sz<<21|(u32)ph<<27|(u32)bold<<29; int hit; struct mask*m=slot(key,&hit); if(hit) return m; int fi=0,gi=0; if(bold&&F[3].ok&&(gi=stbtt_FindGlyphIndex(&F[3].f,cp))) fi=3; else for(int i=0;i<3;i++) if(F[i].ok&&(gi=stbtt_FindGlyphIndex(&F[i].f,cp))){ fi=i; break; }
    if(!F[fi].ok){ renew(m,key,0,0); return m; } stbtt_fontinfo*f=&F[fi].f; float sc=stbtt_ScaleForMappingEmToPixels(f,sz),sx=ph*.25f; int a,l,x0,y0,x1,y1; stbtt_GetGlyphHMetrics(f,gi,&a,&l); stbtt_GetGlyphBitmapBoxSubpixel(f,gi,sc,sc,sx,0,&x0,&y0,&x1,&y1); int w=CLAMP(x1-x0,0,100),h=CLAMP(y1-y0,0,100); renew(m,key,w,h);
    if(m->b){ if(!lift[255]) lift_init(); stbtt_MakeGlyphBitmapSubpixel(f,m->b,w,h,w,sc,sc,sx,0,gi); for(int i=0;i<w*h;i++) m->b[i]=lift[m->b[i]]; } m->ox=x0; m->oy=y0; m->adv=(s16)(a*sc*64+.5f); return m; }
/* ---- text ---- */
u32 utf(const char**s){ const u8*p=(const u8*)*s; u32 c=*p++; int n=c<0x80?0:c<0xc2?-1:c<0xe0?1:c<0xf0?2:c<0xf5?3:-1; if(n<0) c=0xfffd; else if(n){ c&=0x3f>>n; while(n--){ if((*p&0xc0)!=0x80){ c=0xfffd; break; } c=c<<6|(*p++&0x3f); } } *s=(const char*)p; return c; }
/* widths alone, without the bitmap: 1/64 pixel at 64 pixels per em */
static struct{ u32 k; int a; } adv[512];
static int advance(u32 cp,int sz,int bold){ u32 k=cp|(u32)bold<<30|1u<<31; int h=(cp*31+bold*97)&511; if(adv[h].k!=k){ int fi=0,gi=0,a=0,l; if(bold&&F[3].ok&&(gi=stbtt_FindGlyphIndex(&F[3].f,cp))) fi=3; else for(int i=0;i<3;i++) if(F[i].ok&&(gi=stbtt_FindGlyphIndex(&F[i].f,cp))){ fi=i; break; } if(F[fi].ok){ stbtt_GetGlyphHMetrics(&F[fi].f,gi,&a,&l); a=(int)(a*stbtt_ScaleForMappingEmToPixels(&F[fi].f,64)*64+.5f); } adv[h].k=k; adv[h].a=a; } return (adv[h].a*sz+32)>>6; }
int r_adv(u32 cp,int sz){ return fonts_ok()?advance(cp,sz,0):0; }
static int width64(const char*s,int sz,int b){ int w=0; while(*s) w+=advance(utf(&s),sz,b); return w; }
int tw(const char*s,int sz){ fonts_ok(); return (width64(s,sz,0)+40)>>6; } int btw(const char*s,int sz){ fonts_ok(); return (width64(s,sz,1)+40)>>6; }
void r_mask(const struct mask*,int,int,u32);
static int run(int x0,int y,int sz,u32 c,const char*s,int max,int bold){ if(!fonts_ok()||!s) return x0; int cut=0,lim=max*64,x=0; if(((width64(s,sz,bold)+40)>>6)>max){ cut=1; lim-=3*advance('.',sz,bold); }
    while(*s){ const char*q=s; u32 cp=utf(&q); int a=advance(cp,sz,bold); if(cut&&x+a>lim){ s="..."; cut=0; continue; } s=q; int X=x+8,ph=0; if(cp<0x2e80) ph=X>>4&3; else X=x+32; if(cp>32) r_mask(glyph(cp,sz,ph,bold),x0+(X>>6),y,c); x+=a; } return x0+((x+63)>>6); }
int r_text(int x,int y,int sz,u32 c,const char*s,int max){ return run(x,y,sz,c,s,max,0); }
int r_btext(int x,int y,int sz,u32 c,const char*s,int max){ return run(x,y,sz,c,s,max,1); }
void r_ctext(int x,int w,int y,int sz,u32 c,const char*s){ int t=MIN(tw(s,sz),w); run(x+(w-t)/2,y,sz,c,s,w,0); }
void r_cbtext(int x,int w,int y,int sz,u32 c,const char*s){ int t=MIN(btw(s,sz),w); run(x+(w-t)/2,y,sz,c,s,w,1); }
void r_rtext(int x1,int y,int sz,u32 c,const char*s,int max){ int t=MIN(tw(s,sz),max); run(x1-t,y,sz,c,s,max,0); }
/* one line of a text, at most w wide, goes to b; the rest is returned. Not in the middle of a word, and no line begins with a full stop */
const char*wrap1(char*b,int z,const char*s,int w,int sz){ int n=0,ww=0; const char*q=s,*sp=0,*pq=s; while(*q&&*q!='\n'){ const char*r=q; int a=advance(utf(&r),sz,0); if(ww+a>w*64||n+(r-q)>z-2) break; if(*q==' ') sp=r; pq=q; n+=r-q; ww+=a; q=r; }
    if(*q&&*q!='\n'){ if(sp&&sp>s&&(u8)*q<0x80&&*q!=' '&&(u8)q[-1]<0x80&&q[-1]!=' ') q=sp; else { const char*t=q; u32 c=utf(&t); static const u16 no[]={0x3002,0xff0c,0x3001,0xff01,0xff1f,0xff1b,0xff1a,0x201d,0xff09,'.',',',0}; for(int i=0;no[i];i++) if(c==no[i]&&pq>s) q=pq; } n=q-s; }
    memcpy(b,s,n); b[n]=0; return *q=='\n'?q+1:q; }
int r_wrap(int x,int y,int w,int sz,int lh,u32 c,const char*s,int maxl,int draw){ char b[300]; int n=0; fonts_ok(); while(*s&&n<maxl){ const char*q=wrap1(b,300,s,w,sz); if(draw) run(x,y+n*lh,sz,c,b,w+4,0); n++; if(q==s) break; s=q; } return n; }
/* ---- icons ---- */
extern const char*const icon_src[]; extern const int icon_n;
/* Path language on a grid of 24 x 24: M L C (cubic) A (cx cy r a0 a1, circle arc in degrees, clockwise from the top) Z; Sn: from here on lines of width n with round ends; F: from here on filled shapes (even-odd) */
struct seg{ float x0,y0,x1,y1,w; };
static float num(const char**s){ const char*p=*s; while(*p==' '||*p==',') p++; int neg=0; if(*p=='-') neg=1,p++; float v=0,f=.1f; while(*p>='0'&&*p<='9') v=v*10+*p++-'0'; if(*p=='.'){ p++; while(*p>='0'&&*p<='9'){ v+=(*p++-'0')*f; f*=.1f; } } *s=p; return neg?-v:v; }
static float sin_(float d){ while(d>180) d-=360; while(d<-180) d+=360; float v=d*.017453293f,q=v*v; return v*(1-q/6*(1-q/20*(1-q/42*(1-q/72*(1-q/110))))); }
struct mask*icon_mask(int id,int sz){ u32 key=1u<<31|(u32)id<<8|(u32)sz; int hit; struct mask*m=slot(key,&hit); if(hit) return m; renew(m,key,sz,sz); if(!m->b||id<0||id>=icon_n) return m;
    enum{ NS=260 }; static struct seg S[NS]; int n=0; float w=1.8f,k=sz/24.f,x=0,y=0,sx=0,sy=0; const char*s=icon_src[id];
#define SEG(X,Y) do{ float x_=(X),y_=(Y); if(n<NS){ S[n].x0=x*k; S[n].y0=y*k; S[n].x1=x_*k; S[n].y1=y_*k; S[n++].w=w*k/2; } x=x_; y=y_; }while(0)
    while(*s){ char o=*s++; if(o=='S') w=num(&s); else if(o=='F'){ w=0; sx=x; sy=y; } else if(o=='M'){ x=sx=num(&s); y=sy=num(&s); } else if(o=='L'){ float a=num(&s),b=num(&s); SEG(a,b); } else if(o=='Z') SEG(sx,sy);
        else if(o=='C'){ float p[6]; for(int i=0;i<6;i++) p[i]=num(&s); float X=x,Y=y; for(int i=1;i<=10;i++){ float t=i*.1f,u=1-t,a=u*u*u,b=3*u*u*t,c=3*u*t*t,d=t*t*t; SEG(a*X+b*p[0]+c*p[2]+d*p[4],a*Y+b*p[1]+c*p[3]+d*p[5]); } }
        else if(o=='A'){ float cx=num(&s),cy=num(&s),r=num(&s),a=num(&s),b=num(&s); int q=(int)((b-a)/12); if(q<0) q=-q; q=MAX(q,2); float X=cx+r*sin_(a),Y=cy-r*sin_(a+90); if(w==0&&(X-x>.01f||x-X>.01f||Y-y>.01f||y-Y>.01f)&&n&&!(x==sx&&y==sy)) SEG(X,Y); else { x=X; y=Y; } if(b-a>=359){ sx=X; sy=Y; } for(int i=1;i<=q;i++){ float t=a+(b-a)*i/q; SEG(cx+r*sin_(t),cy-r*sin_(t+90)); } } }
    for(int j=0;j<sz;j++) for(int i=0;i<sz;i++){ float best=0; for(int q=0;q<n;q++) if(S[q].w>0){ float dx=S[q].x1-S[q].x0,dy=S[q].y1-S[q].y0,l=dx*dx+dy*dy,u=i+.5f-S[q].x0,v=j+.5f-S[q].y0,t=l>0?(u*dx+v*dy)/l:0; t=CLAMP(t,0,1); u-=t*dx; v-=t*dy; float d=S[q].w+.5f-__builtin_sqrtf(u*u+v*v); if(d>best) best=d; }
        int in=0; for(int b=0;b<4&&best<1;b++) for(int a=0;a<4;a++){ float X=i+a*.25f+.125f,Y=j+b*.25f+.125f; int c=0; for(int q=0;q<n;q++) if(S[q].w==0&&(S[q].y0>Y)!=(S[q].y1>Y)&&X<(S[q].x1-S[q].x0)*(Y-S[q].y0)/(S[q].y1-S[q].y0)+S[q].x0) c^=1; in+=c; } float v=MAX(best,in/16.f); m->b[j*sz+i]=v>=1?255:(u8)(v*255); } return m; }
void r_icon(int id,int x,int y,int sz,u32 c){ r_mask(icon_mask(id,sz),x,y,c); }
/* the same sign in another size, stretched instead of drawn anew: for movements */
void r_icon_as(int id,int base,int x,int y,int sz,u32 c){ if(sz==base){ r_icon(id,x,y,sz,c); return; } static struct image im[6]; static int k; struct mask*m=icon_mask(id,base); if(!m->b||sz<=0) return; struct image*i=im+k++%6; *i=(struct image){m->b,m->w,m->h,m->w,m->key,IM_A8}; r_image(i,x,y,sz,sz,0,c>>24,c|0xff000000); }
