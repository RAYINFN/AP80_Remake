/* Renderer: display list -> tiles -> panel. See gfx.h.
 *
 * The screen is cut into tiles of 40 x 32 pixels, small enough to stay in the first level cache. For every tile the commands that touch it are collected,
 * from the last one that hides everything below it. A check sum of them tells whether the tile looks as it did the last time that this screen buffer was
 * drawn; only the others are painted. The screen buffers are slow to write, so within a painted tile runs of 8 pixels that are there already are left out.
 * A group with a coverage (fade, round cut) is painted over a copy of what lies below and mixed with that copy at its end. */
#include "gfx.h"
#ifdef PROF
#define PN2 pn[2]++;
static u32 py[16],pyn[16];
#define PTY u32 q_=usnow();
#define PTZ py[c->t&15]+=usnow()-q_; pyn[c->t&15]++;
extern int dprintf(int,const char*,...); static u32 pt[8],pn[8]; static u32 p_last;
#else
#define PN2
#define PTY
#define PTZ
#endif
#define TW 40
#define TH 32
#define NX (SW/TW)
#define NY (SH/TH)
enum{ C_RECT,C_RRECT,C_RING,C_IMAGE,C_MASK,C_SHADOW,C_GROUP,C_END };
struct cmd{ u8 t,r,cor,a; s16 x,y,w,h; s16 x0,y0,x1,y1; u32 c0,c1; const void*p; u32 k; float f[4]; };      /* x0..y1: what is left after cutting */
#define NC 2600
static struct cmd*L; static int nl;
struct node{ u16 c; u16 next; };
#define NN 14000
static struct node*N; static int nn;
static struct{ u16 head,tail; u32 h; u8 depth; } B[NX*NY];
static u32 shown[2][NX*NY];                       /* what each buffer holds; 0: unknown */
/* A movie overwrites the panel directly. Invalidate 135 bytes per buffer
 * instead of clearing 21600 run hashes on every animation frame. */
static u8 valid_runs[2][NX*NY];
static u32 seen[2][SW][SH/8];                     /* check sum of every run of 8 pixels */
static u32 T[TH][TW] __attribute__((aligned(32)));
static u32 K[4][TH][TW] __attribute__((aligned(32)));                 /* what lies below open groups */
int r_drawn;
static u32 gen_=1; u32 r_gen(void){ return ++gen_; }
/* ---- recording ---- */
#define DEEP 12
static struct{ int dx,dy,x0,y0,x1,y1,mark; } G[DEEP]; static int gd;
void r_setup(void){ if(!L){ L=malloc(NC*sizeof *L); N=malloc(NN*sizeof *N); } }
#ifdef PROF
extern u32 r_t0;
#endif
void r_begin(void){
#ifdef PROF
 r_t0=usnow();
#endif
 r_setup(); nl=0; gd=0; G[0].dx=G[0].dy=0; G[0].x0=G[0].y0=0; G[0].x1=SW; G[0].y1=SH; G[0].mark=0; g_stamp++; }
static struct cmd*put(int t,int x,int y,int w,int h){ if(nl>=NC-DEEP*2||w<=0||h<=0) return 0; x+=G[gd].dx; y+=G[gd].dy; int x0=MAX(x,G[gd].x0),y0=MAX(y,G[gd].y0),x1=MIN(x+w,G[gd].x1),y1=MIN(y+h,G[gd].y1); if(x0>=x1||y0>=y1) return 0;
    struct cmd*c=L+nl++; memset(c,0,sizeof *c); c->t=t; c->a=255; c->x=x; c->y=y; c->w=w; c->h=h; c->x0=x0; c->y0=y0; c->x1=x1; c->y1=y1; return c; }
