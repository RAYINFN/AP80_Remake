/* Movements of whole pages. While one runs there is no display list: the two pictures, taken once at the beginning, lie in memory turned the way the panel
 * wants them (360 lines of 480 pixels, the right-most column first), and every frame is put together from them straight in the screen buffer, line by line.
 * Only what differs from the picture that the same buffer held two frames ago is written: the memory is what takes the time on this machine. */
#include "ui.h"
#include "movie.h"
#include "motion.h"
#include "sys.h"
#include "song.h"
#define PF(p) __builtin_prefetch(p)
#define LN(p,x) ((p)+480L*(359-(x)))
static inline u32 dm(u32 p,u32 m){ return (((p&0xff00ff)*m>>8)&0xff00ff)|(((p&0xff00)*m>>8)&0xff00)|0xff000000; }
static inline u32 mx(u32 p,u32 q,u32 a){ u32 r=p&0xff00ff,g=p&0xff00; return ((r+(((q&0xff00ff)-r)*a>>8))&0xff00ff)|((g+(((q&0xff00)-g)*a>>8))&0xff00)|0xff000000; }
/* o is the screen: its lines of 32 bytes are written whole, see gfx.h */
#define AL(d) ((unsigned long)(d)&31)
#define PL(d) if(scr_q) LINE_(d)
static void cp(u32*d,const u32*s,int n){ if(n<=0) return; for(;n&&AL(d);n--) *d++=*s++; for(;n>=8;n-=8,d+=8,s+=8){ PF(s+32); PL(d); u32 a=s[0],b=s[1],c=s[2],e=s[3],f=s[4],g=s[5],h=s[6],i=s[7]; d[0]=a; d[1]=b; d[2]=c; d[3]=e; d[4]=f; d[5]=g; d[6]=h; d[7]=i; } while(n-->0) *d++=*s++; }
static void dl(u32*d,const u32*s,int n,u32 m){ if(m>=256){ cp(d,s,n); return; } for(;n>0&&AL(d);n--) *d++=dm(*s++,m); for(;n>=8;n-=8,d+=8,s+=8){ PF(s+32); PL(d); for(int i=0;i<8;i+=4){ u32 a=s[i],b=s[i+1],c=s[i+2],e=s[i+3]; d[i]=dm(a,m); d[i+1]=dm(b,m); d[i+2]=dm(c,m); d[i+3]=dm(e,m); } } for(;n>0;n--) *d++=dm(*s++,m); }
static void ml(u32*d,const u32*p,const u32*q,int n,u32 a){ if(a>=256){ cp(d,q,n); return; } if(!a){ cp(d,p,n); return; } /* Packed, exact floor average for the midpoint of a crossfade.
     * Source pixels can alias the destination. */
    if(a==128){
        for(int i=0;i<n;i++){
            u32 x=p[i], y=q[i];
            d[i]=0xff000000u | ((x&y) + (((x^y)&0xfefefeu)>>1));
        }
        return;
    }
    int fresh=scr_q&&d!=q&&d!=p; for(;n>0&&AL(d);n--) *d++=mx(*p++,*q++,a); for(;n>=8;n-=8,d+=8,p+=8,q+=8){ PF(p+24); PF(q+24); if(fresh) LINE_(d); for(int i=0;i<8;i+=2){ u32 x=p[i],y=q[i],z=p[i+1],w=q[i+1]; d[i]=mx(x,y,a); d[i+1]=mx(z,w,a); } } for(;n>0;n--) *d++=mx(*p++,*q++,a); }
/* column u (16.16) of a picture, n pixels from v on in steps of dv */
static void sc(u32*d,const u32*p,int u,int v,int dv,int n){ int x=u>>16; if(x>359) x=359; if(x<0) x=0; const u32*s=LN(p,x); if(dv==65536){ cp(d,s+(v>>16),n); return; } for(;n>0&&AL(d);n--,v+=dv) *d++=s[v>>16]; /* One complete cache line per iteration. */
    for(;n>=8;n-=8,d+=8){
        PL(d);
        for(int i=0;i<8;i+=4){
            u32 a=s[v>>16]; v+=dv;
            u32 b=s[v>>16]; v+=dv;
            u32 c=s[v>>16]; v+=dv;
            u32 e=s[v>>16]; v+=dv;
            d[i]=a; d[i+1]=b; d[i+2]=c; d[i+3]=e;
        }
    }
    for(;n>0;n--,v+=dv) *d++=s[v>>16]; }
