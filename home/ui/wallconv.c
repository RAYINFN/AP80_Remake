/* wallconv IN OUT.png : crop/scale a photo to the AP80 launcher background (720x480 RGBA PNG).
 * Landscape: one picture spans both launcher pages. Portrait/square: each 360x480 page shows the full picture. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <setjmp.h>
#include <unistd.h>
#include "ljt/jpeglib.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 8192
#include "stb/stb_image.h"
#define OW 720
#define OH 480
#define MAX_PIX_FULL 2000000   /* rare kinds of PNG/BMP that are decoded as a whole */
#define MAX_PIX      64000000
#define MAX_COEF     (11<<20)  /* progressive JPEG keeps all coefficients in RAM (the player has 64 MB in all) */
typedef unsigned char u8; typedef unsigned int u32;
/* zlib of the firmware (1.2.8) */
typedef struct{ const u8*next_in; unsigned avail_in; unsigned long total_in; u8*next_out; unsigned avail_out; unsigned long total_out; const char*msg; void*state; void*(*zalloc)(void*,unsigned,unsigned); void(*zfree)(void*,void*); void*opaque; int data_type; unsigned long adler,reserved; } zs;
extern int inflateInit_(zs*,const char*,int),inflate(zs*,int),inflateEnd(zs*),deflateInit2_(zs*,int,int,int,int,int,const char*,int),deflate(zs*,int),deflateEnd(zs*); extern unsigned long crc32(unsigned long,const u8*,unsigned);
/* ---- rows come in one at a time and are averaged in blocks of D x D, so that never more than twice the target size is kept ---- */
static struct{ u8*o; u32*a; int w,h,D,W,H; } K; static int TN; static long B0;      /* TN: a square of this size is wanted; B0: where the picture begins in the file */
#define rewind(f) fseek(f,B0,SEEK_SET)
static int k_open_(int w,int h){ int tw=w>h?OW:OW/2,d=TN?(w<h?w:h)/TN:w/tw<h/OH?w/tw:h/OH; if(d<1)d=1; if(d>128)d=128; K.w=w; K.h=h; K.D=d; K.W=w/d; K.H=h/d; if((double)K.W*K.H>3e6){ fprintf(stderr,"image too large\n"); return 0; } K.o=malloc((size_t)K.W*K.H*3); K.a=calloc(K.W*3,4); if(!K.o||!K.a){ fprintf(stderr,"no memory\n"); return 0; } return 1; }
/* y counts from the top; rows of one block are neighbours, in either direction */
static void k_row(int y,const u8*r){ int d=K.D,q=y/d; if(q>=K.H) return; if(d==1){ memcpy(K.o+(size_t)q*K.W*3,r,K.W*3); return; } static int cnt; u32*a=K.a; for(int x=0;x<K.W;x++,a+=3){ u32 s0=0,s1=0,s2=0; for(int i=0;i<d;i++,r+=3){ s0+=r[0]; s1+=r[1]; s2+=r[2]; } a[0]+=s0; a[1]+=s1; a[2]+=s2; }
    if(++cnt==d){ cnt=0; u8*o=K.o+(size_t)q*K.W*3; u32 n=d*d; for(int i=0;i<K.W*3;i++){ o[i]=(K.a[i]+n/2)/n; K.a[i]=0; } } }
struct jerr { struct jpeg_error_mgr m; jmp_buf jb; };
static void jfail(j_common_ptr c){ char b[JMSG_LENGTH_MAX]; c->err->format_message(c,b); fprintf(stderr,"jpeg: %s\n",b); longjmp(((struct jerr*)c->err)->jb,1); }
static void jquiet(j_common_ptr c,int l){ (void)c;(void)l; }