void r_rect(int x,int y,int w,int h,u32 c){ if(!(c>>24)) return; struct cmd*q=put(C_RECT,x,y,w,h); if(q) q->c0=q->c1=c; }
void r_grad(int x,int y,int w,int h,int r,int cor,u32 a,u32 b){ if(!(a>>24)&&!(b>>24)) return; if(r>w/2) r=w/2; if(r>h/2) r=h/2; if(r<1||!cor){ if(a==b){ r_rect(x,y,w,h,a); return; } r=0; } struct cmd*q=put(C_RRECT,x,y,w,h); if(q){ q->r=r; q->cor=cor; q->c0=a; q->c1=b; } }
void r_rrect(int x,int y,int w,int h,int r,int cor,u32 c){ r_grad(x,y,w,h,r,cor,c,c); }
void r_ring(int cx,int cy,float r,float w,float a0,float a1,u32 c){ int R=(int)(r+w/2+2); struct cmd*q=put(C_RING,cx-R,cy-R,2*R,2*R); if(q){ q->c0=c; q->f[0]=r; q->f[1]=w; q->f[2]=a0; q->f[3]=a1; } }
int r_quick; void r_part(const struct image*im,float sx,float sy,float sw,float sh,int x,int y,int w,int h,int r,int alpha){ if(!im||!im->px||alpha<=0||w<=0||h<=0) return; struct cmd*q=put(C_IMAGE,x,y,w,h); if(!q) return; q->p=im; q->k=im->gen; q->r=MIN(r,MIN(w,h)/2); q->cor=ALLC|(r_quick?16:0); q->a=MIN(alpha,255); q->f[0]=sx; q->f[1]=sy; q->f[2]=sw/w; q->f[3]=sh/h; }
void r_image(const struct image*im,int x,int y,int w,int h,int r,int alpha,u32 c){ if(!im) return; int n=nl; r_part(im,0,0,im->w,im->h,x,y,w,h,r,alpha); if(nl>n) L[n].c0=c; }
static void mark(void){ if(nl<NC){ struct cmd*c=L+nl++; memset(c,0,sizeof *c); c->t=C_END; c->x0=G[gd].x0; c->y0=G[gd].y0; c->x1=G[gd].x1; c->y1=G[gd].y1; } }
static void group(int dx,int dy,int x0,int y0,int x1,int y1,int a,int r){ if(gd>=DEEP-1) return; int k=gd+1; G[k]=G[gd]; G[k].dx+=dx; G[k].dy+=dy; x0=MAX(x0,G[k].x0); y0=MAX(y0,G[k].y0); x1=MIN(x1,G[k].x1); y1=MIN(y1,G[k].y1); if(x1<=x0||y1<=y0||a<=0) x1=x0,y1=y0; G[k].x0=x0; G[k].y0=y0; G[k].x1=x1; G[k].y1=y1; G[k].mark=0; gd=k;
    if((a<255||r)&&x1>x0){ struct cmd*c=L+nl++; memset(c,0,sizeof *c); c->t=C_GROUP; c->a=MIN(a,255); c->r=r; c->cor=ALLC; c->x0=x0; c->y0=y0; c->x1=x1; c->y1=y1; G[k].mark=1; } }
