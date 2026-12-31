/* test: the phone. phone INDEX TARGET CODEC RATE FILE SECS PPM : pairs, opens the sound like Android does, sends the packets in time */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <time.h>
#include <sys/socket.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32;
struct l2{ u16 fam,psm; u8 ba[6]; u16 cid; u8 type; }; struct hci{ u16 fam,dev,ch; }; static int ms,ix; static u8 me[6],to[6];
static void mg(int op,const void*d,int n){ u8 b[600]={op,op>>8,ix,0,n,n>>8}; memcpy(b+6,d,n); write(ms,b,6+n); for(;;){ struct pollfd p={ms,1}; if(poll(&p,1,3000)<1){ printf("PH mgmt %x timeout\n",op); return; } u8 r[1024]; int k=read(ms,r,1024); if(r[2]!=ix) continue; if((r[0]==1||r[0]==2)&&r[6]==(op&255)){ if(r[8]) printf("PH mgmt %x -> %d\n",op,r[8]); if(op==4) memcpy(me,r+9,6); return; } } }
static void*ev(void*x){ for(;;){ u8 r[1024]; int k=read(ms,r,1024); if(k<6||r[2]!=ix) continue; if(r[0]==0xf){ u8 b[13]={0x1c,0,ix,0,7,0}; memcpy(b+6,r+6,7); write(ms,b,13); printf("PH confirm\n"); } if(r[0]==9) printf("PH link key\n"); if(r[0]==0xc) printf("PH disconnected %d\n",r[13]); } }
static int con(int psm,int sec){ int f=socket(31,SOCK_SEQPACKET,0); struct l2 s={31,0}; memcpy(s.ba,me,6); bind(f,(void*)&s,14); if(sec){ u8 q[2]={2,0}; setsockopt(f,274,4,q,2); } struct{ u16 om,im,fl; u8 mode,fcs,tx; u16 win; }o; socklen_t l=sizeof o; getsockopt(f,6,1,&o,&l); o.om=1691; setsockopt(f,6,1,&o,l); s.psm=psm; memcpy(s.ba,to,6); if(connect(f,(void*)&s,14)){ printf("PH connect %d: %s\n",psm,strerror(errno)); return -1; } getsockopt(f,6,1,&o,&l); printf("PH psm %d open, mtu %d\n",psm,o.om); return f; }
static int sg,tr; static int ask(int id,const u8*p,int n,u8*r){ u8 b[64]={(tr&15)<<4,id}; tr++; memcpy(b+2,p,n); send(sg,b,2+n,0); struct pollfd q={sg,1}; if(poll(&q,1,3000)<1){ printf("PH sig %d timeout\n",id); return -1; } int k=read(sg,r,512); if((r[0]&3)!=2) printf("PH sig %d refused: %02x %02x\n",id,r[0],r[2]); return (r[0]&3)==2?k:-1; }

