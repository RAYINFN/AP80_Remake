/* Movements of whole pages. While one runs there is no display list: the two pictures, taken once at the beginning, lie in memory turned the way the panel
 * wants them (360 lines of 480 pixels, the right-most column first), and every frame is put together from them straight in the screen buffer, line by line.
 * Only what differs from the picture that the same buffer held two frames ago is written: the memory is what takes the time on this machine. */
#include "ui.h"
#include "movie.h"
#define PF(p) __builtin_prefetch(p)
#define LN(p,x) ((p)+480L*(359-(x)))
static inline u32 dm(u32 p,u32 m){ return (((p&0xff00ff)*m>>8)&0xff00ff)|(((p&0xff00)*m>>8)&0xff00)|0xff000000; }
static inline u32 mx(u32 p,u32 q,u32 a){ u32 r=p&0xff00ff,g=p&0xff00; return ((r+(((q&0xff00ff)-r)*a>>8))&0xff00ff)|((g+(((q&0xff00)-g)*a>>8))&0xff00)|0xff000000; }
/* o is the screen: its lines of 32 bytes are written whole, see gfx.h */
#define AL(d) ((unsigned long)(d)&31)
#define PL(d) if(scr_q) LINE_(d)
static void cp(u32*d,const u32*s,int n){ if(n<=0) return; for(;n&&AL(d);n--) *d++=*s++; for(;n>=8;n-=8,d+=8,s+=8){ PF(s+32); PL(d); u32 a=s[0],b=s[1],c=s[2],e=s[3],f=s[4],g=s[5],h=s[6],i=s[7]; d[0]=a; d[1]=b; d[2]=c; d[3]=e; d[4]=f; d[5]=g; d[6]=h; d[7]=i; } while(n-->0) *d++=*s++; }
static void dl(u32*d,const u32*s,int n,u32 m){ if(m>=256){ cp(d,s,n); return; } for(;n>0&&AL(d);n--) *d++=dm(*s++,m); for(;n>=8;n-=8,d+=8,s+=8){ PF(s+32); PL(d); for(int i=0;i<8;i+=4){ u32 a=s[i],b=s[i+1],c=s[i+2],e=s[i+3]; d[i]=dm(a,m); d[i+1]=dm(b,m); d[i+2]=dm(c,m); d[i+3]=dm(e,m); } } for(;n>0;n--) *d++=dm(*s++,m); }
static void ml(u32*d,const u32*p,const u32*q,int n,u32 a){ if(a>=256){ cp(d,q,n); return; } if(!a){ cp(d,p,n); return; } int fresh=scr_q&&d!=q&&d!=p; for(;n>0&&AL(d);n--) *d++=mx(*p++,*q++,a); for(;n>=8;n-=8,d+=8,p+=8,q+=8){ PF(p+24); PF(q+24); if(fresh) LINE_(d); for(int i=0;i<8;i+=2){ u32 x=p[i],y=q[i],z=p[i+1],w=q[i+1]; d[i]=mx(x,y,a); d[i+1]=mx(z,w,a); } } for(;n>0;n--) *d++=mx(*p++,*q++,a); }
/* column u (16.16) of a picture, n pixels from v on in steps of dv */
static void sc(u32*d,const u32*p,int u,int v,int dv,int n){ int x=u>>16; if(x>359) x=359; if(x<0) x=0; const u32*s=LN(p,x); if(dv==65536){ cp(d,s+(v>>16),n); return; } for(;n>0&&AL(d);n--,v+=dv) *d++=s[v>>16]; for(;n>=4;n-=4,d+=4){ if(!AL(d)&&n>=8) PL(d); u32 a=s[v>>16]; v+=dv; u32 b=s[v>>16]; v+=dv; u32 c=s[v>>16]; v+=dv; u32 e=s[v>>16]; v+=dv; d[0]=a; d[1]=b; d[2]=c; d[3]=e; } for(;n>0;n--,v+=dv) *d++=s[v>>16]; }
static struct pic*PA,*PB; static int kind,on_,prio,lo,odd; static float F[4]; static u32 lnA[480],lnB[480];
static struct{ int lv; struct{ s16 a,b; } k[360]; } W[2];      /* what each buffer holds: PA at brightness lv except for the lines a..b-1 of every column */
static int last,slow,held,still,bad; static u32 fr;
int mv_on(void){ return on_; }
/* The fixed parts: a list of points, colour and what is left of the ground. Found out by drawing them once over black and once over white. The rows they lie in are made anew for each frame */
#define FT 26
#define FB 466
static struct fx{ u32 at,c; u16 k; }*fx; static int nfx; static void(*fixd)(void); void mv_fixed(void(*d)(void)){ fixd=d; }
static void fix_make(void){ free(fx); fx=0; nfx=0; void(*d)(void)=fixd; fixd=0; if(!d) return; u32*a=malloc(2*2*32*360*4); if(!a) return; u32*b=a+2*32*360; r_strips(d,0xff000000,a); r_strips(d,0xffffffff,b); for(int go=0;go<2;go++){ int n=0; for(int x=0;x<360;x++) for(int y=0;y<64;y++){ int Y=y<32?y:448+y-32; if(Y>=FT&&Y<FB) continue; u32 p=a[y*360+x]&0xffffff,q=b[y*360+x]&0xffffff; if(!p&&q==0xffffff) continue; if(go){ int l=0; for(int k=0;k<24;k+=8) l=MAX(l,(int)(q>>k&255)-(int)(p>>k&255)); fx[n]=(struct fx){480*(359-x)+Y,p,l+(l>>7)}; } n++; } if(!go){ if(!n||!(fx=malloc(n*sizeof*fx))) break; } else nfx=n; } free(a); }
static void fix_put(u32*o){ for(const struct fx*f=fx,*e=fx+nfx;f<e;f++){ u32 g=o[f->at]; o[f->at]=(f->k?((((g&0xff00ff)*f->k>>8)&0xff00ff)|(((g&0xff00)*f->k>>8)&0xff00))+f->c:f->c)|0xff000000; } }
/* column c of PA except for the rows t0..t1-1, which something else covers */
static void ground(u32*o,int b,int c,int t0,int t1,int dk){ u32*d=LN(o,c); const u32*s=LN(PA->px,c); int a0=W[b].k[c].a,a1=W[b].k[c].b; if(W[b].lv!=dk){ a0=0; a1=480; } if(t1<=t0) t0=t1=0; if(a0<t0){ int e=MIN(a1,t0); dl(d+a0,s+a0,e-a0,dk); } if(a1>t1){ int e=MAX(a0,t1); dl(d+e,s+e,a1-e,dk); } W[b].k[c].a=t0; W[b].k[c].b=t1; if(nfx){ int e=t1>t0?MIN(t0,FT):FT,z=t1>t0?MAX(t1,FB):FB; dl(d,s,e,dk); dl(d+z,s+z,480-z,dk); } }
/* round corners: rows of column i of w that are not covered (up to *k0) or covered in part (up to *k1) at either end; the values lie in cv[r*row] */
static const u8*inset(int i,int w,int r,int*k0,int*k1){ int q=i<w-1-i?i:w-1-i; *k0=*k1=0; const u8*m; if(q>=r||!(m=r_corner(r))) return 0; m+=q; int k=0; while(k<r&&!m[k*r]) k++; *k0=k; while(k<r&&m[k*r]<255) k++; *k1=k; return m; }
static void d_sheet(u32*o,int b,float t){ int off=(int)(480*(1-t)+.5f),dk=256-(lo?0:(int)(t*5+.5f)*24),r=MIN(26,off); if(r<0) r=0; for(int c=359;c>=0;c--){ int k0,k1; const u8*m=inset(c,360,r,&k0,&k1); int t0=MIN(off+k0,480); ground(o,b,c,t0,480,dk); u32*d=LN(o,c)+off; const u32*s=LN(PB->px,c),*g=LN(PA->px,c)+off; for(int k=k0;k<k1&&off+k<480;k++) d[k]=mx(dm(g[k],dk),s[k],m[k*r]); cp(d+k1,s+k1,480-off-k1); } W[b].lv=dk; }
static void d_push(u32*o,int b,float t){ int x=(int)(360*(1-t)+.5f),s=(int)(100*t),dk=256-(int)(t*5+.5f)*16; for(int c=359;c>=0;c--){ u32*d=LN(o,c); if(c>=x){ cp(d,LN(PB->px,c-x),480); continue; } int q=x-c; dl(d,LN(PA->px,c+s),480,q<10?dk*(206+5*q)>>8:dk); } W[b].lv=-1; }
static void d_zoom(u32*o,int b,float t){ float x=F[0]*(1-t),y=F[1]*(1-t),w=F[2]+(360-F[2])*t,h=F[3]+(480-F[3])*t; int r=(int)((1-t*t*t)*27+.5f); int X=(int)(x+.5f),Y=(int)(y+.5f),w_=(int)(x+w+.5f)-X,h_=(int)(y+h+.5f)-Y; if(X+w_>360) w_=360-X; if(Y+h_>480) h_=480-Y;
    int dk=256-(lo?0:(int)(t*5+.5f)*22),ca=(int)(CLAMP((t-.04f)/.3f,0,1)*256),du=360*65536/w_,dv=480*65536/h_,iu=(int)(F[2]*65536)/w_,iv=(int)(F[3]*65536)/h_;
    for(int c=359;c>=0;c--){ int i=c-X; if(i<0||i>=w_){ ground(o,b,c,0,0,dk); continue; } int k,k1; const u8*m=inset(i,w_,r,&k,&k1); int t0=Y+k,n=h_-2*k; ground(o,b,c,t0,t0+n,dk); if(n<=0) continue; u32*d=LN(o,c)+t0;
        if(ca>=256&&!m){ sc(d,PB->px,i*du+(dv==65536?0:du/2),dv==65536?0:dv/2,dv,n); continue; }
        if(ca) sc(lnB,PB->px,i*du+du/2,k*dv+dv/2,dv,n); if(ca<256){ sc(lnA,PA->px,((int)F[0]<<16)+i*iu,((int)F[1]<<16)+k*iv,iv,n); if(ca) ml(lnB,lnA,lnB,n,ca); } u32*s=ca?lnB:lnA; const u32*g=LN(PA->px,c)+t0;
        for(int j=k;j<k1&&j-k<n/2;j++){ int e=n-1-(j-k),v=m[j*r]; s[j-k]=mx(dm(g[j-k],dk),s[j-k],v); s[e]=mx(dm(g[e],dk),s[e],v); } cp(d,s,n); } W[b].lv=dk; }