static int last; static struct pic*PA,*PB,*PC; static int lvl; static int kind,on_,prio,lo,odd; static float F[4]; static u32 lnA[480],lnB[480];
static struct{ int lv; struct{ s16 a,b; } k[360]; } W[2];      /* what each buffer holds: PA at brightness lv except for the lines a..b-1 of every column */
static int slow,held,still,bad; static u32 fr;
int mv_on(void){ return on_; }
/* The fixed parts: a list of points, colour and what is left of the ground. Found out by drawing them once over black and once over white. The rows they lie in are made anew for each frame */
#define FT 26
#define FB 466
#define FC 384
static struct fx{ u32 at,c; u16 k,y; }*fx; static int nfx,fmid,fbot=FB,fdy; static void(*fixd)(void); void mv_fixed(void(*d)(void)){ fixd=d; } void mv_shift(int dy){ dy=MAX(dy,-34); if(dy!=fdy){ fdy=dy; if(fmid) last=-1; } }
static void fix_make(void){ free(fx); fx=0; nfx=fmid=fdy=0; fbot=FB; void(*d)(void)=fixd; fixd=0; if(!d) return; u32*a=malloc(2*4*32*360*4); if(!a) return; u32*b=a+4*32*360; r_strips(d,0xff000000,a); r_strips(d,0xffffffff,b); for(int go=0;go<2;go++){ int n=0; for(int x=0;x<360;x++) for(int y=0;y<128;y++){ int Y=y<32?y:FC+y-32; if(Y>=FT&&Y<FC) continue; u32 p=a[y*360+x]&0xffffff,q=b[y*360+x]&0xffffff; if(!p&&q==0xffffff) continue; if(go){ int l=0; for(int k=0;k<24;k+=8) l=MAX(l,(int)(q>>k&255)-(int)(p>>k&255)); fx[n]=(struct fx){480*(359-x)+Y,p,l+(l>>7),Y}; } else if(Y>=FC&&Y<FB) fmid=1; n++; } if(!go){ if(!n||!(fx=malloc(n*sizeof*fx))){ fmid=0; break; } } else nfx=n; } free(a); if(fmid) fbot=FC-36; }
static void fix_put(u32*o){ for(const struct fx*f=fx,*e=fx+nfx;f<e;f++){ u32 at=f->at; if(f->y>=FC&&f->y<FB&&fdy){ if(f->y+fdy>=480) continue; at+=fdy; } u32 g=o[at]; o[at]=(f->k?((((g&0xff00ff)*f->k>>8)&0xff00ff)|(((g&0xff00)*f->k>>8)&0xff00))+f->c:f->c)|0xff000000; } }
/* column c of PA except for the rows t0..t1-1, which something else covers */
static void movie_ground(u32*o,int b,int c,int t0,int t1,int dk){ u32*d=LN(o,c); const u32*s=LN(PA->px,c); int a0=W[b].k[c].a,a1=W[b].k[c].b; if(W[b].lv!=dk){ a0=0; a1=480; } if(t1<=t0) t0=t1=0; if(a0<t0){ int e=MIN(a1,t0); dl(d+a0,s+a0,e-a0,dk); } if(a1>t1){ int e=MAX(a0,t1); dl(d+e,s+e,a1-e,dk); } W[b].k[c].a=t0; W[b].k[c].b=t1; if(nfx){ int e=t1>t0?MIN(t0,FT):FT,z=t1>t0?MAX(t1,fbot):fbot; dl(d,s,e,dk); dl(d+z,s+z,480-z,dk); } }
/* round corners: rows of column i of w that are not covered (up to *k0) or covered in part (up to *k1) at either end; the values lie in cv[r*row] */
static const u8*inset(int i,int w,int r,int*k0,int*k1){ int q=i<w-1-i?i:w-1-i; *k0=*k1=0; const u8*m; if(q>=r||!(m=r_corner(r))) return 0; m+=q; int k=0; while(k<r&&!m[k*r]) k++; *k0=k; while(k<r&&m[k*r]<255) k++; *k1=k; return m; }
static void d_sheet(u32*o,int b,int sig){ int off=sig&511,dk=256-(sig>>9)*24,r=MIN(26,off); if(r<0) r=0; for(int c=359;c>=0;c--){ int k0,k1; const u8*m=inset(c,360,r,&k0,&k1); int t0=MIN(off+k0,480); movie_ground(o,b,c,t0,480,dk); u32*d=LN(o,c)+off; const u32*s=LN(PB->px,c),*g=LN(PA->px,c)+off; for(int k=k0;k<k1&&off+k<480;k++) d[k]=mx(dm(g[k],dk),s[k],m[k*r]); cp(d+k1,s+k1,480-off-k1); } W[b].lv=dk; }
static void d_push(u32*o,int b,int sig){
    int x=sig&511, shift=(sig>>9)&127, dk=256-(sig>>16)*16;
    /* Columns are contiguous in reverse order. Only the leading shadow
     * varies by column, so copy and dim the two large spans in bulk. */
    cp(o,PB->px+480*x,480*(360-x));
    int c=x-1;
    for(;c>=0 && x-c<10;c--)
        dl(LN(o,c),LN(PA->px,c+shift),480,dk*(206+5*(x-c))>>8);
    if(c>=0) dl(LN(o,c),LN(PA->px,c+shift),480*(c+1),dk);
    W[b].lv=-1;
}
/* Compare all rounded geometry and blend values, including the late
 * radius changes. Remember a pose only after acquiring a buffer. */
