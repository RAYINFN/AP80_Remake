/* test only: make user-sent uevents look like kernel ones */
extern long syscall(long,...);
long recvmsg(int fd,void*m,int fl){ long r=syscall(4177,fd,m,fl);  if(r>0){ unsigned*nm=*(unsigned**)m; if(nm&&(nm[0]&0xffff)==16){ nm[1]=0; if(!nm[2]) nm[2]=1; } } return r; }
extern void*stdout; extern int setvbuf(void*,char*,int,unsigned long); __attribute__((constructor)) static void nb(void){ setvbuf(stdout,0,2,0); }
