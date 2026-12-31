#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>
int main(int c,char**v){ int rate=atoi(v[1]); FILE*f=fopen(v[2],"rb"); double secs=atof(v[3]); struct sockaddr_un a={1,"/tmp/bt_pcm"}; int s=socket(1,SOCK_STREAM,0); int z=65536; setsockopt(s,SOL_SOCKET,SO_SNDBUF,&z,4); if(connect(s,(void*)&a,sizeof a)){ perror("feed"); return 1; } static float b[2048]; static struct{ unsigned m,r,n; int d[2048]; }p; long n=0; struct timespec t0,t1; clock_gettime(1,&t0); while(n<secs*rate&&fread(b,8,1024,f)==1024){ p.m=0x4d435042; p.r=rate; p.n=1024; for(int i=0;i<2048;i++) p.d[i]=lrintf(b[i]*8388607.f); if(send(s,&p,12+8192,MSG_NOSIGNAL)<0){ perror("send"); return 1; } n+=1024; } clock_gettime(1,&t1); printf("fed %.1f s of music in %.1f s\n",(double)n/rate,t1.tv_sec-t0.tv_sec+(t1.tv_nsec-t0.tv_nsec)/1e9); return 0; }