struct pose { int x,y,w,h,r,ca,dk,own; };
static struct pose Q,previous;
static struct pose zoom_pose(float t){
    float x=F[0]*(1-t), y=F[1]*(1-t);
    float w=F[2]+(360-F[2])*t, h=F[3]+(480-F[3])*t;
    int X=(int)(x+.5f), Y=(int)(y+.5f);
    return (struct pose){
        X,Y,MIN(360,(int)(x+w+.5f))-X,MIN(480,(int)(y+h+.5f))-Y,
        (int)((1-t*t*t)*27+.5f),(int)(CLAMP((t-.04f)/.3f,0,1)*256),
        256-(lo?0:(int)(t*5+.5f)*22),0
    };
}
static void d_zoom(u32*o,int b){
    int X=Q.x,Y=Q.y,w_=Q.w,h_=Q.h,r=Q.r,dk=Q.dk,ca=Q.ca;
    int du=360*65536/w_,dv=480*65536/h_,iu=(int)(F[2]*65536)/w_,iv=(int)(F[3]*65536)/h_;
    for(int c=359;c>=0;c--){ int i=c-X; if(i<0||i>=w_){ movie_ground(o,b,c,0,0,dk); continue; } int k,k1; const u8*m=inset(i,w_,r,&k,&k1); int t0=Y+k,n=h_-2*k; movie_ground(o,b,c,t0,t0+n,dk); if(n<=0) continue; u32*d=LN(o,c)+t0;
        if(ca>=256&&!m){ sc(d,PB->px,i*du+(dv==65536?0:du/2),dv==65536?0:dv/2,dv,n); continue; }
        if(ca) sc(lnB,PB->px,i*du+du/2,k*dv+dv/2,dv,n); if(ca<256){ sc(lnA,PA->px,((int)F[0]<<16)+i*iu,((int)F[1]<<16)+k*iv,iv,n); if(ca) ml(lnB,lnA,lnB,n,ca); } u32*s=ca?lnB:lnA; const u32*g=LN(PA->px,c)+t0;
        for(int j=k;j<k1&&j-k<n/2;j++){ int e=n-1-(j-k),v=m[j*r]; s[j-k]=mx(dm(g[j-k],dk),s[j-k],v); s[e]=mx(dm(g[e],dk),s[e],v); } cp(d,s,n); } W[b].lv=dk; }

