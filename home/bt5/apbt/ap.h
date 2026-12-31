#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <math.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int64_t i64; typedef uint64_t u64;
extern int verbose; void say(const char*f,...) __attribute__((format(printf,1,2)));
/* codecs of the sound of a phone (dec.c) */
enum{ C_SBC,C_AAC,C_APTX,C_APTXHD,C_LDAC,C_N }; extern const char*const cname[C_N];
extern u32 bdec_ts; int bdec_open(int codec,int rate); void bdec_close(void); int bdec(const u8*p,int n,int32_t*o,int max);      /* a packet behind its RTP header -> pairs of samples, 24 bits; <0: damaged */
/* sound out (out.c) */
int out_init(int volume,int port); void out_down(void); void out_start(int rate); void out_stop(void); void out_free(void); int out_put(const int32_t*s,int frames); void out_stat(char*b,int z); void out_vol(int d);
/* remote control (avrcp.c) */
void rc_media(const u8*ba); void rc_channel(int f); void rc_gone(void);
/* pairing and service records (mgmt.c, sdp.c) */
extern int out_ext; int mg_init(int index,const char*name,const char*dir); void*sdp_thr(void*); extern u8 my_ba[6]; const char*ba_s(const u8*); int l2_listen(int psm,int imtu); void mg_drop(const u8*ba); void mg_down(void); int mg_known(u8*ba);
/* the way to headphones (enc.c, src.c) */
typedef int benc_out(const u8*p,int n,int samples); int benc_open(int codec,int rate,int quality,const u8*cfg,int mtu,benc_out*o); void benc_close(void); int benc(const int32_t*s,int n); int benc_frame(void); void benc_ldac(int q); int benc_q(void);
void src_init(int wake); void src_ready(int fd,int codec,int rate,int q,const u8*cfg,int mtu); void src_gone(void); int src_want(int*rate); void src_gain(int v); void src_quality(int q); extern volatile u32 src_pk,src_by;
/* devices (mgmt.c) */
struct dev{ u8 ba[6]; u32 cls; char name[80]; u8 paired,seen,conn,busy,tries; double tc; }; enum{ BZ_NO,BZ_CON,BZ_DIS,BZ_UNP }; extern volatile int dev_gen; extern volatile int mg_scan_on;
int mg_devs(struct dev*o,int max); int mg_dev(const u8*ba,struct dev*o); void mg_busy(const u8*ba,int b); void mg_tried(const u8*ba,int n); void mg_scan(int on); void mg_unpair(const u8*ba); void mg_name(const char*n); void mg_touch(const u8*ba); extern int mg_wake;
extern volatile int rc_src; void rc_volume(int v); extern volatile int rc_abs;
void out_set(int l,int r,int port); int out_service(void); void out_filter(int value);
/* a rounded whole number in one instruction instead of a call */
#ifdef __mips__
static inline int f2i(float f){ float t; int r; __asm__("cvt.w.s %0,%1":"=f"(t):"f"(f)); __asm__("mfc1 %0,%1":"=r"(r):"f"(t)); return r; }
#else
static inline int f2i(float f){ return (int)lrintf(f); }
#endif
