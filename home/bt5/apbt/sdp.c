/* What this device can do, for the phones that ask (service discovery, L2CAP PSM 1) */
#include "ap.h"
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#define NR 4
static u8 rec[NR][160]; static int rl[NR]; static u16 ids[NR][8];
static u8*o; static int seq0(void){ *o++=0x35; *o++=0; return 0; } static u8*st[8]; static int sp; static void S(void){ st[sp++]=o; seq0(); } static void E(void){ u8*b=st[--sp]; b[1]=o-b-2; }
static void U16(int v){ *o++=9; *o++=v>>8; *o++=v; } static void UU(int v){ *o++=0x19; *o++=v>>8; *o++=v; } static void U32(u32 v){ *o++=10; *o++=v>>24; *o++=v>>16; *o++=v>>8; *o++=v; } static void STR(const char*s){ *o++=0x25; *o++=strlen(s); while(*s) *o++=*s++; }
static void make(int i,u32 h,int c1,int c2,int psm,int proto,int pver,int prof,int fver,int feat,const char*nm){ o=rec[i]; S(); U16(0); U32(h); U16(1); S(); UU(c1); if(c2) UU(c2); E(); U16(4); S(); S(); UU(0x100); U16(psm); E(); S(); UU(proto); U16(pver); E(); E(); U16(5); S(); UU(0x1002); E(); U16(9); S(); S(); UU(prof); U16(fver); E(); E(); U16(0x100); STR(nm); U16(0x311); U16(feat); E(); rl[i]=o-rec[i]; int k=0; ids[i][k++]=c1; if(c2) ids[i][k++]=c2; ids[i][k++]=0x100; ids[i][k++]=proto; ids[i][k++]=0x1002; ids[i][k++]=prof; }
static void init(void){ make(0,0x10001,0x110b,0,25,0x19,0x103,0x110d,0x103,2,"Audio Sink"); make(1,0x10002,0x110e,0x110f,23,0x17,0x104,0x110e,0x106,1,"AVRCP CT"); make(2,0x10003,0x110c,0,23,0x17,0x104,0x110e,0x104,1,"AVRCP TG"); make(3,0x10004,0x110a,0,25,0x19,0x103,0x110d,0x103,1,"Audio Source"); }
/* one element: kind, start and length of its content; returns its whole length or 0 */
static int el(const u8*p,int n,int*t,const u8**c,int*l){ if(n<1) return 0; *t=p[0]>>3; int s=p[0]&7,h=1; if(s<5) *l=*t?1<<s:0; else { h=1+(1<<(s-5)); if(n<h) return 0; *l=s==5?p[1]:s==6?p[1]<<8|p[2]:(p[1]||p[2])?1<<20:p[3]<<8|p[4]; } if(h+*l>n) return 0; *c=p+h; return h+*l; }
static int match(int r,const u8*p,int n){ static const u8 bb[12]={0,0,0x10,0,0x80,0,0,0x80,0x5f,0x9b,0x34,0xfb}; int any=0; while(n>0){ int t,l; const u8*c; int k=el(p,n,&t,&c,&l); if(!k||t!=3) return 0; u32 u=l==2?c[0]<<8|c[1]:l>=4?(u32)c[0]<<24|c[1]<<16|c[2]<<8|c[3]:0; if(l==16&&memcmp(c+4,bb,12)) return 0; int ok=0; for(int i=0;i<8;i++) if(ids[r][i]&&ids[r][i]==u) ok=1; if(!ok) return 0; any=1; p+=k; n-=k; } return any; }
static int wanted(int id,const u8*p,int n){ while(n>0){ int t,l; const u8*c; int k=el(p,n,&t,&c,&l); if(!k||t!=1) return 0; if(l==2&&(c[0]<<8|c[1])==id) return 1; if(l==4&&id>=(c[0]<<8|c[1])&&id<=(c[2]<<8|c[3])) return 1; p+=k; n-=k; } return 0; }
static int attrs(int r,const u8*p,int n,u8*b){ int k=3; const u8*q=rec[r]+2,*e=rec[r]+rl[r]; while(q<e){ int t,l; const u8*c; int a=el(q,e-q,&t,&c,&l),id=c[0]<<8|c[1]; int v=el(q+a,e-q-a,&t,&c,&l); if(wanted(id,p,n)){ memcpy(b+k,q,a+v); k+=a+v; } q+=a+v; } b[0]=0x36; b[1]=(k-3)>>8; b[2]=k-3; return k; }
static int answer(const u8*q,int n,u8*r,int mtu){ static u8 all[1024]; if(n<5) return 0; int pdu=q[0],len=q[3]<<8|q[4]; const u8*p=q+5; n-=5; if(n>len) n=len; r[1]=q[1]; r[2]=q[2]; int t,l,k,m=0,err=3; const u8*c;
    if(pdu==2){ if(!(k=el(p,n,&t,&c,&l))||t!=6||n<k+3) goto bad; int cnt=0; for(int i=0;i<NR;i++) if(match(i,c,l)){ all[4+4*cnt]=0; all[5+4*cnt]=1; all[6+4*cnt]=0; all[7+4*cnt]=i+1; cnt++; } all[0]=0; all[1]=cnt; all[2]=0; all[3]=cnt; m=4+4*cnt; r[0]=3; memcpy(r+5,all,m); r[5+m]=0; r[3]=0; r[4]=m+1; return 6+m; }
    const u8*at; int al; if(pdu==4){ if(n<6) goto bad; int h=p[2]<<8|p[3],mx=p[4]<<8|p[5]; if(p[0]||p[1]!=1||h<1||h>NR){ err=2; goto bad; } if(!(k=el(p+6,n-6,&t,&at,&al))||t!=6) goto bad; m=attrs(h-1,at,al,all); p+=6+k; n-=6+k; r[0]=5; if(mx<mtu) mtu=mx+10; }
    else if(pdu==6){ if(!(k=el(p,n,&t,&c,&l))||t!=6||n<k+2) goto bad; int mx=p[k]<<8|p[k+1]; int k2=el(p+k+2,n-k-2,&t,&at,&al); if(!k2||t!=6) goto bad; m=3; for(int i=0;i<NR;i++) if(match(i,c,l)) m+=attrs(i,at,al,all+m); all[0]=0x36; all[1]=(m-3)>>8; all[2]=m-3; p+=k+2+k2; n-=k+2+k2; r[0]=7; if(mx<mtu) mtu=mx+10; } else goto bad;
    if(n<1) goto bad; int off=p[0]==2&&n>=3?p[1]<<8|p[2]:0,g=m-off,room=mtu-10; if(off>m||room<7){ err=5; goto bad; } if(g>room) g=room; r[5]=g>>8; r[6]=g; memcpy(r+7,all+off,g); k=7+g; if(off+g<m){ r[k++]=2; r[k++]=(off+g)>>8; r[k++]=off+g; } else r[k++]=0; r[3]=(k-5)>>8; r[4]=k-5; return k;
bad: r[0]=1; r[3]=0; r[4]=2; r[5]=0; r[6]=err; return 7; }
#ifdef SDPTEST
int LLVMFuzzerTestOneInput(const u8*d,size_t n){ static u8 r[1100]; init(); u8*q=malloc(n?n:1); memcpy(q,d,n); answer(q,n,r,672); free(q); return 0; }
#endif
void*sdp_thr(void*x){ init(); int s=l2_listen(1,0); if(s<0) return (void*)1; struct pollfd p[9]={{s,POLLIN}}; int n=1; for(;;){ poll(p,n,-1); for(int i=n-1;i>0;i--) if(p[i].revents){ u8 b[1100],r[1100]; int k=recv(p[i].fd,b,sizeof b,MSG_DONTWAIT); if(k<=0){ close(p[i].fd); p[i]=p[--n]; continue; } if(verbose>1) say("SDP %d, %d bytes\n",b[0],k); int m=answer(b,k,r,600); if(m) send(p[i].fd,r,m,MSG_DONTWAIT|MSG_NOSIGNAL); } if(p[0].revents){ int f=accept(s,0,0); if(f>=0){ if(n==9) close(f); else p[n++]=(struct pollfd){f,POLLIN,0}; } } } }
