/* Common ground of the new interface: types, raw system calls, access to the player program (the back end). */
#pragma once
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
typedef unsigned u32; typedef unsigned char u8; typedef unsigned short u16; typedef short s16;
typedef unsigned long long u64; typedef long long i64;
#define COUNT(a) ((int)(sizeof(a)/sizeof(*(a))))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CLAMP(v,a,b) ((v)<(a)?(a):(v)>(b)?(b):(v))
/* a function of the player at a fixed address */
#define CALL(a,r,...) ((r(*)(__VA_ARGS__))(a))
/* raw system calls: result or -errno, whatever C library is on the device */
long rsc(long n,long a,long b,long c,long d,long e,long f);
#define S0(n) rsc(n,0,0,0,0,0,0)
#define S1(n,a) rsc(n,(long)(a),0,0,0,0,0)
#define S2(n,a,b) rsc(n,(long)(a),(long)(b),0,0,0,0)
#define S3(n,a,b,c) rsc(n,(long)(a),(long)(b),(long)(c),0,0,0)
struct kst{ u32 dev,p0[3]; u64 ino; u32 mode,nlink,uid,gid,rdev,p1[3]; i64 size; u32 at,atn,mt,mtn,ct,ctn,blk,p2; i64 blocks; };
struct kfs{ u32 type,bsize,frsize,pad; u64 blocks,bfree,files,ffree,bavail; u32 fsid[2],namelen,flags,spare[5]; };
#define ISDIR(m) (((m)&0170000)==0040000)
#define ISREG(m) (((m)&0170000)==0100000)
static inline int k_open(const char*p,int fl,int m){ return S3(4005,p,fl|0x2000,m); }
static inline int k_close(int f){ return S1(4006,f); }
static inline int k_read(int f,void*b,int n){ return S3(4003,f,b,n); }
static inline int k_write(int f,const void*b,int n){ return S3(4004,f,b,n); }
static inline int k_stat(const char*p,struct kst*s){ return S2(4213,p,s); }
static inline int k_lstat(const char*p,struct kst*s){ return S2(4214,p,s); }
static inline int k_unlink(const char*p){ return S1(4010,p); }
static inline int k_rename(const char*a,const char*b){ return S2(4038,a,b); }
static inline void*k_map(int f,u32 n){ long p=rsc(4210,0,n,1,2,f,0); return p<0&&p>-4096?0:(void*)p; }
u32 usnow(void),msnow(void); void nap(int ms); int slurp(const char*p,char*b,int n);
int spawn(void*(*f)(void*),void*a);
extern int mprotect(void*,size_t,int);
/* write code or data of the player */
int poke_open(u32 a,u32 n); void poke_close(u32 a,u32 n); void poke_seal(void); void poke(u32 a,u32 v); void poke_jump(u32 at,const void*to);
