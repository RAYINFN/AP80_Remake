#pragma once
#include "ui.h"
/* the programs; each lives in a file of its own and knows only the kit (ui.h) and the device (sys.h) */
void player_open(void),radio_open(void),book_open(void),settings_open(void),files_open(void),tasks_open(void);
#define WALL "/data/wallpaper.565"
void home_wall(int dim); extern int wall_ver; const struct image*home_img(void);
/* what is playing, for the shell */
struct song{ int has,play,pos,dur,bt; const char*t,*a; const struct image*cover; }; void song_now(struct song*s); void song_cmd(int c);      /* 0 play/pause, 1 next, -1 previous */
void song_open(void); void song_pass(void);
void settings_play(void),eq_open(void);
void book_read(const char*path); void book_keep(void);      /* keep: the place in the open book is written down */
int radio_khz(void); void radio_cmd(int d);      /* -1, 1 the next station; 0 off */
void first_pass(void);      /* the guide at the very first start */
void player_shut(void),song_away(void),song_again(void);      /* no file of the card is open any more / it is there again */
void files_pick(void);      /* choose a picture for the wallpaper */
extern const char*const lang_z[2];