static void gnd(u32*o,int b,int c,int t0,int t1,int dk){ if(!PC){ movie_ground(o,b,c,t0,t1,dk); return; } u32*d=LN(o,c); const u32*p=LN(PA->px,c),*q=LN(PC->px,c); if(t1<=t0) t0=t1=0; ml(d,p,q,t0,lvl); ml(d+t1,p+t1,q+t1,480-t1,lvl); }
static void d_card(u32*o,int b){ int X=Q.x,Y=Q.y,w_=Q.w,h_=Q.h,du=360*65536/w_,dv=480*65536/h_,iu=(int)(F[2]*65536)/w_,iv=(int)(F[3]*65536)/h_,ca=Q.ca,dk=Q.dk;
    for(int c=359;c>=0;c--){ int i=c-X; if(i<0||i>=w_){ gnd(o,b,c,0,0,dk); continue; } int k,k1; const u8*m=inset(i,w_,Q.r,&k,&k1); int t0=Y+k,n=h_-2*k,a=MAX(t0,0),e=MIN(t0+n,480); if(n<=0||e<=a){ gnd(o,b,c,0,0,dk); continue; } gnd(o,b,c,a,e,dk);
        if(ca>=256&&!m&&a==t0&&e==t0+n){ sc(LN(o,c)+t0,PB->px,i*du+(dv==65536?0:du/2),dv==65536?0:dv/2,dv,n); continue; }
        if(ca||Q.own) sc(lnB,PB->px,i*du+du/2,k*dv+dv/2,dv,n); if(ca<256&&Q.own){ const u32*z=LN(PC?PC->px:PA->px,c); if(dk<256&&!PC){ dl(lnA,z+a,e-a,dk); z=lnA-a; } ml(lnB+(a-t0),z+a,lnB+(a-t0),e-a,ca); } else if(ca<256){ sc(lnA,PA->px,((int)F[0]<<16)+i*iu,((int)F[1]<<16)+k*iv,iv,n); if(ca) ml(lnB,lnA,lnB,n,ca); } u32*s=ca||Q.own?lnB:lnA; const u32*g=LN(PA->px,c),*gc=PC?LN(PC->px,c):0;
#define GP(y) (gc?mx(g[y],gc[y],lvl):dm(g[y],dk))
       
        for(int j=k;j<k1&&j-k<n/2;j++){ int z=n-1-(j-k),v=m[j*Q.r],y0=t0+j-k,y1=t0+z; if(y0>=0&&y0<480) s[j-k]=mx(GP(y0),s[j-k],v); if(y1>=0&&y1<480) s[z]=mx(GP(y1),s[z],v); } cp(LN(o,c)+a,s+(a-t0),e-a); } W[b].lv=PC?-1:dk; }
/* the cheap way: two frames in a row, one for each buffer, get the same step and every other column */
/* unlocking: what goes away also moves up a little; its lowest line is repeated for what it leaves free */
static void d_fade(u32*o,int b,int a){ int f=lo&&W[b].lv>=0,s=kind==MV_FADE&&!lo?a*56/256:0;
    if(!s && !f){
        ml(o,PA->px,PB->px,360*480,a);
        W[b].lv=a;
        return;
    }
    for(int c=359;c>=0;c--){ u32*d=LN(o,c); const u32*p=LN(PA->px,c),*q=LN(PB->px,c); if(f&&((c^odd)&1)){ if(nfx){ ml(d,p,q,FT,a); ml(d+fbot,p+fbot,q+fbot,480-fbot,a); } continue; } if(!s){ ml(d,p,q,480,a); continue; } ml(d,p,q,24,a); ml(d+24,p+24+s,q+24,456-s,a); u32 e=p[479]; for(int y=480-s;y<480;y++) d[y]=mx(e,q[y],a); } W[b].lv=a; }
/* Keep the foreground animation below the decoder during playback.
 * Drop a temporary boost if playback starts during a transition. */