void r_push(int dx,int dy,int a){ group(dx,dy,-9999,-9999,9999,9999,a,0); }
void r_clip(int x,int y,int w,int h,int r){ x+=G[gd].dx; y+=G[gd].dy; r=MIN(r,MIN(w,h)/2); int n=nl; group(0,0,x,y,x+w,y+h,255,r); if(G[gd].mark&&nl>n){ L[n].x=x; L[n].y=y; L[n].w=w; L[n].h=h; } }
void r_pop(void){ if(!gd) return; if(G[gd].mark) mark(); gd--; }
int r_x(void){ return G[gd].dx; } int r_y(void){ return G[gd].dy; }
void r_bounds(int*b){ b[0]=G[gd].x0; b[1]=G[gd].y0; b[2]=G[gd].x1; b[3]=G[gd].y1; }
/* a card whose height is known only after its rows have been drawn */
int r_later(int x,int y,int w,int r,u32 c){ int n=nl; r_rrect(x,y,w,20000,r,ALLC,c); return nl>n?n:-1; }
void r_height(int i,int h){ if(i<0||i>=nl) return; struct cmd*c=L+i; c->h=h; if(c->r>h/2) c->r=h/2; if(c->y1>c->y+h) c->y1=MAX(c->y+h,c->y0); }
/* soft shadow of a rounded card: it lies dy lower and fades out over b pixels to either side of the edge. What the card itself hides is not painted */
void r_shadow(int x,int y,int w,int h,int r,int b,int dy,u32 c){ int q=MIN(MAX(r,b),MIN(w,h)/2); struct cmd*s=put(C_SHADOW,x-b,y+dy-b,w+2*b,h+2*b); if(!s) return; s->r=q; s->a=b; s->c0=c; int k=r*3/10+1; x+=G[gd].dx; y+=G[gd].dy; s->f[0]=x+k; s->f[1]=y+k; s->f[2]=x+w-k; s->f[3]=y+h-k; }
/* one glyph or icon: bitmap with its place */
void r_mask(const struct mask*m,int x,int y,u32 c){ if(!m||!m->b) return; struct cmd*q=put(C_MASK,x+m->ox,y+m->oy,m->w,m->h); if(q){ q->p=m; q->k=m->key; q->c0=c; } }
/* ---- which tile needs what ---- */
static inline u32 hm(u32 h,u32 v){ h=((h>>15|h<<17)^v)*0x9e3779b1u; return h; }
static u32 chash(const struct cmd*c){ const u32*w=(const u32*)c; u32 h=1; for(unsigned i=0;i<sizeof *c/4;i++) if(i!=offsetof(struct cmd,p)/4||c->t==C_IMAGE) h=hm(h,w[i]); return h^h>>13; }
/* coverage of the interior: 1 when the tile lies fully inside, away from round corners */
static int inside(const struct cmd*c,int x0,int y0,int x1,int y1){ if(x0<c->x0||y0<c->y0||x1>c->x1||y1>c->y1) return 0; int r=c->r; if(!r) return 1; if((y0>=c->y+r&&y1<=c->y+c->h-r)||(x0>=c->x+r&&x1<=c->x+c->w-r)) return 1; return 0; }
/* Only for tiles entirely inside the unclipped, non-rounded interior. */
static int opaque(const struct cmd *c){
    if(c->t<=C_RRECT) return (c->c0>>24)==255 && (c->c1>>24)==255;
    if(c->t!=C_IMAGE || c->a!=255) return 0;
    const struct image *im=c->p;
    return im->fmt==IM_RGB || im->fmt==IM_565;
}
static void bins(void){ memset(B,0xff,sizeof B); nn=0; for(int i=0;i<NX*NY;i++){ B[i].h=7; B[i].depth=0; }
    for(int i=0;i<nl;i++){ const struct cmd*c=L+i; u32 h=chash(c); int a=c->x0/TW,b=(c->x1-1)/TW,e=c->y0/TH,f=(c->y1-1)/TH; if(c->x1<=c->x0||c->y1<=c->y0) continue;
        for(int ty=e;ty<=f;ty++) for(int tx=a;tx<=b;tx++){ int t=ty*NX+tx; u32 v=h;
            if(c->t==C_GROUP) B[t].depth++; else if(c->t==C_END) B[t].depth--;
            else if((c->t<=C_RRECT || c->t==C_IMAGE) &&
                    inside(c,tx*TW,ty*TH,tx*TW+TW,ty*TH+TH)){
                if(c->t<=C_RRECT && c->c0==c->c1) v=c->c0*0x85ebca6bu+3;
                if(!B[t].depth && opaque(c)){
                    B[t].head=B[t].tail=0xffff;
                    B[t].h=7;
                }
            }
            if(nn>=NN) return; N[nn].c=i; N[nn].next=0xffff; if(B[t].tail==0xffff) B[t].head=nn; else N[B[t].tail].next=nn; B[t].tail=nn++; B[t].h=hm(B[t].h,v); } } }
