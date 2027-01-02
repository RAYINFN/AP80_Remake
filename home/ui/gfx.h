/* The renderer. Everything that is to be seen is handed over as a display list, once per frame, from the lowest thing to the highest:
 *     r_begin(); r_rect(...); r_text(...); ... r_end();
 * r_end() finds out by itself which tiles of the screen look different now, puts those together in the cache and sends them to the panel.
 * Nobody else writes to the screen, and nobody has to say what has changed. */
#pragma once
#include "base.h"
#define SW 360
#define SH 480
/* ---- pictures ---- */
enum{ IM_RGB,IM_ARGB,IM_A8,IM_565 };                    /* 32 bit without alpha, 32 bit straight alpha, coverage only (takes the colour of the command), 16 bit */
struct image{ const void*px; int w,h,stride; u32 gen; int fmt; };      /* stride in pixels; gen: a new number whenever the content changes */
u32 r_gen(void);
void scr_draw_logo(void);
/* ---- shapes; colours are 0xAARRGGBB, AA = 0xff solid ---- */
#define A(c,a) (((c)&0xffffff)|(u32)(a)<<24)
enum{ TL=1,TR=2,BL=4,BR=8,ALLC=15 };
void r_begin(void);
int  r_end(void);                                 /* 1: the picture has changed and was shown */
void r_rect(int x,int y,int w,int h,u32 c);
void r_rrect(int x,int y,int w,int h,int r,int corners,u32 c);
void r_grad(int x,int y,int w,int h,int r,int corners,u32 top,u32 bottom);
void r_shadow(int x,int y,int w,int h,int r,int blur,int dy,u32 c);       /* of a card at x, y, w, h: soft, dy lower */
void r_ring(int cx,int cy,float r,float w,float a0,float a1,u32 c);    /* angles in turns, clockwise from the top */
void r_image(const struct image*im,int x,int y,int w,int h,int r,int alpha,u32 c);
extern int r_quick;      /* pictures are scaled in the quick way, without mixing: while they move */
void r_part(const struct image*im,float sx,float sy,float sw,float sh,int x,int y,int w,int h,int r,int alpha);   /* part of a picture */
/* ---- groups: shift, cut, round and fade all that comes until r_pop ---- */
void r_push(int dx,int dy,int alpha);
void r_clip(int x,int y,int w,int h,int r);       /* in the coordinates that hold now; also closed by r_pop */
void r_pop(void);
int  r_x(void),r_y(void); void r_bounds(int*b);    /* shift and cut that hold now */
int  r_later(int x,int y,int w,int r,u32 c); void r_height(int i,int h);      /* a card whose height comes later */
/* ---- text ---- */
enum{ F_REG,F_BOLD };
int  r_text(int x,int y,int sz,u32 c,const char*s,int max);            /* y: base line; "…" when wider than max; gives the end */
int  r_btext(int x,int y,int sz,u32 c,const char*s,int max);
void r_ctext(int x,int w,int y,int sz,u32 c,const char*s);             /* in the middle of x..x+w */
void r_cbtext(int x,int w,int y,int sz,u32 c,const char*s);
void r_rtext(int x1,int y,int sz,u32 c,const char*s,int max);          /* ends at x1 */
int  tw(const char*s,int sz),btw(const char*s,int sz);
u32  utf(const char**s); int r_adv(u32 cp,int sz);      /* width of a letter in 1/64 pixels */
int  r_wrap(int x,int y,int w,int sz,int lh,u32 c,const char*s,int maxl,int draw);      /* several lines; gives the number of lines */
const char*wrap1(char*b,int z,const char*s,int w,int sz);
/* ---- line icons (icons.c), drawn in a square of sz pixels ---- */
void r_icon(int id,int x,int y,int sz,u32 c); void r_icon_as(int id,int base,int x,int y,int sz,u32 c);
/* ---- the rest ---- */
void r_forget(void);                              /* somebody else has written to the screen */
struct pic{ u32*px; u32 h[135]; void*base; }; struct pic*r_pic(void(*draw)(void)); void r_picfree(struct pic*);   /* what draw() would show, turned like the panel */
int r_holds(int b,const struct pic*); void r_known(int b,const struct pic*);      /* does buffer b show this picture; it does now (0: something unknown) */
void r_strips(void(*draw)(void),u32 bg,u32*o); void r_known_mid(int b,const struct pic*,int low); void r_setup(void); extern int r_drawn;           /* tiles put together in the last frame */
const u8*r_corner(int r);
/* glyph.c */
struct mask{ u32 key; u32 used; s16 ox,oy; u8 w,h; s16 adv; u8*b; };
struct mask*glyph(u32 cp,int sz,int phase,int bold); struct mask*icon_mask(int id,int sz); extern u32 g_stamp; int fonts_ok(void);
/* screen.c */
int  scr_begin(int*index,u32**base);              /* a free buffer; 0: no screen now */
void scr_flip(void);
void scr_frame_start(u32 now,int bt);
u32 scr_deadline(u32 due);
/* The buffer through the cache, for frames that change much of it: three times as fast, but the caches have to be written back before the panel gets the picture (scr_flip sees
 * to it, that takes most of a millisecond). Gives o back when the kernel is not prepared for it. LINE_: the 32 bytes at d are about to be written completely: they need not be
 * read from the memory first */
extern int scr_q; int scr_isquick(void); u32*scr_quick(int index,u32*o);
#ifdef LINETEST      /* finds a line that is not written completely, or read after this */
#define LINE_(d) do{ volatile u32*l_=(volatile u32*)(d); if((unsigned long)l_&31) *(volatile int*)0=1; for(int q_=0;q_<8;q_++) l_[q_]=0xffff00ff; }while(0)
#else
#define LINE_(d) __asm__ volatile("pref 30,0(%0)"::"r"(d))
#endif
int  scr_front(void);
