/* between the parts of the back end: sys.c (device), song.c (music), app_sound.c (equaliser), app_radio.c */
#pragma once
void snd_music(void),snd_source(void); int eq_at(int kind,int band),eq_pre(int kind);      /* what sounds now is music / tell the service what it is; gains in half dB, the first one in whole dB */
void radio_leave(void); int radio_on(void);
void scr_power(int on); extern int scr_sim; extern u32 key_t;
void s_sleepcheck(void);
