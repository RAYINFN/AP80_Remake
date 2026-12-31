/* for the coder: rounding in one instruction */
#include <math.h>
static inline int fm_r(float f){ float t; int r; __asm__("cvt.w.s %0,%1":"=f"(t):"f"(f)); __asm__("mfc1 %0,%1":"=r"(r):"f"(t)); return r; }
#define lrintf(x) ((long)fm_r(x))
