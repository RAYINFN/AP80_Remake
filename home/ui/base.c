#include "base.h"
long rsc(long n,long a,long b,long c,long d,long e,long f){ register long v0 asm("$2")=n,a0 asm("$4")=a,a1 asm("$5")=b,a2 asm("$6")=c,a3 asm("$7")=d;
    asm volatile("subu $29,$29,32\n sw %6,16($29)\n sw %7,20($29)\n syscall\n addu $29,$29,32":"+r"(v0),"+r"(a3):"r"(v0),"r"(a0),"r"(a1),"r"(a2),"r"(e),"r"(f):"$1","$3","$8","$9","$10","$11","$12","$13","$14","$15","$24","$25","hi","lo","memory"); return a3?-v0:v0; }
void nap(int ms){ long t[2]={ms/1000,(ms%1000)*1000000L}; S2(4166,t,0); }
u32 usnow(void){ long t[2]; S2(4263,1,t); return (u32)t[0]*1000000u+t[1]/1000; }
u32 msnow(void){ long t[2]; S2(4263,1,t); return (u32)t[0]*1000u+t[1]/1000000; }
int slurp(const char*p,char*b,int n){ *b=0; int f=k_open(p,0,0); if(f<0) return -1; int k=0,r; while(k<n-1&&(r=k_read(f,b+k,n-1-k))>0) k+=r; k_close(f); b[k]=0; return k; }
extern int pthread_create(void*,const void*,void*(*)(void*),void*),pthread_detach(unsigned long);
int spawn(void*(*f)(void*),void*a){ unsigned long t; if(pthread_create(&t,0,f,a)) return -1; pthread_detach(t); return 0; }
int spit(const char*p,const char*b,int n){ char t[300]; snprintf(t,300,"%s.new",p); int f=k_open(t,1|0x100|0x200,0644); if(f<0) return f; int k=0,r=0; while(k<n&&(r=k_write(f,b+k,n-k))>0) k+=r; if(k==n) r=S1(4118,f); else r=r<0?r:-28; k_close(f); if(r>=0) r=k_rename(t,p); if(r<0) k_unlink(t); return r<0?r:0; }
/* ---- other programs ---- they get nothing of this one: no open files, no protection against the lack of memory */
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
extern char**environ; static int kids[32]; static int start(const char*const*v){ int p=vfork(); if(p) return p; S0(4066); for(int i=3;i<200;i++) k_close(i); int f=k_open("/proc/self/oom_score_adj",1,0); if(f>=0){ k_write(f,"0",1); k_close(f); } S3(4097,0,0,0); execve(v[0],(char*const*)v,environ); _exit(127); }
int run_go(const char*const*v){ int p=start(v); if(p>0) for(int i=0;i<32;i++) if(!kids[i]){ kids[i]=p; break; } return p; }
int run_wait(const char*const*v){ int p=start(v),s=0; if(p<0) return -1; while(waitpid(p,&s,0)<0) if(S2(4037,p,0)<0) return 0; return WIFEXITED(s)?WEXITSTATUS(s):128; }
void run_reap(void){ for(int i=0;i<32;i++) if(kids[i]&&waitpid(kids[i],0,WNOHANG)) kids[i]=0; }
int run_alive(int pid){ run_reap(); for(int i=0;i<32;i++) if(kids[i]==pid&&pid>0) return 1; return 0; }