static struct{ int x,y,w,h,r,ca,dk; } Q;
static void d_card(u32*o,int b){ int X=Q.x,Y=Q.y,w_=Q.w,h_=Q.h,du=360*65536/w_,dv=480*65536/h_,iu=(int)(F[2]*65536)/w_,iv=(int)(F[3]*65536)/h_,ca=Q.ca,dk=Q.dk;
    for(int c=359;c>=0;c--){ int i=c-X; if(i<0||i>=w_){ ground(o,b,c,0,0,dk); continue; } int k,k1; const u8*m=inset(i,w_,Q.r,&k,&k1); int t0=Y+k,n=h_-2*k,a=MAX(t0,0),e=MIN(t0+n,480); if(n<=0||e<=a){ ground(o,b,c,0,0,dk); continue; } ground(o,b,c,a,e,dk);
        if(ca>=256&&!m&&a==t0&&e==t0+n){ sc(LN(o,c)+t0,PB->px,i*du+(dv==65536?0:du/2),dv==65536?0:dv/2,dv,n); continue; }
        if(ca) sc(lnB,PB->px,i*du+du/2,k*dv+dv/2,dv,n); if(ca<256){ sc(lnA,PA->px,((int)F[0]<<16)+i*iu,((int)F[1]<<16)+k*iv,iv,n); if(ca) ml(lnB,lnA,lnB,n,ca); } u32*s=ca?lnB:lnA; const u32*g=LN(PA->px,c);
        for(int j=k;j<k1&&j-k<n/2;j++){ int z=n-1-(j-k),v=m[j*Q.r],y0=t0+j-k,y1=t0+z; if(y0>=0&&y0<480) s[j-k]=mx(dm(g[y0],dk),s[j-k],v); if(y1>=0&&y1<480) s[z]=mx(dm(g[y1],dk),s[z],v); } cp(LN(o,c)+a,s+(a-t0),e-a); } W[b].lv=dk; }
