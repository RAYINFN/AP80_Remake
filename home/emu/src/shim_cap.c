/* test-only: fake fb0 + touch panel for qemu-user */
typedef unsigned int u32; typedef unsigned char u8;
static long sc(long n,long a,long b,long c,long d,long e,long f){
 register long v0 asm("$2")=n,a0 asm("$4")=a,a1 asm("$5")=b,a2 asm("$6")=c,a3 asm("$7")=d;
 asm volatile("subu $29,$29,32\n sw %6,16($29)\n sw %7,20($29)\n syscall\n addu $29,$29,32":"+r"(v0),"+r"(a3):"r"(v0),"r"(a0),"r"(a1),"r"(a2),"r"(e),"r"(f):"$1","$3","$8","$9","$10","$11","$12","$13","$14","$15","$24","$25","hi","lo","memory");
 return a3?-v0:v0;}
#define NR(x) (4000+x)
static int eq(const char*a,const char*b){while(*b&&*a==*b)a++,b++;return *a==*b;}
static int fbfd=-1,logfd=-1,tsfd=-1,cur; 
#define FBSZ (360*480*FBB*2)
#ifndef FBB
#define FBB 4
#endif
static int xopen(const char*p,int fl,int m){
 if(eq(p,"/dev/input/event0")||eq(p,"/dev/input/event1")) sc(NR(4),2,(long)"DBGOPEN\n",8,0,0,0);
 if(eq(p,"/dev/fb0")){ fbfd=sc(NR(5),(long)"/tmp/fb.raw",2|0x100,0644,0,0,0); sc(NR(93),fbfd,FBSZ,0,0,0,0); logfd=sc(NR(5),(long)"/tmp/flip.log",1|0x100|0x200,0644,0,0,0); return fbfd; }
 if(eq(p,"/dev/input/event0")||eq(p,"/dev/input/event1")){ int f=sc(NR(5),(long)(p[16]=='0'?"/tmp/ev0":"/tmp/ev1"),2,0,0,0,0); if(p[16]=='0')tsfd=f; return f; }
 long r=sc(NR(5),(long)p,fl,m,0,0,0); return r<0?-1:r; }
int open(const char*p,int fl,int m){return xopen(p,fl,m);} int open64(const char*p,int fl,int m){return xopen(p,fl|0x2000,m);}
static void z(void*p,int n){u8*b=p;while(n--)*b++=0;}
static void stamp(char k){ long tv[2]; sc(NR(263),1,(long)tv,0,0,0,0); char b[32];int i=31;b[i--]='\n'; unsigned us=tv[1]/1000,s=tv[0]; for(int j=0;j<6;j++){b[i--]='0'+us%10;us/=10;} b[i--]='.'; do{b[i--]='0'+s%10;s/=10;}while(s); b[i--]=' ';b[i]=k; sc(NR(4),logfd,(long)(b+i),32-i,0,0,0);}
static void hx(unsigned v);
int shim_ioctl(int fd,unsigned long rq,void*arg){ if(((rq>>8)&0xff)=='E'){ char pn[24]="/proc/self/fd/",l[64]; int i=14; if(fd>9)pn[i++]='0'+fd/10; pn[i++]='0'+fd%10; pn[i]=0; long n=sc(NR(85),(long)pn,(long)l,64,0,0,0); tsfd=(n>0&&l[n-1]=='0')?fd:-1; }

 if(fd==fbfd&&fd>=0){ u32*a=arg;
  if(rq==0x4600){ z(a,160); a[0]=360;a[1]=480;a[2]=360;a[3]=960; a[6]=FBB*8;
   if(FBB==2){a[8]=11;a[9]=5;a[11]=5;a[12]=6;a[14]=0;a[15]=5;}else{a[8]=16;a[9]=8;a[11]=8;a[12]=8;a[14]=0;a[15]=8;} return 0;}
  if(rq==0x4602){ z(a,68); ((u8*)a)[0]='j'; a[4]=0x1000000; a[5]=FBSZ; a[6]=0;a[7]=0;a[8]=2; a[11]=360*FBB; return 0;}
  if((rq&0xffff)==0x4660){ *a=cur^=1; stamp('G'); return 0;}
  if((rq&0xffff)==0x4661){ /* 60 pictures a second, like the panel */ { long tv[2]; sc(NR(263),1,(long)tv,0,0,0,0); long w=16667-(tv[0]%1000*1000000L+tv[1]/1000)%16667; long ts[2]={0,w*1000}; sc(NR(166),(long)ts,0,0,0,0,0); } stamp('F'); { static int cf=-1,n=0; if(cf<0) cf=sc(NR(5),(long)"/tmp/cap.on",0,0,0,0,0); if(cf>=0&&n<150){ static int of=-1; if(of<0)of=sc(NR(5),(long)"/tmp/cap.raw",1|0x100|0x200,0644,0,0,0); static char bf[65536]; int off=cur*360*480*4,left=360*480*4; while(left>0){ int m=left<65536?left:65536; long r=sc(NR(200),fbfd,(long)bf,m,0,off,0); if(r<=0)break; sc(NR(4),of,(long)bf,r,0,0,0); off+=r;left-=r;} n++; } } return 0;}
  if((rq&0xffff)==0x4620){ return 0;} stamp('?'); return 0; }
 if(rq==0x40044520){ *(u32*)arg= fd==tsfd?0xb:0x3; return 0; }
 if(((rq>>8)&0xff)=='E'&&(rq&0xff)==8){ if(fd!=tsfd)return -1; const char*n="main_ts"; char*o=arg;int i=0; while((o[i]=n[i]))i++; return i+1; }
 if(((rq>>8)&0xff)=='E'&&(rq&0xff)==6){ const char*n=fd==tsfd?TSNAME:"gpio-keys"; char*o=arg;int i=0; while((o[i]=n[i]))i++; return i+1; }
 long r=sc(NR(54),fd,rq,(long)arg,0,0,0); return r<0?-1:r; }
