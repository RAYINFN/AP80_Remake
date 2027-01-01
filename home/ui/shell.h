#pragma once
#include "ui.h"
/* shell: status bar, control centre, volume bar, lock screen, power menu; home screen */
void shell_draw(void),shell_tick(void); void shell_init(void); void shell_volume(void); int shell_locked(void); void shell_lock(int on); void shell_power(void); int shell_open(void);
void shell_track(int x,int y,int w,int kind); void settings_bt(void),shell_usb(void); void home_icon(int k,int x,int y,int sz,int alpha); extern const struct pclass home_page;
int shell_key(int code,int down);
/* for the movements of pages */
int shell_quiet(void); void shell_hide(void); float shell_lockq(void); int shell_lockfree(void); void shell_lockzone(void); extern int shell_lockas,shell_veil; void dlg_gone(void);
void shell_off(void),ui_off(void);      /* the screen has gone off */
/* ---- programs in the background (ui.c) ---- each keeps its pages; task 0 is the one that was used last. The picture is a small one of how it looked */
#define CARDW 216
#define CARDH 288
struct bgtask{ int app; struct page*top; struct image im; }; int task_n(void); struct bgtask*task_at(int i); int task_find(int app); void task_kill(int i); int task_trim(void);      /* trim: memory is short, the oldest one goes */
void app_go(int app);                                                     /* to a program: back out of the background, or started */
void nav_over(const struct page*p);                                       /* what the next opened page is seen to come over, when that is not the page below it */
int  nav_bring(int app,int nav,const float*from); struct page*nav_base(void);
void home_first(void); int home_show(int app,float*rect),home_busy(void); void home_start(int app); const char*home_name(int app);
/* ---- movements at the edges ---- the bar at the lower edge (task.c, ui.c): up = home, up and held = the programs in the background; with music the first one shows its card */
#define BARZ 450      /* the rows from here on belong to the bar when a finger moves */
int  gest_ev(void*u,struct ev*e); int edge_back(int*side,int*y,float*q);
void tasks_show(const float*from),tasks_hide(void),tasks_draw(void),tasks_off(void); int tasks_on(void),tasks_full(void); void tasks_scene(int skip),tasks_slot(float*r),tasks_wall(void),tasks_tick(void); int stack_fade(void);      /* scene: the whole of it, or without the front card */
int  media_on(void),media_open(void); void media_show(int on),media_drag(float v),media_pull(float up); int media_lift(void);      /* pull: up beyond its place, it springs back when up < 0 */ void shell_close(void); int shell_over(void); extern int shell_chrome;      /* 1: without the status bar and the bar at the lower edge, 2: only these */
