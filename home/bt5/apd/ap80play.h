#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <math.h>
typedef uint8_t u8; typedef uint32_t u32; typedef int64_t i64; typedef uint64_t u64;
struct decinfo{ const char*kind; int rate,ch,bits; i64 frames; int src,exact; };      /* frames 0: not known; rate: as it is played, src: as it is in the file */
struct dec; struct dec*dec_open(const char*path,const char**err); void dec_close(struct dec*); const struct decinfo*dec_info(struct dec*); int dec_read(struct dec*,int32_t*o,int frames,int check); int dec_seek(struct dec*,i64 frame); int dec_ok(struct dec*);
struct md5{ u32 s[4]; u64 n; u8 b[64]; }; void md5_init(struct md5*); void md5_add(struct md5*,const void*,size_t); void md5_end(struct md5*,u8*out);
const char*dec_tag(struct dec*,const char*); int dec_br(struct dec*); float dec_gain(struct dec*,int mode); const char*dec_words(struct dec*); int scan_main(const char*root);
void dop_pcm(int32_t*b,int n);