/* the cheap way: two frames in a row, one for each buffer, get the same step and every other column */
/* unlocking: what goes away also moves up a little; its lowest line is repeated for what it leaves free */
static void d_fade(u32*o,int b,int a){ int f=lo&&W[b].lv>=0,s=kind==MV_FADE&&!lo?a*56/256:0; for(int c=359;c>=0;c--){ if(f&&((c^odd)&1)) continue; u32*d=LN(o,c); const u32*p=LN(PA->px,c),*q=LN(PB->px,c); if(!s){ ml(d,p,q,480,a); continue; } ml(d,p,q,24,a); ml(d+24,p+24+s,q+24,456-s,a); u32 e=p[479]; for(int y=480-s;y<480;y++) d[y]=mx(e,q[y],a); } W[b].lv=a; }
int mv_start(int k,void(*a)(void),void(*b)(void),const float*from){ mv_stop(-1); PA=r_pic(a); PB=PA?r_pic(b):0; if(!PB){ r_picfree(PA); PA=0; fixd=0; return 0; } fix_make(); kind=k; on_=1; last=-1; held=still=bad=0; fr=0; if(from) memcpy(F,from,sizeof F); memset(W,0,sizeof W); for(int i=0;i<2;i++) W[i].lv=r_holds(i,PA)?256:-1; lo=slow>>k&1; prio=20-(int)S3(4096,0,0,0); S3(4097,0,0,prio-6); return 1; }
/* one frame; 0: looks like the one before */
int mv_frame(float t){ if(!on_) return 0; t=CLAMP(t,0,1); int sig=kind>=MV_FADE?(int)(t*64+.5f):(int)(t*4096);
    if(kind>=MV_FADE&&lo){ if(still>=4) fr=0; else if(fr&1) sig=held; if(sig==last){ if(still>=4) return 0; still++; } else still=1; if(!(fr&1)) odd^=1; if(still<4) ui_dirty(); } else if(sig==last) return 0;
    int b; u32*o; if(!scr_begin(&b,&o)) return 0; o=scr_quick(b,o); u32 t0=usnow(); held=last=sig; fr++; switch(kind){ case MV_SHEET: d_sheet(o,b,t); break; case MV_PUSH: d_push(o,b,t); break; case MV_ZOOM: d_zoom(o,b,t); break; default: d_fade(o,b,sig*4); } if(nfx) fix_put(o); r_known(b,0);
    int us=(int)(usnow()-t0); if(us>(kind>=MV_FADE?12500:14500)){ if(++bad>=3&&!lo){ slow|=1<<kind; lo=1; still=0; } } else if(bad) bad--;
#ifdef PROF
    extern int dprintf(int,const char*,...); static u32 n,sum,top; n++; sum+=us; if((u32)us>top) top=us; if(n>=40){ dprintf(2,"MOVIE %d: %u us, worst %u\n",kind,sum/n,top); n=sum=top=0; }
#endif
    scr_flip(); return 1; }
