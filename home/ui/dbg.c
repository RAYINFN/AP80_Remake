#include "ui.h"
#include "sys.h"
#ifdef DBG
extern int dprintf(int,const char*,...);
static void one(const u16*path,int n,int off){ int c=CALL(0x6d87c0,int,const u16*)(path); char s[300]; u8s(path,s,300); dprintf(2,"TAB %s count %d\n",s,c); int*l=CALL(0x455080,int*,int,int,int)(16,2440,16); CALL(0x6d8d40,int,int*,int,int,int,const void*)(l,off,n,0,path); for(int j=0;j<l[3];j++){ char*r=CALL(l[11],char*,int*,int)(l,j); dprintf(2," rec %d:",*(int*)r); for(int o=4;o<2438;o+=2){ u16*w=(u16*)(r+o); if(w[0]>31&&w[1]>31&&w[1]<0xfff0&&(o==4||!w[-1])){ u8s(w,s,200); dprintf(2," +%d=%s",o,s); while(*w) w++,o+=2; } } for(int o=1840;o<2440;o+=4){ int v=*(int*)(r+o); if(v&&v>-100000&&v<100000000) dprintf(2," [%d]=%d",o,v); } dprintf(2,"\n"); } CALL(0x4552c0,void,int*)(l); }
static void lit(const char*s,u16*o){ while(*s) *o++=utf(&s); *o=0; }
void dbg(void){ static int d; static int sc; if(sc==1){ if(scan_run()) return; sc=2; } if(slurp("/tmp/dbg",(char[4]){0},3)<=0) return; static char b[900]; if(slurp("/tmp/dbg",b,900)<=0) return; if(!sc&&!strncmp(b,"scan",4)){ sc=1; scan_go(1); return; } d=1; k_unlink("/tmp/dbg"); for(char*p=b;*p;){ char*e=strchr(p,'\n'); if(!e) break; *e=0; u16 w[200]; if(p[1]==' '&&p[0]>='5'&&p[0]<='9'){ static u16 r[1300]; memset(r,0,sizeof r); lit(p+2,w); lit(p+2,r+2); char*nm=strrchr(p,'\\'); int o=p[0]=='6'?1068:p[0]=='7'?1580:1324; if(p[0]=='8'){ *nm=0; char*a=strchr(p,'\\'); lit(a+1,r+662); lit(nm+1,r+534); *nm='\\'; } else lit(nm+1,(u16*)((char*)r+o)); int q=CALL(0x6d8100,int,int,int,void*,int)(p[0]-'0',0,r,0); dprintf(2,"fill %s = %d\n",p,q); one(w,3,0); }
      else if(p[1]==' '&&p[0]=='N'){ lit(p+2,w); dprintf(2,"check %d\n",CALL(0x434c60,int,const u16*)(w)); dprintf(2,"new %d\n",CALL(0x434a40,int,const char*,const u16*)((const char*)0x904630,w)); }
      else if(p[1]==' '&&p[0]=='A'){ int*l=CALL(0x455080,int*,int,int,int)(16,2440,16); CALL(0x6d8d40,int,int*,int,int,int,const void*)(l,p[2]-'0',1,0,(void*)0x92cd20); u16 q[200]; char z[120]; snprintf(z,120,"data\\playlist\\%s.m3u",p+4); lit(z,q); dprintf(2,"add %d\n",CALL(0x434900,int,void*,u16*)(CALL(l[11],void*,int*,int)(l,0),q)); CALL(0x4552c0,void,int*)(l); }
      else if(p[1]==' '&&p[0]=='P'){ int*l=CALL(0x4552a0,int*,int,int)(32,2440); char z[120]; snprintf(z,120,"data\\playlist\\%s.m3u",p+2); lit(z,w); dprintf(2,"plist %d\n",CALL(0x434840,int,u16*,int*)(w,l)); dprintf(2,"cnt %d\n",CALL(l[12],int,int*)(l)); CALL(0x4552c0,void,int*)(l); one(w,5,0); }
      else if(p[1]==' '&&p[0]=='X'){ lit(p+4,w); int n=CALL(0x6d87c0,int,u16*)(w); CALL(0x42aae0,int,int,int,int)(23,0,0); CALL(0x42aae0,int,int,void*,int)(21,w,0); CALL(0x42aae0,int,int,int,int)(8,n,0); dprintf(2,"play n %d = %d\n",n,CALL(0x432800,int,int,int,int)(p[2]-'0',-1,0x10002)); }
      else if(p[0]=='Z'){ sset(5,CALL(0x424ba0,int,int)(p[1]?atoi(p+1):0)); }
      else if(p[0]=='B'&&p[1]<='1'){ extern void t_bt(int); t_bt(p[1]=='1'); }
      else if(p[0]=='C'){ *(u32*)(0x116f670+44)|=2; CALL(0x497b40,void,void)(); }
      else if(p[0]=='S'){ int a=0,c=0,g=0; CALL(0x42ad20,int,int,void*,int)(8,&a,0); CALL(0x42ad20,int,int,void*,int)(22,&c,0); static u16 q[700]; q[2]=0; CALL(0x42ad20,int,int,void*,int)(24,q,0); u8s(q+2,b+100,90); dprintf(2,"state %d cnt %d idx %d %s\n",CALL(0x42bec0,int,void)(),a,c,b+100); (void)g; }
      else { lit(p,w); one(w,3,0); } p=e+1; } }
#else
void dbg(void){}
#endif