static int boosted;
static int audio_active(void){
    return N.play || AP.st==1 || AP.src==1 || AP.src==2 || BT.st==3;
}
static void unboost(void){
    if(boosted && S3(4097,0,0,prio)==0) boosted=0;
}
static void animation_priority(void){
    if(audio_active()){ unboost(); return; }
    if(boosted) return;
    int raw=(int)S3(4096,0,0,0);
    if(raw<1 || raw>40) return;
    prio=20-raw;
    if(prio>-20 && S3(4097,0,0,MAX(-20,prio-6))==0) boosted=1;
}
int mv_start(int k,void(*a)(void),void(*b)(void),const float*from){ mv_stop(-1); PA=r_pic(a); PB=PA?r_pic(b):0; if(!PB){ r_picfree(PA); PA=0; fixd=0; return 0; } fix_make(); kind=k; on_=1; last=-1; held=still=bad=0; fr=0; if(from) memcpy(F,from,sizeof F); memset(W,0,sizeof W); for(int i=0;i<2;i++) W[i].lv=r_holds(i,PA)?256:-1; lo=slow>>k&1; animation_priority();
    return 1;
}
/* one frame; 0: looks like the one before */
int mv_frame(float t){ if(!on_) return 0; if(boosted && audio_active()) unboost(); t=CLAMP(t,0,1); int sig;
    if(kind==MV_ZOOM){
        Q=zoom_pose(t);
        if(last!=-1 && !memcmp(&previous,&Q,sizeof Q)) return 0;
        sig=0;
    }
    else if(kind==MV_PUSH) sig=push_key(t);
    else if(kind==MV_SHEET) sig=sheet_key(t,lo);
    else sig=kind>=MV_FADE?(int)(t*64+.5f):(int)(t*4096);
    if(kind>=MV_FADE&&lo){ if(still>=4) fr=0; else if(fr&1) sig=held; if(sig==last){ if(still>=4) return 0; still++; } else still=1; if(!(fr&1)) odd^=1; if(still<4) ui_dirty(); } else if(kind!=MV_ZOOM && sig==last) return 0;
    int b; u32*o; if(!scr_begin(&b,&o)) return 0; o=scr_quick(b,o); u32 t0=usnow(); held=last=sig; fr++; switch(kind){ case MV_SHEET: d_sheet(o,b,sig); break; case MV_PUSH: d_push(o,b,sig); break; case MV_ZOOM: previous=Q; d_zoom(o,b); break; default: d_fade(o,b,sig*4); } if(nfx) fix_put(o); r_known(b,0);
    int us=(int)(usnow()-t0);
    int bt=BT.st==3;
    int budget=(kind>=MV_FADE?12500:14500)-(bt?2000:0);
    if(us>budget){
        if(++bad>=3&&!lo){
            /* A transient Bluetooth load must not degrade later transitions. */
            if(!bt) slow|=1<<kind;
            lo=1;
            still=0;
        }
    } else if(bad) bad--;
#ifdef PROF
    extern int dprintf(int,const char*,...); static u32 n,sum,top; n++; sum+=us; if((u32)us>top) top=us; if(n>=40){ dprintf(2,"MOVIE %d: %u us, worst %u\n",kind,sum/n,top); n=sum=top=0; }
#endif
    scr_flip(); return 1; }
const struct pic*mv_pic(int i){ return on_?i?PB:PA:0; } void mv_from(const float*f){ last=-1; memcpy(F,f,sizeof F); }
int mv_scene(void(*d)(void),int dk){ if(!on_||!(PC=r_pic(d))) return 0; lvl=0; if(dk<256){ u32*p=(u32*)PA->px; dl(p,p,360*480,dk); } last=-1; return 1; }
void mv_level(int a){ if(!PC) return; lvl=a; if(a>=256){ r_picfree(PA); PA=PC; PC=0; W[0].lv=W[1].lv=-1; } last=-1; }
int mv_card(float x,float y,float w,float h,int r,int ca,int dk,int own){ if(!on_) return 0; if(boosted && audio_active()) unboost(); int X=(int)(x+400.5f)-400,Y=(int)(y+600.5f)-600; Q.w=CLAMP((int)(w+.5f),8,360); Q.h=CLAMP((int)(h+.5f),8,480); Q.x=X; Q.y=Y; Q.r=MIN(r,MIN(Q.w,Q.h)/2-1); Q.ca=CLAMP(ca,0,256); Q.dk=CLAMP(dk,0,256); Q.own=own;
    if(last!=-1 && !memcmp(&previous,&Q,sizeof Q)) return 0;
    int b; u32*o;
    if(!scr_begin(&b,&o)) return 0;
    o=scr_quick(b,o);
    previous=Q;
    last=0; d_card(o,b); if(nfx) fix_put(o); r_known(b,0); scr_flip(); return 1; }
/* Submit the final picture once. The other buffer keeps its own tile
 * hashes (movie frames already invalidate them via r_known(b,0)). */
void mv_stop(int end){
    if(!on_) return;
    on_=0;
    int b;
    u32 *o;
    if(end<0 || !scr_begin(&b,&o)) r_forget();
    else {
        struct pic *p=end?PB:PA;
        o=scr_quick(b,o);
        cp(o,p->px,360*480);
        if(nfx){ fix_put(o); r_known_mid(b,p,fmid?5:1); }
        else r_known(b,p);
        scr_flip();
    }
    nfx=0;
    r_picfree(PA); r_picfree(PB); r_picfree(PC);
    PA=PB=PC=0;
    unboost();
}
