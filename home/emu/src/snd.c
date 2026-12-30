/* emulator only: a sound card that takes data at the right speed and drops it */
typedef unsigned u32; extern int syscall(int,...); extern int *__errno_location(void); extern int strncmp(const char*,const char*,unsigned); extern int usleep(unsigned); extern void*dlsym(void*,const char*);
static int fd_=-1; static u32 rate=44100;
static int op(const char*p,int fl,int m,const char*nm){ if(p&&!strncmp(p,"/dev/snd/pcm",12)){ fd_=syscall(4005,"/dev/null",2,0); return fd_; } int(*f)(const char*,int,int)=dlsym((void*)-1,nm); return f(p,fl,m); }
int open(const char*p,int fl,int m){ return op(p,fl,m,"open"); }
int open64(const char*p,int fl,int m){ return op(p,fl,m,"open64"); }
int ioctl(int fd,u32 rq,void*a){ static int(*f)(int,u32,void*); if(!f) f=dlsym((void*)-1,"ioctl"); if(fd>=0&&fd==fd_&&((rq>>8)&255)=='A'){ u32*w=a; int n=rq&255;
    if(n==0x01){ return 0; } if(n==0x11){ /* hw params: flags, masks 3*8, mres 5*8, intervals from access..: rate is the 4th interval (after 9*32 bytes of masks) */ int*iv=(int*)((char*)a+4+8*32); rate=iv[3*3]; { int ps=iv[5*3],n=iv[7*3]; if(ps<1) ps=1024; if(n<1) n=4; iv[5*3]=iv[5*3+1]=ps; iv[7*3]=iv[7*3+1]=n; iv[9*3]=iv[9*3+1]=ps*n; iv[5*3+2]=iv[7*3+2]=iv[9*3+2]=4; iv[2*3+1]=iv[2*3]; iv[3*3+1]=iv[3*3]; } if(rate<8000||rate>800000) rate=44100; return 0; }
    if(n==0x50){ u32 fr=w[2]; w[0]=fr; usleep((unsigned long long)fr*1000000/rate); return 0; } if(n==0x23){ return 0; } return 0; }
    return f(fd,rq,a); }
int close(int fd){ if(fd>=0&&fd==fd_) fd_=-1; return syscall(4006,fd); }