#include <sys/time.h>
static double now(){ struct timespec t; clock_gettime(1,&t); return t.tv_sec+t.tv_nsec/1e9; }
static int lis(int psm,int im){ int f=socket(31,SOCK_SEQPACKET,0); struct l2 s={31,0}; memcpy(s.ba,me,6); s.psm=psm; if(bind(f,(void*)&s,14)) printf("HS bind %x %s\n",psm,strerror(errno)); struct{ u16 om,im,fl; u8 mode,fcs,tx; u16 win; }o; socklen_t l=sizeof o; getsockopt(f,6,1,&o,&l); o.im=im; setsockopt(f,6,1,&o,l); listen(f,2); return f; }
/* headphones: hs INDEX TARGET CODEC FILE SECS MODE   MODE: wait (we are called), call (we call and wait), set (we call and choose) */
static const u8 c_ldac[]={0,0xff,0x2d,1,0,0,0xaa,0,0x3c,0x07},c_ld48[]={0,0xff,0x2d,1,0,0,0xaa,0,0x30,0x07},c_hd[]={0,0xff,0xd7,0,0,0,0x24,0,0x32,0,0,0,0},c_ax[]={0,0xff,0x4f,0,0,0,1,0,0x22},c_aac[]={0,2,0x80,0x01,0x84,0x83,0xe8,0},c_sbc[]={0,0,0xff,0xff,2,53};
static int rf; static void*rcv(void*x){ sleep(1); rf=con(23,1); u8 q[600]; int k; while(rf>=0&&(k=read(rf,q,600))>0){ if(q[0]&2){ printf("HS answer op %02x code %x\n",q[5],q[3]&15); continue; } int pdu=q[9]; printf("HS asked pdu %02x type %d val %d\n",pdu,q[3],q[13]); if(pdu==0x10){ u8 a[]={(q[0]&0xf0)|2,0x11,0x0e,0x0c,0x48,0,0,0x19,0x58,0x10,0,0,3,3,1,0x0d}; write(rf,a,16); } else if(pdu==0x50){ u8 a[]={(q[0]&0xf0)|2,0x11,0x0e,9,0x48,0,0,0x19,0x58,0x50,0,0,1,q[13]}; write(rf,a,14); } else { q[0]|=2; q[3]=8; write(rf,q,k); } } return 0; }
static void key(int c){ static int lb; u8 b[8]={(lb=(lb+1)&15)<<4,0x11,0x0e,0,0x48,0x7c,c,0}; if(rf>0){ write(rf,b,8); usleep(50000); b[6]|=128; write(rf,b,8); } }
int main(int c,char**v){ setvbuf(stdout,0,1,0); ix=atoi(v[1]); int a[6]; sscanf(v[2],"%x:%x:%x:%x:%x:%x",a+5,a+4,a+3,a+2,a+1,a); for(int i=0;i<6;i++) to[i]=a[i]; const char*cd=v[3],*md=v[6]; double end=now()+atof(v[5]);
    ms=socket(31,SOCK_RAW,1); struct hci h={31,0xffff,3}; bind(ms,(void*)&h,6); u8 on=1,io=3,cl[2]={4,1<<2}; mg(4,0,0); mg(0xb,&on,1); mg(0x18,&io,1); mg(9,&on,1); mg(0xe,cl,2); { u8 n[260]="Test Headphones"; mg(0xf,n,260); } mg(5,&on,1); mg(7,&on,1); { u8 d[3]={1,0,0}; mg(6,d,3); } pthread_t t; pthread_create(&t,0,ev,0); if(strstr(md,"rc")) pthread_create(&t,0,rcv,0);
    struct{ const char*n; const u8*p; int l; }e[6]={{"ldac",c_ldac,10},{"ldac48",c_ld48,10},{"aptxhd",c_hd,13},{"aptx",c_ax,9},{"aac",c_aac,8},{"sbc",c_sbc,6}}; int L=lis(25,1005),med=-1,ei=5,st=0,pk=0; long by=0; for(int i=0;i<6;i++) if(!strcmp(e[i].n,cd)) ei=i; FILE*o=fopen(v[4],"wb"); double t0=0,last=0,gap=0; sg=-1;
    if(!strncmp(md,"call",4)||!strncmp(md,"set",3)){ for(int i=0;i<4&&(sg=con(25,1))<0;i++) sleep(1); }
    if(!strncmp(md,"set",3)&&sg>=0){ u8 r[600]; int k=ask(1,0,0,r); u8 s=0; for(int i=2;i+1<k;i+=2) if(!(r[i+1]&8)&&(r[i]>>2)==10) s=r[i]&0xfc; printf("HS set: source sep %d\n",s>>2); u8 q[]={s,1<<2,1,0,7,6,0,0,0x21,0x15,2,53}; if(ask(3,q,12,r)>=0&&ask(6,&s,1,r)>=0){ med=con(25,1); printf("HS set open\n"); st=1; } }
    int keyed=0; while(now()<end){ struct pollfd p[3]={{L,1},{sg,1},{med,1}}; poll(p,3,200); if(p[0].revents){ int f=accept(L,0,0); if(sg<0){ sg=f; printf("HS called\n"); } else { med=f; printf("HS media open\n"); } }
        if(p[1].revents){ u8 b[600],r[200]; int n=read(sg,b,600); if(n<=0){ printf("HS signalling closed\n"); break; } if(b[0]&3) continue; int id=b[1]&63,k=2; r[0]=(b[0]&0xf0)|2; r[1]=id; if(id==1){ r[2]=1<<2; r[3]=8; r[4]=2<<2; r[5]=8; k=6; if(ei==5) k=4; } else if(id==2){ int q=(b[2]>>2)==1?5:ei; r[2]=1; r[3]=0; r[4]=7; r[5]=e[q].l; memcpy(r+6,e[q].p,e[q].l); k=6+e[q].l; } else if(id==3||id==5){ printf("HS %s:",id==3?"configured":"reconfigured"); for(int i=2;i<n;i++) printf(" %02x",b[i]); printf("\n"); } else if(id==7){ printf("HS start\n"); t0=last=now(); pk=by=gap=0; } else if(id==9) printf("HS suspend after %d packets, %.0f kbps, longest gap %.0f ms\n",pk,by*8/(now()-t0)/1000,gap*1e3); else printf("HS sig %d\n",id); write(sg,r,k); }
        if(p[2].revents){ u8 b[2048]; int n=read(med,b,2048); if(n<=0){ close(med); med=-1; continue; } double t=now(); if(pk&&t-last>.06) printf("HS gap %.0f ms at %.1f s\n",(t-last)*1e3,t-t0); if(pk&&t-last>gap) gap=t-last; last=t; pk++; by+=n; u16 l=n; fwrite(&l,2,1,o); fwrite(b,1,n,o); }
        if(strstr(md,"key")&&!keyed&&pk>200){ keyed=1; key(0x44); usleep(300000); key(0x46); usleep(300000); key(0x4b); } }
    fclose(o); printf("HS end: %d packets, longest gap %.0f ms\n",pk,gap*1e3); return 0; }
