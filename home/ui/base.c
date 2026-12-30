#include "base.h"
long rsc(long n,long a,long b,long c,long d,long e,long f){ register long v0 asm("$2")=n,a0 asm("$4")=a,a1 asm("$5")=b,a2 asm("$6")=c,a3 asm("$7")=d;
    asm volatile("subu $29,$29,32\n sw %6,16($29)\n sw %7,20($29)\n syscall\n addu $29,$29,32":"+r"(v0),"+r"(a3):"r"(v0),"r"(a0),"r"(a1),"r"(a2),"r"(e),"r"(f):"$1","$3","$8","$9","$10","$11","$12","$13","$14","$15","$24","$25","hi","lo","memory"); return a3?-v0:v0; }
void nap(int ms){ long t[2]={ms/1000,(ms%1000)*1000000L}; S2(4166,t,0); }
u32 usnow(void){ long t[2]; S2(4263,1,t); return (u32)t[0]*1000000u+t[1]/1000; }
u32 msnow(void){ long t[2]; S2(4263,1,t); return (u32)t[0]*1000u+t[1]/1000000; }
int slurp(const char*p,char*b,int n){ *b=0; int f=k_open(p,0,0); if(f<0) return -1; int k=0,r; while(k<n-1&&(r=k_read(f,b+k,n-1-k))>0) k+=r; k_close(f); b[k]=0; return k; }
extern int pthread_create(void*,const void*,void*(*)(void*),void*),pthread_detach(unsigned long);
int spawn(void*(*f)(void*),void*a){ unsigned long t; if(pthread_create(&t,0,f,a)) return -1; pthread_detach(t); return 0; }
#define PG(a) ((a)&~4095u)
static u32 pg_[80]; static int npg;               /* pages that are writable now */
int poke_open(u32 a,u32 n){ for(u32 p=PG(a);p<a+n;p+=4096){ int k=0; while(k<npg&&pg_[k]!=p) k++; if(k<npg) continue; if(npg==COUNT(pg_)||mprotect((void*)p,4096,7)) return -1; pg_[npg++]=p; } return 0; }
void poke_close(u32 a,u32 n){ S3(4147,a,n,3); }
void poke_seal(void){ for(int k=0;k<npg;k++) mprotect((void*)pg_[k],4096,5); npg=0; }
void poke(u32 a,u32 v){ *(volatile u32*)a=v; }
void poke_jump(u32 a,const void*to){ u32 f=(u32)to; poke(a,0x3c190000|f>>16); poke(a+4,0x37390000|(f&0xffff)); poke(a+8,0x03200008); poke(a+12,0); S3(4147,a,16,3); }