static int exif_orient(const u8*p,unsigned n){
    if(n<14||memcmp(p,"Exif\0\0",6)) return 1;
    p+=6;n-=6; int le=p[0]=='I';
#define R16(o) (le? p[o]|p[(o)+1]<<8 : p[o]<<8|p[(o)+1])
#define R32(o) (le? (unsigned)R16(o)|(unsigned)R16((o)+2)<<16 : (unsigned)R16(o)<<16|(unsigned)R16((o)+2))
    unsigned o=R32(4); if(o>n||n-o<2) return 1;
    unsigned k=R16(o); o+=2;
    while(k--){ if(o>n||n-o<12) return 1; if(R16(o)==0x112){ int v=R16(o+8); return v>=1&&v<=8?v:1; } o+=12; }
    return 1;
}
static double ZM=1;      /* how much finer than the screen the picture is needed */
static u8* load_jpeg(FILE*f,int*w,int*h,int*ori){
    struct jpeg_decompress_struct c; struct jerr e; u8* volatile buf=NULL;
    c.err=jpeg_std_error(&e.m); e.m.error_exit=jfail; e.m.emit_message=jquiet;
    if(setjmp(e.jb)){ jpeg_destroy_decompress(&c); free((void*)buf); return NULL; }
    jpeg_create_decompress(&c); jpeg_stdio_src(&c,f); jpeg_save_markers(&c,JPEG_APP0+1,0xffff);
    jpeg_read_header(&c,TRUE);
    for(jpeg_saved_marker_ptr m=c.marker_list;m;m=m->next){ int o=exif_orient(m->data,m->data_length); if(o!=1){*ori=o;break;} }
    if(jpeg_has_multiple_scans(&c)&&({ double m=0; for(int i=0;i<c.num_components;i++) m+=(double)c.image_width*c.image_height*c.comp_info[i].h_samp_factor*c.comp_info[i].v_samp_factor/(c.max_h_samp_factor*c.max_v_samp_factor)*2; m>MAX_COEF; })){ fprintf(stderr,"progressive JPEG too large\n"); longjmp(e.jb,1); }
    c.out_color_space=JCS_RGB; c.dct_method=JDCT_ISLOW;
    /* smallest DCT scale that still covers the target in both directions */
    int sw=*ori>4?c.image_height:c.image_width, sh=*ori>4?c.image_width:c.image_height, tw=sw>sh?OW:OW/2;
    int d=8; while(d>1&&(TN?(sw<sh?sw:sh)/d<TN:sw/d<360*ZM||sh/d<OH*ZM)) d>>=1; while(d<8&&(double)(sw/d)*(sh/d)>2.9e6) d<<=1; (void)tw;
    c.scale_num=1;c.scale_denom=d; jpeg_calc_output_dimensions(&c);
    if((double)c.output_width*c.output_height>3e6){ fprintf(stderr,"image too large\n"); longjmp(e.jb,1); }
    buf=malloc((size_t)c.output_width*c.output_height*3); if(!buf){ fprintf(stderr,"no memory\n"); longjmp(e.jb,1); }
    jpeg_start_decompress(&c); *w=c.output_width;*h=c.output_height;
    while(c.output_scanline<c.output_height){ JSAMPROW r=(u8*)buf+(size_t)c.output_scanline*c.output_width*3; jpeg_read_scanlines(&c,&r,1); }
    jpeg_finish_decompress(&c); jpeg_destroy_decompress(&c); return (u8*)buf;
}
/* PNG, all bit depths and colour types, not interlaced: 0 failed, 1 done, 2 other kind */
static u32 be(const u8*p){ return (u32)p[0]<<24|p[1]<<16|p[2]<<8|p[3]; }
static int png(FILE*f,int*w,int*h){ u8 b[33]; if(fread(b,1,33,f)!=33||memcmp(b,"\x89PNG\r\n\x1a\n",8)||memcmp(b+12,"IHDR",4)) return 2;
    u32 X=be(b+16),Y=be(b+20); int bd=b[24],ct=b[25]; if(b[28]) return 2; static const u8 chs[7]={1,0,3,1,2,0,4}; if(!X||!Y||X>32768||Y>32768||(double)X*Y>MAX_PIX){ fprintf(stderr,"PNG too large\n"); return 0; }
    if(ct>6||!chs[ct]||(bd!=8&&bd!=16&&(bd>8||(bd&(bd-1))||!bd||(ct&&ct!=3)))||(ct==3&&bd>8)) return 2; int ch=chs[ct],bpp=(ch*bd+7)/8; size_t rb=((size_t)X*ch*bd+7)/8;
    u8 pal[256][4]; memset(pal,0,sizeof pal); for(int i=0;i<256;i++) pal[i][3]=255; int key[3]={-1,-1,-1}; static u8 in[16384]; u8*cur=calloc(rb+1,1),*prv=calloc(rb+1,1),*rgb=malloc((size_t)X*3); zs z; memset(&z,0,sizeof z); if(!cur||!prv||!rgb||inflateInit_(&z,"1.2.8",sizeof z)||!k_open_(X,Y)){ if(!K.o) fprintf(stderr,"no memory\n"); return 0; }
    u32 y=0; z.next_out=cur; z.avail_out=rb+1; int end=0;
    while(y<Y&&!end){ u8 c[8]; if(fread(c,1,8,f)!=8) break; u32 n=be(c); if(n>0x7fffffff) break;
        if(!memcmp(c+4,"PLTE",4)&&n<=768){ u8 t[768]; if(fread(t,1,n,f)!=n) break; for(u32 i=0;i<n/3;i++) memcpy(pal[i],t+3*i,3); fseek(f,4,SEEK_CUR); }
        else if(!memcmp(c+4,"tRNS",4)&&n<=256){ u8 t[256]; if(fread(t,1,n,f)!=n) break; if(ct==3) for(u32 i=0;i<n;i++) pal[i][3]=t[i]; else for(u32 i=0;i<n/2&&i<3;i++) key[i]=t[2*i]<<8|t[2*i+1]; fseek(f,4,SEEK_CUR); }
        else if(!memcmp(c+4,"IDAT",4)){ while(n&&y<Y){ u32 m=n<sizeof in?n:sizeof in; m=fread(in,1,m,f); if(!m) break; n-=m; z.next_in=in; z.avail_in=m;
              while(y<Y){ int r=inflate(&z,0); if(z.avail_out){ if(r==1||(r<0&&r!=-5)) end=1; break; }
                /* one line complete */
                int ft=cur[0]; u8*p=cur+1,*q=prv+1; for(size_t i=0;i<rb;i++){ int a=i>=(size_t)bpp?p[i-bpp]:0,u=q[i],d=i>=(size_t)bpp?q[i-bpp]:0; if(ft==1) p[i]+=a; else if(ft==2) p[i]+=u; else if(ft==3) p[i]+=(a+u)>>1; else if(ft==4){ int e=a+u-d,pa=abs(e-a),pb=abs(e-u),pc=abs(e-d); p[i]+=pa<=pb&&pa<=pc?a:pb<=pc?u:d; } }
                u8*o=rgb; for(u32 x=0;x<X;x++,o+=3){ int R,G,B,A=255; if(bd<8){ int v=p[x*bd>>3]>>(8-bd-(x*bd&7))&((1<<bd)-1); if(ct==3){ R=pal[v][0];G=pal[v][1];B=pal[v][2];A=pal[v][3]; } else { if(v==key[0]) A=0; R=G=B=v*255/((1<<bd)-1); } }
                    else { int s=bd/8; const u8*t=p+(size_t)x*bpp; if(ct==3){ R=pal[*t][0];G=pal[*t][1];B=pal[*t][2];A=pal[*t][3]; } else if(ct==0||ct==4){ R=G=B=t[0]; if(ct==4) A=t[s]; else if((s==2?t[0]<<8|t[1]:t[0])==key[0]) A=0; } else { R=t[0];G=t[s];B=t[2*s]; if(ct==6) A=t[3*s]; else if(key[0]>=0&&(s==2?t[0]<<8|t[1]:R)==key[0]&&(s==2?t[2]<<8|t[3]:G)==key[1]&&(s==2?t[4]<<8|t[5]:B)==key[2]) A=0; } }
                    if(A<255){ R=R*A/255; G=G*A/255; B=B*A/255; } o[0]=R; o[1]=G; o[2]=B; }
                k_row(y++,rgb); u8*t=cur; cur=prv; prv=t; z.next_out=cur; z.avail_out=rb+1; if(r==1) end=1; if(r<0) end=1; if(end) break; } if(end) break; }
              if(n&&!end&&y<Y) break; if(!end&&y<Y) fseek(f,4,SEEK_CUR); }
        else if(!memcmp(c+4,"IEND",4)) break; else fseek(f,(long)n+4,SEEK_CUR); }
    inflateEnd(&z); free(cur); free(prv); free(rgb); if(y<Y&&y<Y/2+1){ fprintf(stderr,"decode: damaged PNG\n"); return 0; } *w=K.W; *h=K.H; return 1; }
