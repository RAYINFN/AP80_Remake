#pragma once
#include "base.h"
/* loop.c, screen.c: life of the program */
extern volatile int shutting,fb_flips; extern int scr_sim; void boot_begin(void); int booting_(void); int scr_ready(void); void scr_init(void);
int touch_idle(void);                              /* no finger, nothing left to tell */
void key_event(int code,int val,int remote,int fd,u32 t),input_flush(void); int key_wait(void);      /* t: time of the event in ms; wait: how long until a key has to be looked at again, or -1 */ int input_waiting(void);
