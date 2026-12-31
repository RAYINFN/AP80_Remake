/* the present song and what can be done with songs (song.c) */
#pragma once
#include "ui.h"
#include "lib.h"
#define CV 208
#define TH 46
struct now{ char path[1100]; u32 a,b; int r,has,play,bt,pic,idx,cnt,dur,pos,fav,rate,bits,br,ver,tver,tick,watch; char t[200],a_[200],al[200],fmt[16]; }; extern struct now N;      /* a, b: piece of the file in ms; r: its place in the library or -1 */
struct ln{ int t; const char*s; int h,y; }; struct words{ struct ln*l; char*b; int n,h,cur,ok,timed; struct scroll s; }; extern struct words L;
void words_load(void); int words_now(void); void ground(int x,int y,int w,int h,int a); const struct image*song_pic(void),*song_thumb(void);
int  is_fav(const struct sref*s); void fav_set(const struct sref*s,int on),song_fav(void),song_seek(int ms); struct sref song_ref(void); extern int poll_soon; int song_is(const char*path,u32 a);
int  play_list(struct list_*l,int i); void play_file(const char*path),play_mode(int m); void play_go(int i); struct list_*queue(void); extern int queue_gen;
void player_mode(int bt);      /* a phone came or went (app_player.c) */
/* the sound service */
void apd(const char*f,...) __attribute__((format(printf,1,2))); int apd_up(void); void snd_volume(void),snd_filter(void),snd_eq(void),snd_all(void),song_keep(int now); extern struct aps{ int st,idx,n,ended,bad,ser,src,bt,pos,rate,src_rate,bits,br,lrc,len,dry,fm,rssi,snr,busy,at,ok,nst,sta[60],ur,ub; u32 t; char kind[16],path[1100]; } AP;