/* ---- painting one tile ---- */
static int ox,oy;                                 /* place of the tile */
static inline u32 mix(u32 d,u32 c,u32 a){ u32 z=256-a; return ((((c&0xff00ff)*a+(d&0xff00ff)*z)>>8)&0xff00ff)|((((c&0xff00)*a+(d&0xff00)*z)>>8)&0xff00); }
static inline u32 up(u32 a){ return a+(a>>7); }   /* 0..255 -> 0..256 */
static void span(u32*d,int n,u32 c,u32 a){ if(a>=256){ c&=0xffffff; while(n-->0) *d++=c; return; } if(!a) return; u32 z=256-a,rb=(c&0xff00ff)*a,g=(c&0xff00)*a; while(n-->0){ u32 p=*d; *d++=(((rb+(p&0xff00ff)*z)>>8)&0xff00ff)|(((g+(p&0xff00)*z)>>8)&0xff00); } }
/* coverage 0..255 of the round corner of radius r, x and y counted from the outer corner */
const u8*r_corner(int r){ static struct{ int r; u8*b; } C[24]; static int nc; for(int i=0;i<nc;i++) if(C[i].r==r) return C[i].b; int k=nc<24?nc++:(nc=24,r%24); free(C[k].b); C[k].r=r; u8*b=C[k].b=malloc(r*r); if(!b){ C[k].r=0; return 0; }
    for(int y=0;y<r;y++) for(int x=0;x<r;x++){ float dx=r-x-.5f,dy=r-y-.5f,d=r-__builtin_sqrtf(dx*dx+dy*dy)+.5f; b[y*r+x]=d<=0?0:d>=1?255:(u8)(d*255); } return b; }
/* coverage of a line of a shape at its left and right edge: number of pixels that are not full, and their values */
static const u8*edge(const struct cmd*c,int y,int left,const u8*m){ int r=c->r,j=y-c->y; if(j<r){ if(!(c->cor&(left?TL:TR))) return 0; return m+j*r; } j=c->y+c->h-1-y; if(j<r){ if(!(c->cor&(left?BL:BR))) return 0; return m+j*r; } return 0; }
static inline u32 lerp(u32 a,u32 b,int k,int n){ if(a==b) return a; u32 v=0; for(int s=0;s<32;s+=8){ int p=a>>s&255,q=b>>s&255; v|=(u32)(p+(q-p)*k/n)<<s; } return v; }
static void d_shape(const struct cmd*c){ int x0=MAX(c->x0,ox),x1=MIN(c->x1,ox+TW),y0=MAX(c->y0,oy),y1=MIN(c->y1,oy+TH),r=c->r; const u8*m=r?r_corner(r):0; if(r&&!m) r=0;
    for(int y=y0;y<y1;y++){ u32 k=lerp(c->c0,c->c1,y-c->y,c->h),a=up(k>>24),*d=T[y-oy]-ox; int p=x0,q=x1; const u8*e;
        if(r){ if((e=edge(c,y,1,m))) for(;p<q&&p<c->x+r;p++){ u32 v=up(e[p-c->x])*a>>8; if(v) d[p]=mix(d[p],k,v); } if((e=edge(c,y,0,m))) for(;q>p&&q>c->x+c->w-r;q--){ u32 v=up(e[c->x+c->w-q])*a>>8; if(v) d[q-1]=mix(d[q-1],k,v); } }
        span(d+p,q-p,k,a); } }
static const u8*blur(int r,int b){ static struct{ int r,b; u8*m; } C[6]; static int at; for(int i=0;i<6;i++) if(C[i].m&&C[i].r==r&&C[i].b==b) return C[i].m; int k=at++%6,s=r+b; free(C[k].m); u8*m=C[k].m=malloc(s*s); if(!m) return 0; C[k].r=r; C[k].b=b; for(int y=0;y<s;y++) for(int x=0;x<s;x++){ float dx=s-1-x,dy=s-1-y,d=__builtin_sqrtf(dx*dx+dy*dy)-r+.5f,u=CLAMP((b-d)/(2*b),0,1); m[y*s+x]=(u8)(255*u*u*(3-2*u)+.5f); } return m; }
static void d_shadow(const struct cmd*c){ const u8*m=blur(c->r,c->a); if(!m) return; int s=c->r+c->a,x0=MAX(c->x0,ox),x1=MIN(c->x1,ox+TW),hx0=(int)c->f[0],hx1=(int)c->f[2]; u32 a=up(c->c0>>24),col=c->c0&0xffffff; for(int y=MAX(c->y0,oy);y<MIN(c->y1,oy+TH);y++){ int j=MIN(y-c->y,c->y+c->h-1-y); const u8*l=m+MIN(j,s-1)*s; u32*d=T[y-oy]-ox; int hole=y>=(int)c->f[1]&&y<(int)c->f[3];
        for(int x=x0;x<x1;x++){ if(hole&&x>=hx0&&x<hx1){ x=hx1-1; continue; } int i=MIN(x-c->x,c->x+c->w-1-x); u32 v=l[MIN(i,s-1)]; if(v) d[x]=mix(d[x],col,up(v)*a>>8); } } }
