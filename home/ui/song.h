/* the present song and what can be done with songs (song.c) */
#pragma once
#include "ui.h"
#define CV 208
#define TH 46
struct now{ u16 path[262]; int has,play,bt,pic,idx,cnt,start,dur,pos,fav,rate,bits,ver,tver,tick,watch; char t[200],a[200],al[200],fmt[12]; }; extern struct now N;
struct ln{ int t; const char*s; int h,y; }; struct words{ struct ln*l; char*b; int n,h,cur,ok,timed; struct scroll s; }; extern struct words L;
void words_load(void); int words_now(void); void ground(int x,int y,int w,int h,int a); const struct image*song_pic(void),*song_thumb(void);
int  pget(int id,void*b),pgi(int id),pset(int id,int v),u16eq(const u16*a,const u16*b,int n); int*N_rec(void); void bare(const u16*p,char*o,int z); void im_copy(u32*d,const int*im,int n);
int  is_fav(void*rec); void fav_set(void*rec,int on),song_fav(void),song_refresh(void),song_seek(int ms); extern int poll_soon;
int  play_list(const u16*path,int i,int n); void play_mode(int m);
void player_mode(int bt);      /* a phone came or went (app_player.c) */