static void hx(unsigned v){char b[9];for(int i=7;i>=0;i--){int d=v&15;b[i]=d<10?'0'+d:'a'+d-10;v>>=4;}b[8]=' ';sc(NR(4),2,(long)b,9,0,0,0);}
static void onsig(int s,int*si,u32*uc){
 if(s==10||s==11){ u32 pc=uc[8],pc0=pc,npc=pc+4,in=*(u32*)pc,op=in>>26; u32*R=&uc[10],*fp=&uc[10+64];
#define G(n) R[2*(n)]
  /* branch delay slot: qemu reports the branch address */
  int rs=in>>21&31,rt=in>>16&31,br=0; u32 tgt=pc+4+((int)(short)in<<2);
  if(op==4){br=1;npc=G(rs)==G(rt)?tgt:pc+8;} else if(op==5){br=1;npc=G(rs)!=G(rt)?tgt:pc+8;} else if(op==6){br=1;npc=(int)G(rs)<=0?tgt:pc+8;} else if(op==7){br=1;npc=(int)G(rs)>0?tgt:pc+8;}
  else if(op==1&&(rt==0||rt==1||rt==0x11)){br=1;int t=rt?(int)G(rs)>=0:(int)G(rs)<0;npc=t?tgt:pc+8;if(rt==0x11)G(31)=pc+8;}
  else if(op==2||op==3){br=1;npc=(pc&0xf0000000)|(in<<6>>4);if(op==3)G(31)=pc+8;} else if(op==0&&((in&63)==8||(in&63)==9)){br=1;npc=G(rs);if((in&63)==9)G(in>>11&31)=pc+8;}
  if(br){pc+=4;in=*(u32*)pc;op=in>>26;}
  u32 ea=G(in>>21&31)+(int)(short)in; int t=in>>16&31; u8*m=(u8*)ea; int n=0,ld=0,ok=1; u32 v=0;
  if(s==11&&ea<0x10000) ok=0;
  if(ok)switch(op){ case 0x23:n=4;ld=1;break;case 0x2b:n=4;break;case 0x21:case 0x25:n=2;ld=1;break;case 0x29:n=2;break;case 0x31:n=4;ld=3;break;case 0x39:n=4;ld=2;break;case 0x35:n=8;ld=3;break;case 0x3d:n=8;ld=2;break;default:ok=0;}
  if(ok&&s==10){ for(int w=0;w<(n==8?2:1);w++){ int k=n==8?4:n;
     if(ld&1){v=0;for(int i=k-1;i>=0;i--)v=v<<8|m[w*4+i]; if(op==0x21)v=(int)(short)v; if(ld==3)fp[2*(t+w)]=v; else if(t)G(t)=v;}
     else {v=ld==2?fp[2*(t+w)]:G(t); for(int i=0;i<k;i++)m[w*4+i]=v>>(8*i);} }
    uc[8]=br?npc:pc0+4; return; } }
 sc(NR(4),2,(long)"\nSIG ",5,0,0,0); hx(s);hx(si[3]);hx(uc[8]); for(int i=0;i<32;i++)hx(uc[10+2*i]); u32*sp=(u32*)uc[10+58]; sc(NR(4),2,(long)"\nSTK ",5,0,0,0); for(int i=0;i<200;i++) if(sp[i]>=0x41c4c0&&sp[i]<0x901840) hx(sp[i]); sc(NR(246),99,0,0,0,0,0); }
__attribute__((constructor)) static void ini(void){ struct{u32 fl;void*h;u32 m[4];u32 p[2];}a; z(&a,sizeof a); a.fl=8; a.h=onsig; sc(NR(194),10,(long)&a,0,16,0,0); sc(NR(194),11,(long)&a,0,16,0,0); sc(NR(194),4,(long)&a,0,16,0,0);}
int sigaction(int n,const u32*a,u32*o){ if(n==10||n==11||n==4)return 0; u32 k[8]; if(a){for(int i=0;i<6;i++)k[i]=a[i];k[6]=k[7]=0;} long r=sc(NR(194),n,(long)(a?k:0),0,16,0,0); return r<0?-1:0;}
void*signal(int n,void*h){u32 a[8];z(a,32);a[1]=(u32)h;a[0]=0x10000000;sigaction(n,a,0);return 0;}


/* the library under test comes first in the preload order and hands its calls on */
int ioctl(int fd,unsigned long rq,void*arg){ return shim_ioctl(fd,rq,arg); }