/* BMP without compression, 24 or 32 bits */
static int bmp(FILE*f,int*w,int*h){ u8 b[54]; if(fread(b,1,54,f)!=54||b[0]!='B'||b[1]!='M') return 2;
#define L4(o) (int)((u32)b[o]|b[(o)+1]<<8|b[(o)+2]<<16|(u32)b[(o)+3]<<24)
    int X=L4(18),Y=L4(22),bits=b[28]|b[29]<<8,cp=L4(30),up=Y>0; if(Y<0) Y=-Y; if(L4(14)<40||cp||(bits!=24&&bits!=32)) return 2; if(X<=0||Y<=0||X>32768||Y>32768||(double)X*Y>MAX_PIX){ fprintf(stderr,"BMP too large\n"); return 0; } int s=bits/8; size_t rb=((size_t)X*s+3)&~3ul; u8*r=malloc(rb); if(!r||!k_open_(X,Y)) return 0; fseek(f,B0+L4(10),SEEK_SET);
    /* stored from the bottom: lines that do not fill a block come first there */
    int y=0; for(;y<Y;y++){ if(fread(r,1,rb,f)!=rb) break; int t=up?Y-1-y:y; if(t/K.D>=K.H) continue; for(int x=0;x<X;x++){ u8 B=r[x*s],G=r[x*s+1],R=r[x*s+2]; r[x*3]=R; r[x*3+1]=G; r[x*3+2]=B; } k_row(t,r); } free(r); if(y<Y){ fprintf(stderr,"decode: damaged BMP\n"); return 0; } *w=K.W; *h=K.H; return 1; }
