#pragma once
#include "ui.h"
/* shell: status bar, control centre, volume bar, lock screen, power menu; home screen */
void shell_draw(void),shell_tick(void); void shell_init(void); void shell_volume(void); int shell_locked(void); void shell_lock(int on); void shell_power(void); int shell_open(void);
void shell_track(int x,int y,int w,int kind); void settings_bt(void),shell_usb(void); void home_icon(int k,int x,int y,int sz,int alpha); extern const struct pclass home_page;
int shell_key(int code,int down);
/* for the movements of pages */
int shell_quiet(void); void shell_hide(void); float shell_lockq(void); int shell_lockfree(void); void shell_lockzone(void); extern int shell_lockas,shell_veil; void dlg_gone(void);
void shell_off(void),ui_off(void);      /* the screen has gone off */