const struct pic*mv_pic(int i){ return on_?i?PB:PA:0; } void mv_from(const float*f){ memcpy(F,f,sizeof F); }
int mv_card(float x,float y,float w,float h,int r,int ca,int dk){ if(!on_) return 0; int X=(int)(x+400.5f)-400,Y=(int)(y+600.5f)-600; Q.w=CLAMP((int)(w+.5f),8,360); Q.h=CLAMP((int)(h+.5f),8,480); Q.x=X; Q.y=Y; Q.r=MIN(r,MIN(Q.w,Q.h)/2-1); Q.ca=CLAMP(ca,0,256); Q.dk=CLAMP(dk,0,256); int sig=(int)(((((((u32)X*367+Y)*487+Q.w)*367+Q.h)*61+Q.r)*257+Q.ca)*257+Q.dk)&0x7fffffff; if(sig==last) return 0;
    int b; u32*o; if(!scr_begin(&b,&o)) return 0; o=scr_quick(b,o); last=sig; d_card(o,b); if(nfx) fix_put(o); r_known(b,0); scr_flip(); return 1; }
/* end 0, 1: the movement has arrived at the first, second picture: both buffers get it, and the renderer knows that it is there. -1: cut short */
void mv_stop(int end){ if(!on_) return; on_=0; if(end<0) r_forget(); else { struct pic*p=end?PB:PA; for(int i=0;i<2;i++){ int b; u32*o; if(!scr_begin(&b,&o)) break; o=scr_quick(b,o); cp(o,p->px,360*480); if(nfx){ fix_put(o); r_known_mid(b,p); } else r_known(b,p); scr_flip(); } } nfx=0; r_picfree(PA); r_picfree(PB); PA=PB=0; S3(4097,0,0,prio); }