/* picture out, line by line */
static FILE*pf; static int werr; static void chunk(const char*t,const u8*d,u32 n){ u8 b[8]={n>>24,n>>16,n>>8,n,t[0],t[1],t[2],t[3]}; u32 c=crc32(crc32(0,b+4,4),d,n); u8 e[4]={c>>24,c>>16,c>>8,c}; if(fwrite(b,1,8,pf)!=8||(n&&fwrite(d,1,n,pf)!=n)||fwrite(e,1,4,pf)!=4) werr=1; }
static void save(const u8*im){ if(fwrite("\x89PNG\r\n\x1a\n",1,8,pf)!=8) werr=1; u8 hd[13]={0,0,OW>>8,OW&255,0,0,OH>>8,OH&255,8,6,0,0,0}; chunk("IHDR",hd,13); zs z; memset(&z,0,sizeof z); if(deflateInit2_(&z,6,8,15,8,1,"1.2.8",sizeof z)){ werr=1; return; } static u8 l[5][OW*4+1],o[16384],nil[OW*4]; z.next_out=o; z.avail_out=sizeof o;
    for(int y=0;y<OH;y++){ const u8*p=im+(size_t)y*OW*4,*u=y?p-OW*4:nil; int best=0; u32 bs=~0u; for(int t=0;t<5;t++){ u32 s=0; l[t][0]=t; for(int i=0;i<OW*4;i++){ int a=i>3?p[i-4]:0,b=u[i],c=i>3?u[i-4]:0,v=p[i]; if(t==1) v-=a; else if(t==2) v-=b; else if(t==3) v-=(a+b)>>1; else if(t==4){ int e=a+b-c,pa=abs(e-a),pb=abs(e-b),pc=abs(e-c); v-=pa<=pb&&pa<=pc?a:pb<=pc?b:c; } l[t][i+1]=v; s+=abs((signed char)v); } if(s<bs){ bs=s; best=t; } }
        z.next_in=l[best]; z.avail_in=OW*4+1; int fin=y==OH-1?4:0; for(;;){ int r=deflate(&z,fin); if(!z.avail_out||r==1){ chunk("IDAT",o,sizeof o-z.avail_out); z.next_out=o; z.avail_out=sizeof o; if(r==1) break; continue; } if(!fin&&!z.avail_in) break; if(r<0){ werr=1; break; } } }
    deflateEnd(&z); chunk("IEND",nil,0); }
static u8* load_other(FILE*f,int*w,int*h){
    int n=png(f,w,h); if(n==2){ rewind(f); n=bmp(f,w,h); } if(!n) return NULL; if(n==1) return K.o; rewind(f); if(!stbi_info_from_file(f,w,h,&n)){ fprintf(stderr,"unsupported picture format\n"); return NULL; }
    if((double)*w**h>MAX_PIX_FULL){ fprintf(stderr,"PNG/BMP too large (%dx%d)\n",*w,*h); return NULL; }
    u8*p=stbi_load_from_file(f,w,h,&n,4); if(!p){ fprintf(stderr,"decode: %s\n",stbi_failure_reason()); return NULL; }
    size_t N=(size_t)*w**h; for(size_t i=0;i<N;i++){ int a=p[4*i+3]; for(int k=0;k<3;k++) p[3*i+k]=p[4*i+k]*a/255; } /* flatten on black */
    return p;
}
static u8*S; static int SW,SH,ORI,VW,VH;
static inline const u8* px(int x,int y){ int sx,sy;
    switch(ORI){ case 2:sx=SW-1-x;sy=y;break; case 3:sx=SW-1-x;sy=SH-1-y;break; case 4:sx=x;sy=SH-1-y;break;
      case 5:sx=y;sy=x;break; case 6:sx=y;sy=SH-1-x;break; case 7:sx=SW-1-y;sy=SH-1-x;break; case 8:sx=SW-1-y;sy=x;break; default:sx=x;sy=y; }
    return S+((size_t)sy*SW+sx)*3; }
