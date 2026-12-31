#include "../apbt/ap.h"
#include <stdarg.h>
int verbose; void say(const char*f,...){ va_list a; va_start(a,f); vprintf(f,a); va_end(a); }
/* lt codec rate file out [cut]: packets into the decoder, cut in pieces when asked */
int main(int c,char**v){ int cd=atoi(v[1]),rate=atoi(v[2]),cut=c>5?atoi(v[5]):0; FILE*f=fopen(v[3],"rb"),*o=fopen(v[4],"wb"); static int32_t s[2*8192]; u16 h[2]; static u8 b[4096]; int bad=0,n=0,sm=0; bdec_open(cd,rate); while(fread(h,2,2,f)==2&&fread(b,1,h[0],f)==h[0]){ bdec_ts+=1024; n++; int L=h[0],st=cut?cut:L; for(int q=0;q<L;q+=st){ int m=L-q<st?L-q:st,g=bdec(b+q,m,s,8192); if(g<0) bad++; else { fwrite(s,8,g,o); sm+=g; } } } printf("packets %d bad %d samples %d\n",n,bad,sm); return 0; }