static float turn(float x,float y){ float ax=x<0?-x:x,ay=y<0?-y:y,q=ax<ay?ax/ay:ax>0?ay/ax:0,t=q*(.125f+.0434f*(1-q)); if(ax>ay) t=.25f-t; if(y>0) t=.5f-t; if(x<0) t=1-t; return t; }      /* 0 above, .25 right */
static void d_ring(const struct cmd*c){ float cx=c->x+c->w/2,cy=c->y+c->h/2,r=c->f[0],w=c->f[1]/2,a0=c->f[2],n=c->f[3]-a0; int full=n>=1; float e0x=0,e0y=0,e1x=0,e1y=0; if(!full){ /* round ends */ float t[2]={a0,c->f[3]}; for(int i=0;i<2;i++){ float z=t[i]-(int)t[i]; if(z<0) z+=1; float s,o; { float u=z<.5f?z:z-1; float v=u*6.2831853f; float v2=v*v; s=v*(1-v2/6*(1-v2/20*(1-v2/42*(1-v2/72*(1-v2/110))))); o=1-v2/2*(1-v2/12*(1-v2/30*(1-v2/56*(1-v2/90*(1-v2/132))))); } if(i){ e1x=s*r; e1y=-o*r; } else { e0x=s*r; e0y=-o*r; } } }
    for(int y=MAX(c->y0,oy);y<MIN(c->y1,oy+TH);y++) for(int x=MAX(c->x0,ox);x<MIN(c->x1,ox+TW);x++){ float dx=x+.5f-cx,dy=y+.5f-cy,q=__builtin_sqrtf(dx*dx+dy*dy)-r,d; if(q<0) q=-q; d=w+.5f-q; if(d<=0) continue; if(!full){ float t=turn(dx,dy)-a0; t-=(int)t; if(t<0) t+=1; if(t>n){ float u=dx-e0x,v=dy-e0y,s=__builtin_sqrtf(u*u+v*v); u=dx-e1x; v=dy-e1y; float z=__builtin_sqrtf(u*u+v*v); d=w+.5f-MIN(s,z); if(d<=0) continue; } } if(d>1) d=1; T[y-oy][x-ox]=mix(T[y-oy][x-ox],c->c0,(u32)(up(c->c0>>24)*d)); } }