static void render(u8*out,int x0,int tw){
    /* cover crop, 16.16 fixed point; box filter down, bilinear up */
    double kx=(double)VW/tw,ky=(double)VH/OH,k=kx<ky?kx:ky;
    double offx=(VW-k*tw)/2,offy=(VH-k*OH)/2;
    for(int y=0;y<OH;y++)for(int x=0;x<tw;x++){
        double r=k>1?k:1, cx=offx+(x+.5)*k, cy=offy+(y+.5)*k;
        int ax=(int)((cx-r/2)*256),bx=(int)((cx+r/2)*256),ay=(int)((cy-r/2)*256),by=(int)((cy+r/2)*256);
        unsigned long long s0=0,s1=0,s2=0,W=0;
        for(int j=ay>>8;j*256<by;j++){ int wy=(by<(j+1)*256?by:(j+1)*256)-(ay>j*256?ay:j*256); int yy=j<0?0:j>=VH?VH-1:j;
          for(int i=ax>>8;i*256<bx;i++){ int wx=(bx<(i+1)*256?bx:(i+1)*256)-(ax>i*256?ax:i*256); int xx=i<0?0:i>=VW?VW-1:i;
            const u8*p=px(xx,yy); unsigned w=(unsigned)wx*wy; s0+=(unsigned long long)w*p[0];s1+=(unsigned long long)w*p[1];s2+=(unsigned long long)w*p[2];W+=w; } }
        u8*o=out+((size_t)y*OW+x0+x)*4; if(!W)W=1; o[0]=(s0+W/2)/W;o[1]=(s1+W/2)/W;o[2]=(s2+W/2)/W;o[3]=255;
    }
}
static void wr(void*c,void*d,int n){ if(fwrite(d,1,n,(FILE*)c)!=(size_t)n) werr=1; }
/* wallconv -c IN OUT N: the middle of a cover as N x N pixels B G R A */
static u8*pict(const char*path);
static int square(const char*in,const char*o,int n,int mus){ if(n<16||n>512) return 1; FILE*f; if(mus) S=pict(in); else { if(!(f=fopen(in,"rb"))) return 1; int a=fgetc(f),b=fgetc(f); rewind(f); ORI=1; S=(a==0xff&&b==0xd8)?load_jpeg(f,&SW,&SH,&ORI):load_other(f,&SW,&SH); fclose(f); } if(!S) return 1; VW=ORI>4?SH:SW; VH=ORI>4?SW:SH; double k=(double)(VW<VH?VW:VH)/n,ox=(VW-k*n)/2,oy=(VH-k*n)/2,r=k>1?k:1; if(!(f=fopen(o,"wb"))) return 1; static u8 l[512*4];
    for(int y=0;y<n;y++){ for(int x=0;x<n;x++){ double cx=ox+(x+.5)*k,cy=oy+(y+.5)*k; int ax=(int)((cx-r/2)*256+4096)-4096,bx=(int)((cx+r/2)*256),ay=(int)((cy-r/2)*256+4096)-4096,by=(int)((cy+r/2)*256); unsigned long long t[3]={0,0,0},W=0; for(int j=ay>>8;j*256<by;j++){ int wy=(by<(j+1)*256?by:(j+1)*256)-(ay>j*256?ay:j*256),yy=j<0?0:j>=VH?VH-1:j; for(int i=ax>>8;i*256<bx;i++){ int wx=(bx<(i+1)*256?bx:(i+1)*256)-(ax>i*256?ax:i*256),xx=i<0?0:i>=VW?VW-1:i; const u8*p=px(xx,yy); unsigned w=(unsigned)wx*wy; for(int q=0;q<3;q++) t[q]+=(unsigned long long)w*p[q]; W+=w; } } if(!W) W=1; for(int q=0;q<3;q++) l[4*x+2-q]=t[q]/W; l[4*x+3]=255; } wr(f,l,n*4); }
    if(fclose(f)) werr=1; if(werr) unlink(o); return werr; }
