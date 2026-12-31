#define main main_
#include "rs.c"
#undef main
int main(int c,char**v){ int rate=atoi(v[1]); double f=atof(v[2]); kinit(rate); ratio=atof(v[3]); static int32_t in[1000][2],o[1100][2]; long n=0,k=0; double worst=0,e2=0,s2=0; double ph=-1; int T=TP; for(int b=0;b<rate*2/1000;b++){ for(int i=0;i<1000;i++,n++){ in[i][0]=lrint(6e6*sin(2*M_PI*f/rate*n)); in[i][1]=-in[i][0]; } int us; for(int p=0;p<1000;p+=us){ int m=resample(o,1100,&us,(const int32_t(*)[2])in+p,1000-p); for(int i=0;i<m;i++,k++){ double t=T/2-1+k*ratio,y=6e6*sin(2*M_PI*f/rate*t),e=o[i][0]-y; if(k>T){ e2+=e*e; s2+=y*y; } if(o[i][0]!=-o[i][1]&&abs(o[i][0]+o[i][1])>1) worst=1; } } } printf("%6d Hz tone %6.0f ratio %.5f: error %.0f dB%s\n",rate,f,ratio,10*log10(e2/s2),worst?" CHANNELS DIFFER":""); return 0; }
