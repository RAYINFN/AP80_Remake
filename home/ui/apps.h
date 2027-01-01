#pragma once
#include "ui.h"
/* the programs; each lives in a file of its own and knows only the kit (ui.h) and the device (sys.h) */
void player_mini(void);
void player_open(void),radio_open(void),settings_open(void),files_open(void);
#define MINI_Y (NAV_Y-42)
void library_cancel_search(void);
void song_cmd(int c);      /* 0 play/pause, 1 next, -1 previous */
void song_open(void); void song_pass(void);
void settings_play(void),eq_open(void);
int radio_khz(void); void radio_cmd(int d);      /* -1, 1 the next station; 0 off */
void first_pass(void);      /* the guide at the very first start */
void player_shut(void),song_away(void),song_again(void);      /* no file of the card is open any more / it is there again */

extern const char*const lang_z[2];
void language_rows(int base);