/* ---- wallconv -t N: small covers for the lists of the music player. A line "ID PATH" of a music file in, 8 bytes (ID, 1 found / 0 not) and N x N pixels of 16 bit out ---- */
static u32 le4(const u8*p){ return p[0]|p[1]<<8|p[2]<<16|(u32)p[3]<<24; }
/* position of the picture within an ID3v2 tag at o */
static long id3(FILE*f,long o){ u8 h[10]; fseek(f,o,SEEK_SET); if(fread(h,1,10,f)!=10||memcmp(h,"ID3",3)) return 0; int v=h[3]; u32 n=h[6]<<21|h[7]<<14|h[8]<<7|h[9]; long p=o+10,e=p+n; if(h[5]&0x40){ u8 x[4]; if(fread(x,1,4,f)!=4) return 0; p+=v==4?(x[0]<<21|x[1]<<14|x[2]<<7|x[3]):be(x)+4; }
    while(p+10<e){ int hl=v==2?6:10; fseek(f,p,SEEK_SET); if(fread(h,1,hl,f)!=(size_t)hl||!h[0]) return 0; u32 s=v==2?h[3]<<16|h[4]<<8|h[5]:v==4?h[4]<<21|h[5]<<14|h[6]<<7|h[7]:be(h+4); if(!s||s>(u32)(e-p)) return 0; if(!memcmp(h,v==2?"PIC":"APIC",v==2?3:4)){ static u8 b[4096]; size_t m=fread(b,1,s<sizeof b?s:sizeof b,f); for(size_t i=1;i+4<m;i++) if((b[i]==0xff&&b[i+1]==0xd8&&b[i+2]==0xff)||!memcmp(b+i,"\x89PNG",4)) return p+hl+i; } p+=hl+s; } return 0; }
static long flac(FILE*f,long o){ u8 b[8]; fseek(f,o,SEEK_SET); if(fread(b,1,4,f)!=4||memcmp(b,"fLaC",4)) return 0; long p=o+4; for(int k=0;k<200;k++){ fseek(f,p,SEEK_SET); if(fread(b,1,4,f)!=4) return 0; u32 n=b[1]<<16|b[2]<<8|b[3]; if((b[0]&127)==6){ long q=p+8; fseek(f,q,SEEK_SET); if(fread(b,1,4,f)!=4) return 0; q+=4+be(b); fseek(f,q,SEEK_SET); if(fread(b,1,4,f)!=4) return 0; return q+4+be(b)+20; } if(b[0]&128) return 0; p+=4+n; } return 0; }
static long mp4(FILE*f,long p,long e,int d){ static const char*const w[5]={"moov","udta","meta","ilst","covr"}; while(p+8<=e){ u8 b[8]; fseek(f,p,SEEK_SET); if(fread(b,1,8,f)!=8) return 0; long n=be(b),h=8; if(n==1){ u8 x[8]; if(fread(x,1,8,f)!=8) return 0; n=be(x+4); h=16; } if(n==0) n=e-p; if(n<8||p+n>e) return 0; if(!memcmp(b+4,w[d],4)){ if(d==4) return p+h+16; return mp4(f,p+h+(d==2?4:0),p+n,d+1); } p+=n; } return 0; }
/* APE tag at the end */
static long ape(FILE*f,long z){ u8 b[32]; long at[2]={z-32,z-160}; for(int k=0;k<2;k++){ if(at[k]<0) continue; fseek(f,at[k],SEEK_SET); if(fread(b,1,32,f)!=32||memcmp(b,"APETAGEX",8)) continue; u32 n=le4(b+12),c=le4(b+16); long p=at[k]+32-n; if(p<0) return 0; while(c--){ u8 h[8]; char s[64]; fseek(f,p,SEEK_SET); if(fread(h,1,8,f)!=8) return 0; int i=0,ch; while(i<63&&(ch=fgetc(f))>0) s[i++]=ch; s[i]=0; long q=p+8+i+1; u32 l=le4(h); if(!strncasecmp(s,"Cover Art",9)){ fseek(f,q,SEEK_SET); int j=0; while(j<200&&(ch=fgetc(f))>0) j++; return q+j+1; } p=q+l; } } return 0; }
static long inside(FILE*f){ u8 b[32]; fseek(f,0,SEEK_END); long z=ftell(f),r; fseek(f,0,SEEK_SET); if(fread(b,1,32,f)!=32) return 0; if(!memcmp(b,"ID3",3)){ if((r=id3(f,0))) return r; long n=10+(b[6]<<21|b[7]<<14|b[8]<<7|b[9]); if((r=flac(f,n))) return r; } if((r=flac(f,0))) return r; if(!memcmp(b+4,"ftyp",4)) return mp4(f,0,z,0); if(!memcmp(b,"DSD ",4)&&le4(b+20)) return id3(f,le4(b+20));
    if((!memcmp(b,"RIFF",4)&&!memcmp(b+8,"WAVE",4))||!memcmp(b,"FORM",4)||!memcmp(b,"FRM8",4)){ int B=b[0]=='F',l=b[0]=='F'&&b[1]=='R'?12:8; long p=l==12?16:12; while(p+l<z){ u8 h[12]; fseek(f,p,SEEK_SET); if(fread(h,1,l,f)!=(size_t)l) break; u32 n=l==12?be(h+8):B?be(h+4):le4(h+4); if(!memcmp(h,"id3 ",4)||!memcmp(h,"ID3 ",4)) return id3(f,p+l); p+=l+(long)n+(n&1); if(n>0x7ffffff0u) break; } return 0; } return ape(f,z); }