static void d_mask(const struct cmd*c){ const struct mask*m=c->p; int x0=MAX(c->x0,ox),x1=MIN(c->x1,ox+TW); u32 a=up(c->c0>>24),col=c->c0&0xffffff; for(int y=MAX(c->y0,oy);y<MIN(c->y1,oy+TH);y++){ const u8*s=m->b+(y-c->y)*m->w-c->x; u32*d=T[y-oy]-ox; if(a>=256){ for(int x=x0;x<x1;x++){ u32 v=s[x]; if(v){ if(v==255) d[x]=col; else d[x]=mix(d[x],col,up(v)); } } } else for(int x=x0;x<x1;x++) if(s[x]) d[x]=mix(d[x],col,up(s[x])*a>>8); } }
static inline u32 bil(u32 a,u32 b,u32 c,u32 d,u32 fx,u32 fy){ u32 w3=fx*fy>>4,w1=fx-w3,w2=fy-w3,w0=16-fx-fy+w3; return ((((a&0xff00ff)*w0+(b&0xff00ff)*w1+(c&0xff00ff)*w2+(d&0xff00ff)*w3)>>4)&0xff00ff)|(((a>>8&0xff00ff)*w0+(b>>8&0xff00ff)*w1+(c>>8&0xff00ff)*w2+(d>>8&0xff00ff)*w3)>>4&0xff00ff)<<8; }
/* 16 bit a pixel to 24, by the two bytes */
static u32 hi5[256],lo5[256]; static void tab5(void){ for(int i=0;i<256;i++){ u32 v=i<<8; hi5[i]=(v&0xf800)<<8|(v&0xe000)<<3|(v&0x7e0)<<5|(v&0x600)>>1; v=i; lo5[i]=(v&0x7e0)<<5|(v&31)<<3|(v>>2&7); } }
static void d_image(const struct cmd*c){ const struct image*im=c->p; int x0=MAX(c->x0,ox),x1=MIN(c->x1,ox+TW),r=c->r; const u8*m=r?r_corner(r):0; if(r&&!m) r=0; u32 ga=up(c->a); int one=c->f[2]==1&&c->f[3]==1; int ux=(int)(c->f[2]*65536),uy=(int)(c->f[3]*65536);
    for(int y=MAX(c->y0,oy);y<MIN(c->y1,oy+TH);y++){ u32 tmp[TW],*d=T[y-oy]-ox; int n=x1-x0; const u8*el=r?edge(c,y,1,m):0,*er=r?edge(c,y,0,m):0; int rgb=im->fmt==IM_RGB||im->fmt==IM_565,solid=rgb&&ga>=256&&!el&&!er; u32*row=solid?d+x0:tmp;
        if(one){ int sy=(int)c->f[1]+y-c->y,sx=(int)c->f[0]+x0-c->x; if(im->fmt==IM_565){ const u16*s=(const u16*)im->px+sy*im->stride+sx; if(!hi5[255]) tab5(); for(int i=0;i<n;i++){ u32 v=s[i]; row[i]=hi5[v>>8]|lo5[v&255]; } } else if(im->fmt==IM_A8){ const u8*s=(const u8*)im->px+sy*im->stride+sx; for(int i=0;i<n;i++) row[i]=(u32)s[i]<<24|(c->c0&0xffffff); } else memcpy(row,(const u32*)im->px+sy*im->stride+sx,n*4); }
        else { int fy=(int)(c->f[1]*65536)+(y-c->y)*uy+uy/2-32768; if(fy<0) fy=0; int y_=fy>>16,yn=y_+1; u32 wy=fy>>12&15; if(y_>=im->h-1) y_=yn=im->h-1; int fx=(int)(c->f[0]*65536)+(x0-c->x)*ux+ux/2-32768;
            if(im->fmt==IM_A8){ const u8*p=(const u8*)im->px+y_*im->stride,*q=(const u8*)im->px+yn*im->stride; for(int i=0;i<n;i++,fx+=ux){ int f=fx<0?0:fx,a=f>>16,b=a+1; u32 wx=f>>12&15; if(a>=im->w-1) a=b=im->w-1; u32 v=((p[a]*(16-wx)+p[b]*wx)*(16-wy)+(q[a]*(16-wx)+q[b]*wx)*wy)>>8; row[i]=v<<24|(c->c0&0xffffff); } }
            else if(im->fmt==IM_565&&c->cor&16){ if(!hi5[255]) tab5(); const u16*p=(const u16*)im->px+(wy>7?yn:y_)*im->stride; fx+=32768; for(int i=0;i<n;i++,fx+=ux){ int a=fx>>16; u32 v=p[a>=im->w?im->w-1:a]; row[i]=hi5[v>>8]|lo5[v&255]; } }
            else if(im->fmt==IM_565){ if(!hi5[255]) tab5(); const u16*p=(const u16*)im->px+y_*im->stride,*q=(const u16*)im->px+yn*im->stride; int la=-1; u32 pa=0,pb=0,qa=0,qb=0;
#define X5(v) (hi5[(v)>>8]|lo5[(v)&255])
                for(int i=0;i<n;i++,fx+=ux){ int f=fx<0?0:fx,a=f>>16,b=a+1; u32 wx=f>>12&15; if(a>=im->w-1) a=b=im->w-1; if(a!=la){ if(a==la+1&&la>=0&&b!=a){ pa=pb; qa=qb; } else { pa=X5(p[a]); qa=X5(q[a]); } pb=X5(p[b]); qb=X5(q[b]); la=a; } row[i]=bil(pa,pb,qa,qb,wx,wy); } }
            else { const u32*p=(const u32*)im->px+y_*im->stride,*q=(const u32*)im->px+yn*im->stride; for(int i=0;i<n;i++,fx+=ux){ int f=fx<0?0:fx,a=f>>16,b=a+1; u32 wx=f>>12&15; if(a>=im->w-1) a=b=im->w-1; row[i]=bil(p[a],p[b],q[a],q[b],wx,wy); } } }
        if(solid) continue; if(rgb&&!el&&!er){ u32 z=256-ga; for(int i=0;i<n;i++){ u32 p=d[x0+i],q=row[i]; d[x0+i]=((((q&0xff00ff)*ga+(p&0xff00ff)*z)>>8)&0xff00ff)|((((q&0xff00)*ga+(p&0xff00)*z)>>8)&0xff00); } continue; }
        for(int i=0;i<n;i++){ int x=x0+i; u32 a=rgb?256:up(row[i]>>24); a=a*ga>>8; int k=x-c->x; if(el&&k<r) a=a*up(el[k])>>8; k=c->x+c->w-1-x; if(er&&k<r) a=a*up(er[k])>>8; if(a>=256) d[x]=row[i]&0xffffff; else if(a) d[x]=mix(d[x],row[i],a); } } }
