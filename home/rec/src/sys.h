/* small base: old glibc 2.16 at run time, so file calls that changed later go straight to the kernel */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <errno.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/ioctl.h>
#include <linux/input.h>
#include <mtd/mtd-abi.h>
#include <mtd/ubi-user.h>
#include <pthread.h>
extern int old_sscanf(const char*,const char*,...) __asm__("sscanf"); extern long old_strtol(const char*,char**,int) __asm__("strtol");
#define sscanf old_sscanf
#define strtol old_strtol
/* strstr of the device's C library runs past the end of the text */
static char*find(const char*a,const char*b){ size_t n=strlen(b); for(;*a;a++) if(!strncmp(a,b,n)) return (char*)a; return 0; }
#define strstr do_not_use
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long long u64; typedef long long i64;
#define NRC(n) (4000+(n))
#define RD 0
#define WR 1
#define RW 2
#define CREAT 0x100
#define TRUNC 0x200
#define NONB 0x80
struct kst{ u32 dev,p0[3]; u64 ino; u32 mode,nlink,uid,gid,rdev,p1[3]; i64 size; u32 at,atn,mt,mtn,ct,ctn,blk,p2; i64 blocks; };
#define ISDIR(m) (((m)&0170000)==0040000)
#define ISREG(m) (((m)&0170000)==0100000)
#define ISLNK(m) (((m)&0170000)==0120000)
static int xopen(const char*p,int f,int m){ return (int)syscall(NRC(5),p,f|0x2000,m); }
static int xlstat(const char*p,struct kst*s){ return (int)syscall(NRC(214),p,s); }
static int xmknod(const char*p,int m,u32 dev){ return (int)syscall(NRC(14),p,m,dev); }
static int xmkdir(const char*p,int m){ return (int)syscall(NRC(39),p,m); }
static int xunlink(const char*p){ return (int)syscall(NRC(10),p); }
static int xrmdir(const char*p){ return (int)syscall(NRC(40),p); }
static int xseek(int f,u32 o){ return syscall(NRC(19),f,o,0)<0?-1:0; }
static u32 ms(void){ struct{ long s,n; } t; syscall(NRC(263),1,&t); return (u32)t.s*1000u+t.n/1000000; }
static void nap(int m){ struct{ long s,n; } t={m/1000,(m%1000)*1000000L}; syscall(NRC(166),&t,0); }
static int rdall(int f,void*b,int n){ int k=0; while(k<n){ int r=read(f,(u8*)b+k,n-k); if(r<0){ if(errno==EINTR) continue; return -1; } if(!r) break; k+=r; } return k; }
static int wrall(int f,const void*b,int n){ int k=0; while(k<n){ int r=write(f,(const u8*)b+k,n-k); if(r<0&&errno==EINTR) continue; if(r<=0) return -1; k+=r; } return 0; }
static int slurp(const char*p,char*b,int n){ int f=xopen(p,RD,0); if(f<0){ b[0]=0; return -1; } int r=rdall(f,b,n-1); close(f); if(r<0) r=0; b[r]=0; while(r&&(b[r-1]=='\n'||b[r-1]==' ')) b[--r]=0; return r; }
static int num(const char*p){ char b[32]; return slurp(p,b,32)<=0?-1:(int)strtol(b,0,0); }
static int exists(const char*p){ struct kst s; return xlstat(p,&s)==0; }
/* names of a folder, one after the other, each ends with 0, an empty one ends the list */
static char*names(const char*p){ int f=xopen(p,RD,0); if(f<0) return 0; int cap=4096,n=0; char*o=malloc(cap); static __thread char b[4096]; for(;;){ int r=(int)syscall(NRC(219),f,b,4096); if(r<=0) break; for(int i=0;i<r;){ u8*e=(u8*)b+i; int l=e[16]|e[17]<<8; const char*s=(char*)e+19; i+=l; if(!strcmp(s,".")||!strcmp(s,"..")) continue; int z=(int)strlen(s)+1; if(n+z+1>cap){ cap=cap*2+z; o=realloc(o,cap); } memcpy(o+n,s,z); n+=z; } } close(f); o[n]=0; return o; }
#define EACH(s,l) for(const char*s=(l);s&&*s;s+=strlen(s)+1)
static int logf_=-1; static char logb[12000]; static int logn;
static void say(const char*f,...){ char b[300]; int n=snprintf(b,300,"[%u] ",ms()); va_list a; va_start(a,f); n+=vsnprintf(b+n,298-n,f,a); va_end(a); if(n>298) n=298; b[n++]='\n'; if(logn+n<(int)sizeof logb){ memcpy(logb+logn,b,n); logn+=n; } if(logf_>=0&&write(logf_,b,n)<0){} }
/* device files are made here from what the kernel lists, there is no mdev */
static int node(const char*sys,const char*dev,int type){ char b[32]; int a,c; if(slurp(sys,b,32)<=0||sscanf(b,"%d:%d",&a,&c)!=2) return -1; xunlink(dev); return xmknod(dev,type|0600,(u32)((c&0xff)|a<<8|(c&~0xff)<<12)); }
#define CHR 0020000
#define BLKD 0060000
/* ---- md5 ---- */
struct md5{ u32 h[4]; u64 n; u8 b[64]; };
static void md5_block(u32*h,const u8*p){ static const u8 R[16]={7,12,17,22,5,9,14,20,4,11,16,23,6,10,15,21}; static u32 K[64]; static const u32 K0[64]={
0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391}; (void)K;
    u32 w[16]; memcpy(w,p,64); u32 a=h[0],b=h[1],c=h[2],d=h[3]; for(int i=0;i<64;i++){ u32 f; int g; if(i<16){ f=d^(b&(c^d)); g=i; } else if(i<32){ f=c^(d&(b^c)); g=(5*i+1)&15; } else if(i<48){ f=b^c^d; g=(3*i+5)&15; } else { f=c^(b|~d); g=(7*i)&15; } u32 t=a+f+K0[i]+w[g]; int s=R[(i>>4)*4+(i&3)]; a=d; d=c; c=b; b+=t<<s|t>>(32-s); } h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; }
static void md5_init(struct md5*m){ m->h[0]=0x67452301; m->h[1]=0xefcdab89; m->h[2]=0x98badcfe; m->h[3]=0x10325476; m->n=0; }
static void md5_add(struct md5*m,const void*v,int n){ const u8*p=v; int k=(int)(m->n&63); m->n+=n; if(k){ int c=64-k<n?64-k:n; memcpy(m->b+k,p,c); p+=c; n-=c; if(k+c==64) md5_block(m->h,m->b); else return; } for(;n>=64;n-=64,p+=64) md5_block(m->h,p); if(n) memcpy(m->b,p,n); }
static void md5_hex(struct md5*m,char*o){ u64 bits=m->n*8; u8 x=0x80; md5_add(m,&x,1); x=0; while((m->n&63)!=56) md5_add(m,&x,1); md5_add(m,&bits,8); for(int i=0;i<16;i++) sprintf(o+2*i,"%02x",m->h[i/4]>>(8*(i&3))&255); }