static u8*pict(const char*path){ ORI=1; K.o=0; B0=0; FILE*f=fopen(path,"rb"); if(!f) return 0; B0=inside(f); if(!B0){ fclose(f); char q[1100]; snprintf(q,1000,"%s",path); char*s=strrchr(q,'/'); if(!s) return 0; char*e=strrchr(s,'.'); static const char*const nm[]={"cover.jpg","Cover.jpg","folder.jpg","Folder.jpg","front.jpg","cover.png","folder.png","album.jpg",0}; f=0; if(e){ strcpy(e,".jpg"); f=fopen(q,"rb"); } for(int i=0;!f&&nm[i];i++){ strcpy(s+1,nm[i]); f=fopen(q,"rb"); } if(!f) return 0; }
    fseek(f,B0,SEEK_SET); int a=fgetc(f),b=fgetc(f); fseek(f,B0,SEEK_SET); u8*r=(a==0xff&&b==0xd8)?load_jpeg(f,&SW,&SH,&ORI):load_other(f,&SW,&SH); if(!r&&K.o) free(K.o); free(K.a); K.a=0; fclose(f); return r; }
static int serve(int n){ TN=n; static char l[1200]; unsigned short*o=malloc(n*n*2); if(!o||n<16||n>256) return 1; nice(19); { FILE*a=fopen("/proc/self/oom_score_adj","w"); if(a){ fputs("1000",a); fclose(a); } } while(fgets(l,sizeof l,stdin)){ int z=strlen(l); while(z&&(l[z-1]=='\n')) l[--z]=0; char*p=strchr(l,' '); if(!p) continue; *p++=0; int hd[2]={atoi(l),0}; memset(o,0,n*n*2); if((S=pict(p))){ hd[1]=1; VW=ORI>4?SH:SW; VH=ORI>4?SW:SH; double k=(double)(VW<VH?VW:VH)/n,ox=(VW-k*n)/2,oy=(VH-k*n)/2,r=k>1?k:1;
        for(int y=0;y<n;y++) for(int x=0;x<n;x++){ double cx=ox+(x+.5)*k,cy=oy+(y+.5)*k; int ax=(int)((cx-r/2)*16+256)-256,bx=(int)((cx+r/2)*16),ay=(int)((cy-r/2)*16+256)-256,by=(int)((cy+r/2)*16); u32 t[3]={0,0,0},W=0; for(int j=ay>>4;j*16<by;j++){ int wy=(by<(j+1)*16?by:(j+1)*16)-(ay>j*16?ay:j*16),yy=j<0?0:j>=VH?VH-1:j; for(int i=ax>>4;i*16<bx;i++){ int wx=(bx<(i+1)*16?bx:(i+1)*16)-(ax>i*16?ax:i*16),xx=i<0?0:i>=VW?VW-1:i; const u8*q=px(xx,yy); u32 w=wx*wy; t[0]+=w*q[0]; t[1]+=w*q[1]; t[2]+=w*q[2]; W+=w; } } if(!W) W=1; static const u8 bay[2][2]={{0,2},{3,1}}; int d=bay[y&1][x&1],R=t[0]/W+d*2,G=t[1]/W+d,B=t[2]/W+d*2; if(R>255)R=255; if(G>255)G=255; if(B>255)B=255; o[y*n+x]=R>>3<<11|G>>2<<5|B>>3; } free(S); S=0; }
        if(write(1,hd,8)!=8||write(1,o,n*n*2)!=n*n*2) return 1; } return 0; }
