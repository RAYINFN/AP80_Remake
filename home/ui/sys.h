/* What the interface knows about the device: a thin layer over the player program (back.c) */
#pragma once
#include "base.h"
#include "loop.h"
#define VERSION "3.2"
#define SD "/mnt/sd_0"
void sys_init(void),sys_pass(void); int sys_yield(void);
int  gset(int id); void sset(int id,int v);                       /* the player's numbered settings */
int  s_ini(const char*ini,const char*key,u16*o,int n); void s_str(char*o,int z,const char*ini,const char*key); void s_strs_drop(void);
int  s_light(void); void s_light_set(int on);
int  lockbg(void); void lockbg_set(int v);          /* picture behind the lock screen: 0 no lock screen, 1 cover, 2 pictures of the card, 3 wallpaper */
int  s_screen(void),s_locked(void); void s_unlock(void),s_awake(void);     /* awake: somebody is there, the time until the lock begins again */
int  u8s(const u16*s,char*o,int z); void u8cut(char*s,int max);
void fsize(char*o,i64 n);
/* sound */
int  vol_get(void),vol_max(void); void vol_set(int v); extern int vol_shown;       /* 1: the volume was changed by the keys */
int  lineout(void); void lineout_set(int on);
/* connections */
enum{ C_NONE,C_DISK,C_DAC,C_DOCK,C_TTY }; int con_usb(void),con_bt(void),con_busy(void); const char*con_title(int k); void con_line(int bt,char*o); int usb_mode(void); void usb_mode_set(int v);
/* battery */
struct batt{ int pc,st,mv,ma; }; void batt(struct batt*b); int batt_rows(char v[5][64],const char*l[5]); int perf_get(void),perf_busy(void); void perf_set(int on);      /* st 1 charging, 2 in use, 3 not charging, 4 full */
/* search for music (1) and books (2) in the background */
int  scan_run(void); void scan_go(int type); extern int scan_gen,sd_gen;                /* scan_gen: counts finished searches */
/* automatic lock and switching off */
int  al_get(void); void al_set(int i); const char*al_name(int i); int ao_get(void); void ao_set(int i); const char*ao_name(int i);
/* power */
void pw_go(int restart); void pw_free(void);
int about_row(int i,char*label,char*value); void clock_put(const int*v);      /* year, month 0.., day 0.., hour, minute */
struct stor{ int in,ok,st; u64 total,free,k[4]; }; int stor(int w,struct stor*s); void stor_ask(void),stor_look(void); int sd_there(void);
int  upd_look(char*v,int z),upd_room(char*need,char*fr); void upd_skip(void),upd_go(void);
/* files: listing (names after each other, type byte first; free it), one job at a time on a thread of its own */
int  f_list(const char*p,char**names,int*n),f_cmp(const char*a,const char*b),f_mkdir(const char*p),f_writable(const char*p),f_space(const char*p,u64*fr,u64*tot); const char*f_err(int e);
enum{ FJ_COPY,FJ_MOVE,FJ_DEL }; enum{ FA_OVER=1,FA_SKIP,FA_BOTH,FA_STOP,FA_ALL=16 };
struct fjob{ int run,done,scanning,ask,cancel,err,nf,skipped,op; u64 cur,tot; const char*name,*errname; }; int fj_go(int op,int n,char**src,const char*dst); void fj_get(struct fjob*j),fj_ans(int a),fj_cancel(void),fj_end(void);
void s_cmd(const char*c);                          /* a shell command; & at the end: does not wait */
/* tasks */
struct task{ int pid,kb; const char*nm,*title; }; struct tkinfo{ int total,free,cach,buf,shm,anon,cpu,n,all,hn; const u8*h; }; void tk_first(void),tk_step(int procs); void tk_get(struct tkinfo*t); int tk_proc(int i,struct task*t);
/* messages to the user that the player wants to give */
void sys_dialogs(void);
int bt_scanning(void); void bt_scan_stop(void);      /* the search for Bluetooth devices */