static void d_end(const struct cmd*g,int k){ u32 a=up(g->a); int r=g->r; const u8*m=r?r_corner(r):0; for(int y=0;y<TH;y++){ int Y=y+oy; if(Y<g->y0||Y>=g->y1) continue; int x0=MAX(g->x0,ox),x1=MIN(g->x1,ox+TW); u32*d=T[y]-ox,*b=K[k][y]-ox; const u8*el=m?edge(g,Y,1,m):0,*er=m?edge(g,Y,0,m):0; if(a>=256&&!el&&!er) continue;
        for(int x=x0;x<x1;x++){ u32 v=a; int i=x-g->x; if(el&&i<r) v=v*up(el[i])>>8; i=g->x+g->w-1-x; if(er&&i<r) v=v*up(er[i])>>8; if(v<256) d[x]=mix(b[x],d[x],v); } } }
static void paint(int t){ ox=t%NX*TW; oy=t/NX*TH; const struct cmd*g[4]; int k=0,over=0; int first=1; for(int i=B[t].head;i!=0xffff;i=N[i].next){ const struct cmd*c=L+N[i].c;
        if(first){ first=0; if(!(opaque(c)&&inside(c,ox,oy,ox+TW,oy+TH))) memset(T,0,sizeof T); }
        PTY switch(c->t){ case C_RECT: case C_RRECT: d_shape(c); break; case C_RING: d_ring(c); break; case C_IMAGE: d_image(c); break; case C_MASK: d_mask(c); break; case C_SHADOW: d_shadow(c); break;
            case C_GROUP: if(k<4){ memcpy(K[k],T,sizeof T); g[k++]=c; } else over++; break; case C_END: if(over) over--; else if(k) k--,d_end(g[k],k); break; } PTZ } if(first) memset(T,0,sizeof T); }
/* to the panel: it is mounted turned by 90 degrees, a line of its memory is a column of the picture, the right-most first */
static void send(u32*fb,int b,int t){
    int valid=valid_runs[b][t];
    valid_runs[b][t]=1;
     for(int x=0;x<TW;x++){ int col=SW-1-ox-x; volatile u32*d=(volatile u32*)fb+(long)SH*col+oy; u32*H=seen[b][col]+(oy>>3); for(int y=0;y<TH;y+=8,d+=8,H++){ u32 a=T[y][x],c=T[y+1][x],e=T[y+2][x],f=T[y+3][x],g=T[y+4][x],i=T[y+5][x],j=T[y+6][x],l=T[y+7][x],v=hm(hm(hm(hm(hm(hm(hm(hm(1,a),c),e),f),g),i),j),l); v+=!v; if(valid && *H==v) continue; *H=v; PN2 if(scr_q) LINE_(d);
            const u32 o=0xff000000; d[0]=a|o; d[1]=c|o; d[2]=e|o; d[3]=f|o; d[4]=g|o; d[5]=i|o; d[6]=j|o; d[7]=l|o; } } }
