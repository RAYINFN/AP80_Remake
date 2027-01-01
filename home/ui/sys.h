/* What the interface knows about the device (sys.c) */
#pragma once
#include "base.h"
#include "loop.h"
#define VERSION "4.2.1"
#define SD "/mnt/sd_0"
void sys_init(void),sys_pass(void);
int  gset(int id); void sset(int id,int v);                       /* numbered settings */
int  s_light(void); void s_light_set(int on);
int  lockbg(void); void lockbg_set(int v);          /* picture behind the lock screen: 0 no lock screen, 1 cover, 2 pictures of the card, 3 wallpaper */
int  s_screen(void),s_locked(void); void s_unlock(void),s_awake(void);     /* awake: somebody is there, the time until the lock begins again */
void u8cut(char*s,int max);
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
void pw_go(int restart),s_reset(int all); void pw_free(void);
int about_row(int i,char*label,char*value); void clock_put(const int*v);      /* year, month 0.., day 0.., hour, minute */
struct stor{ int in,ok,st; u64 total,free,k[4]; }; int stor(int w,struct stor*s); void stor_ask(void),stor_look(void); int sd_there(void),sd_wait(void);
int  upd_look(char*v,int z),upd_room(char*need,char*fr); void upd_skip(void),upd_go(void);
/* files: listing (names after each other, type byte first; free it), one job at a time on a thread of its own */
int  f_list(const char*p,char**names,int*n),f_cmp(const char*a,const char*b),f_mkdir(const char*p),f_writable(const char*p),f_space(const char*p,u64*fr,u64*tot); const char*f_err(int e);
enum{ FJ_COPY,FJ_MOVE,FJ_DEL }; enum{ FA_OVER=1,FA_SKIP,FA_BOTH,FA_STOP,FA_ALL=16 };
struct fjob{ int run,done,scanning,ask,cancel,err,nf,skipped,op; u64 cur,tot; const char*name,*errname; }; int fj_go(int op,int n,char**src,const char*dst); void fj_get(struct fjob*j),fj_ans(int a),fj_cancel(void),fj_end(void);
void s_cmd(const char*c);                          /* a shell command; & at the end: does not wait */
/* tasks */
struct task{ int pid,kb; const char*nm,*title; }; struct tkinfo{ int total,free,cach,buf,shm,anon,cpu,n,all,hn; const u8*h; }; void tk_first(void),tk_step(int procs); void tk_get(struct tkinfo*t); int tk_proc(int i,struct task*t);
int s_headset(void);      /* 1 headphones in the socket, 0 none, -1 not known */
void song_pause(void); int bt_get(void); void bt_set(int on),bt_cmd(const char*c); int bt_starting(void),bt_out(void);      /* Bluetooth on or off; a command for its service; is music going to headphones */
#define BT_ND 40
struct btd{ char ba[18],name[80]; int fl,busy; u32 cls; }; extern struct bts{ int up,st,role,rate,scan,n; char codec[16],ba[18],name[80]; struct btd d[BT_ND]; } BT;      /* st: 1 linked 2 ready 3 playing; role: 1 a phone plays here, 2 headphones; fl: 1 paired 2 in use 4 linked; busy: 1 connecting 2 disconnecting */