/* wallconv -p IN OUT 0|1: one screen of 360 x 480, 16 bit a pixel; 1 fills it, 0 shows the whole picture on black */
/* 16 bit pictures; the lost bits are spread over 4 x 4 pixels. fill 0: all of it on the screen, 1: the screen full, 2: as 1, but also what lies outside of the screen (at most
 * 1440 pixels), after a head of 8 numbers: for choosing a part of it, 3: the part cr (left, top, width; in 1/100000 of the width and height of the picture) */
static int screen(const char*in,const char*o,int fill,const int*cr){ if(fill==3&&cr[2]>100) ZM=100000./cr[2]; if(ZM>4) ZM=4; FILE*f=fopen(in,"rb"); if(!f){ perror("open"); return 1; } int a=fgetc(f),b=fgetc(f); rewind(f); ORI=1; S=(a==0xff&&b==0xd8)?load_jpeg(f,&SW,&SH,&ORI):load_other(f,&SW,&SH); fclose(f); if(!S) return 1; VW=ORI>4?SH:SW; VH=ORI>4?SW:SH; double kx=VW/360.,ky=VH/480.,k=fill?(kx<ky?kx:ky):(kx>ky?kx:ky); if(!fill&&k<.34) k=.34; int ow=360,oh=480; if(fill==2){ ow=(int)(VW/k+.01); oh=(int)(VH/k+.01); if(ow>1440) ow=1440; if(oh>1440) oh=1440; if(ow<360) ow=360; if(oh<480) oh=480; }
    double ox=(VW-k*ow)/2,oy=(VH-k*oh)/2; if(fill==3){ k=cr[2]/1e5*VW/360; ox=cr[0]/1e5*VW; oy=cr[1]/1e5*VH; } double r=k>1?k:1; if(!(f=fopen(o,"wb"))){ perror("write"); return 1; } static unsigned short l[1440]; static const u8 bay[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}}; if(fill==2){ int h[8]={0x35363557,ow,oh,(int)(ox/k+.5),(int)(oy/k+.5),(int)(VW/k+.5),(int)(VH/k+.5),0}; wr(f,h,32); }
    for(int y=0;y<oh;y++){ for(int x=0;x<ow;x++){ double cx=ox+(x+.5)*k,cy=oy+(y+.5)*k; if(!fill&&(cx<0||cy<0||cx>=VW||cy>=VH)){ l[x]=0; continue; } int ax=(int)((cx-r/2)*16+4096)-4096,bx=(int)((cx+r/2)*16),ay=(int)((cy-r/2)*16+4096)-4096,by=(int)((cy+r/2)*16); unsigned long long t[3]={0,0,0}; u32 W=0; for(int j=ay>>4;j*16<by;j++){ int wy=(by<(j+1)*16?by:(j+1)*16)-(ay>j*16?ay:j*16),yy=j<0?0:j>=VH?VH-1:j; for(int i=ax>>4;i*16<bx;i++){ int wx=(bx<(i+1)*16?bx:(i+1)*16)-(ax>i*16?ax:i*16),xx=i<0?0:i>=VW?VW-1:i; const u8*q=px(xx,yy); u32 w=wx*wy; t[0]+=w*q[0]; t[1]+=w*q[1]; t[2]+=w*q[2]; W+=w; } } if(!W) W=1; int d=bay[y&3][x&3],R=t[0]/W+d/2,G=t[1]/W+d/4,B=t[2]/W+d/2; if(R>255)R=255; if(G>255)G=255; if(B>255)B=255; l[x]=R>>3<<11|G>>2<<5|B>>3; } wr(f,l,ow*2); }
    if(fflush(f)||fsync(fileno(f))) werr=1; if(fclose(f)) werr=1; if(werr) unlink(o); return werr; }
int main(int c,char**v){
    if(c==5&&!strcmp(v[1],"-p")){ nice(5); return screen(v[2],v[3],atoi(v[4]),0); }
    if(c==4&&!strcmp(v[1],"-w")) return screen(v[2],v[3],2,0);
    if(c==7&&!strcmp(v[1],"-x")){ int r[3]={atoi(v[4]),atoi(v[5]),atoi(v[6])}; return screen(v[2],v[3],3,r); }
    if(c==5&&!strcmp(v[1],"-c")) return square(v[2],v[3],atoi(v[4]),0);
    if(c==5&&!strcmp(v[1],"-m")){ nice(5); return square(v[2],v[3],atoi(v[4]),1); }      /* the cover of a music file */
    if(c==3&&!strcmp(v[1],"-t")) return serve(atoi(v[2]));
    fprintf(stderr,"usage: wallconv -p IN OUT 0|1, -w IN OUT, -x IN OUT LEFT TOP WIDTH\n"); return 2; }
