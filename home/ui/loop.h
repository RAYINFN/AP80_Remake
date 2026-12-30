#pragma once
#include "base.h"
/* loop.c: life of the program inside the player's main loop */
extern void*volatile home_ctx; extern volatile int shutting,fb_flips; void boot_begin(void); int booting_(void); int scr_ready(void); void scr_init(void); int scr_player(unsigned long rq,void*arg); int kioctl(int,unsigned long,void*);
int touch_idle(void);                              /* no finger, nothing left to tell */
/* pages of the player that are still its own ("guests") */
int guest_on(void); struct image; const struct image*guest_image(void); void guest_touch(int kind,int x,int y); void guest_key(void);
