#pragma once
#include "ui.h"
/* the programs; each lives in a file of its own and knows only the kit (ui.h) and the device (sys.h) */
void player_open(void),radio_open(void),book_open(void),settings_open(void),files_open(void),tasks_open(void);
#define WALL "/data/wallpaper.565"
void home_wall(int x,int dim); extern int wall_ver;
/* what is playing, for the shell */
struct song{ int has,play,pos,dur,bt; const char*t,*a; const struct image*cover; }; void song_now(struct song*s); void song_cmd(int c);      /* 0 play/pause, 1 next, -1 previous */
void song_open(void); void song_pass(void);
void settings_play(void),eq_open(void),mseb_open(void);
void book_read(const u16*path);      /* path of the player: a:\\... */
void guest_pass(void); int lang_first(void);      /* the question for the language at the very first start; 1 while it is there */
void files_pick(void);      /* choose a picture for the wallpaper */
extern const char*const lang_z[12]; int lang_code(int i),lang_now(void);