void r_forget(void){ memset(shown,0,sizeof shown); memset(valid_runs,0,sizeof valid_runs); }
#ifdef PROF
void r_prof(void){ if(!pn[0]) return; dprintf(2,"PROF frames %u: draw %u bins %u paint %u send %u flip %u us; tiles %u runs %u cmds %u\n",pn[0],p_last/pn[0],pt[0]/pn[0],pt[1]/pn[0],pt[2]/pn[0],pt[3]/pn[0],pn[1]/pn[0],pn[2]/pn[0],pn[3]/pn[0]); for(int i=0;i<10;i++) if(pyn[i]) dprintf(2,"PROF   type %d: %u us %u\n",i,py[i]/pn[0],pyn[i]/pn[0]); memset(py,0,sizeof py); memset(pyn,0,sizeof pyn); p_last=0; memset(pt,0,sizeof pt); memset(pn,0,sizeof pn); }
u32 r_t0; 
#define PT(k,x) { u32 q_=usnow(); x; pt[k]+=usnow()-q_; }
#else
#define PT(k,x) x;
#endif
int r_end(void){ while(gd) r_pop();
#ifdef PROF
 p_last+=usnow()-r_t0; pn[0]++; pn[3]+=nl; if(pn[0]>=150) r_prof();
#endif
 PT(0,bins()) int f=scr_front(),same=f>=0; for(int t=0;t<NX*NY;t++) if(!B[t].h) B[t].h=1; if(same) for(int t=0;t<NX*NY&&same;t++) same=shown[f][t]==B[t].h; r_drawn=0; if(same) return 0;
    int b; u32*fb; if(!scr_begin(&b,&fb)) return 0; { int n=0; for(int t=0;t<NX*NY;t++) n+=shown[b][t]!=B[t].h; if(n>=32) fb=scr_quick(b,fb); } for(int t=0;t<NX*NY;t++) if(shown[b][t]!=B[t].h){ PT(1,paint(t)) PT(2,send(fb,b,t)) shown[b][t]=B[t].h; r_drawn++; }
#ifdef PROF
 pn[1]+=r_drawn;
#endif
 PT(3,scr_flip()) return 1; }
/* a picture of a display list for the movements of pages (movie.c): turned like the memory of the panel, with the check sums of its tiles */
struct pic*r_pic(void(*draw)(void)){ struct pic*q=malloc(sizeof *q); char*m=malloc(SW*SH*4+32); if(!q||!m){ free(q); free(m); return 0; } u32*p=(u32*)(((unsigned long)m+31)&~31ul); q->base=m; r_begin(); draw(); while(gd) r_pop(); bins();
    for(int t=0;t<NX*NY;t++){ paint(t); q->h[t]=B[t].h?B[t].h:1; for(int x=0;x<TW;x++){ u32*d=p+(long)SH*(SW-1-ox-x)+oy; for(int y=0;y<TH;y+=4){ if(!(y&4)) LINE_(d+y); d[y]=T[y][x]|0xff000000; d[y+1]=T[y+1][x]|0xff000000; d[y+2]=T[y+2][x]|0xff000000; d[y+3]=T[y+3][x]|0xff000000; } } } q->px=p; return q; }
/* what draw() shows in the first row of tiles and in the last three, over a ground of one colour: o has 4 * TH lines of SW */
void r_strips(void(*draw)(void),u32 bg,u32*o){ r_begin(); r_rect(0,0,SW,SH,bg); draw(); while(gd) r_pop(); bins(); for(int k=0;k<4;k++) for(int i=0;i<NX;i++){ paint(k?NX*(NY-4+k)+i:i); for(int y=0;y<TH;y++) memcpy(o+(k*TH+y)*SW+i*TW,T[y],TW*4); } }
void r_known_mid(int b,const struct pic*q,int low){ r_known(b,q); for(int i=0;i<NX;i++){ shown[b&1][i]=0; for(int k=1;k<=low;k++) shown[b&1][NX*(NY-k)+i]=0; } }      /* except for the first row and the "low" last ones */
void r_picfree(struct pic*q){ if(q){ free(q->base); free(q); } }
int r_holds(int b,const struct pic*q){ return !memcmp(shown[b&1],q->h,sizeof q->h); }
void r_known(int b,const struct pic*q){ if(q) memcpy(shown[b&1],q->h,sizeof q->h); else memset(shown[b&1],0,sizeof shown[0]); memset(valid_runs[b&1],0,sizeof valid_runs[0]); }
