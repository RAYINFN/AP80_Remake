/* The song that is playing: the player's own, or the one a phone plays over Bluetooth. Names, times, cover, words; and the commands for it. */
#include "ui.h"
#include "sys.h"
#include "apps.h"
#include "song.h"
int poll_soon; struct now N; struct words L; static int own_t[620]; int*N_rec(void){ return own_t; }
int pget(int id,void*b){ return CALL(0x42ad20,int,int,void*,int)(id,b,0); } int pgi(int id){ int v=0; pget(id,&v); return v; } int pset(int id,int v){ return CALL(0x42aae0,int,int,int,int)(id,v,0); }
int u16eq(const u16*a,const u16*b,int n){ for(int i=0;i<n;i++){ if(a[i]!=b[i]) return 0; if(!a[i]) return 1; } return 1; }
/* ---- ground: the colours of the cover, far out of focus and dark enough for white letters ---- */
#define GX 13
#define GY 17
static u32 G[(GY+1)*(GX+1)]; static struct image gnd={G,GX+1,GY+1,GX+1,0,IM_RGB};
static void bg_make(const u32*c){ static float n[2][GY+1][GX+1][3]; float sum=0; for(int y=0;y<=GY;y++) for(int x=0;x<=GX;x++) for(int k=0;k<3;k++){ float v; if(!c){ static const float a[3]={0x4a,0x3c,0x33},b[3]={0x20,0x1a,0x17}; v=a[k]+(b[k]-a[k])*y/GY; } else { int s=0,m=0,X=x*(CV-16)/GX,Y=y*(CV-16)/GY; for(int j=0;j<16;j+=3) for(int i=0;i<16;i+=3){ s+=c[(Y+j)*CV+X+i]>>(8*k)&255; m++; } v=s/(float)m; } n[0][y][x][k]=v; }
    for(int r=0;r<5;r++){ float(*a)[GX+1][3]=n[r&1],(*b)[GX+1][3]=n[!(r&1)]; for(int y=0;y<=GY;y++) for(int x=0;x<=GX;x++) for(int k=0;k<3;k++){ int x0=x?x-1:0,x1=x<GX?x+1:GX,y0=y?y-1:0,y1=y<GY?y+1:GY; b[y][x][k]=(4*a[y][x][k]+2*(a[y][x0][k]+a[y][x1][k]+a[y0][x][k]+a[y1][x][k])+a[y0][x0][k]+a[y0][x1][k]+a[y1][x0][k]+a[y1][x1][k])/16; } }
    for(int y=0;y<=GY;y++) for(int x=0;x<=GX;x++) sum+=.114f*n[1][y][x][0]+.587f*n[1][y][x][1]+.299f*n[1][y][x][2]; sum/=(GX+1)*(GY+1); float q=sum>72?72/sum:sum<20&&c?1.f:1.f; if(q>1) q=1;
    for(int y=0;y<=GY;y++) for(int x=0;x<=GX;x++){ float*p=n[1][y][x],m=.114f*p[0]+.587f*p[1]+.299f*p[2],w=q*(1.06f-.30f*y/GY); u32 o=0xff000000; for(int k=0;k<3;k++){ float v=(m+(p[k]-m)*1.35f)*w+7; if(v<4) v=4; if(v>132) v=132; o|=(u32)v<<8*k; } G[y*(GX+1)+x]=o; } gnd.gen=r_gen(); }
void ground(int x,int y,int w,int h,int a){ float q=(GX+1)/360.f,z=(GY+1)/480.f; r_part(&gnd,x*q,y*z,w*q,h*z,x,y,w,h,0,a); }
/* ---- words ---- */
#define LS 20
#define LW 306
static int isdummy; static void L_free(void){ free(L.l); free(L.b); L.l=0; L.b=0; L.n=0; L.h=0; }
static int L_cmp(const void*a,const void*b){ const struct ln*x=a,*y=b; return x->t!=y->t?(x->t<y->t?-1:1):x->s<y->s?-1:x->s>y->s; }
static char*L_file(const u16*p,int*n){ void*f=CALL(0x469ae0,void*,const u16*,const char*)(p,(const char*)0x9020cc); if(!f) return 0; CALL(0x469d40,int,void*,int,int)(f,0,2); int z=CALL(0x469cc0,int,void*)(f); char*b=0; if(z>0&&z<262144&&(b=calloc(1,z+4))){ CALL(0x469d40,int,void*,int,int)(f,0,0); CALL(0x469bc0,int,void*,int,int,void*)(b,z,1,f); *n=z; } CALL(0x469b40,int,void*)(f); return b; }
static int isu8(const u8*s){ while(*s){ int n=*s<0x80?0:*s>=0xc2&&*s<0xe0?1:*s>=0xe0&&*s<0xf0?2:*s>=0xf0&&*s<0xf5?3:-1; if(n<0) return 0; s++; while(n--) if((*s++&0xc0)!=0x80) return 0; } return 1; }
/* any text to UTF-8 with \n between the lines; b is given back */
static char*L_u8(char*b,int n){ const u8*u=(const u8*)b; int be=u[0]==0xfe&&u[1]==0xff,le=u[0]==0xff&&u[1]==0xfe,w16=be||le||(n>3&&u[0]&&!u[1]&&!u[3]); if(!w16&&isu8(u)) return b; u16*w=calloc(n+4,2); char*o=malloc(n*3+8); if(!w||!o){ free(w); free(o); free(b); return 0; }
    if(w16){ int h=be||le; for(int i=h;i<n/2;i++) w[i-h]=be?u[2*i]<<8|u[2*i+1]:u[2*i+1]<<8|u[2*i]; } else CALL(0x457100,int,int,const char*,u16*,int)(0,b,w,n+2);
    int q=0; for(u16*s=w;*s&&q<n*3;s++){ if(*s==10||*s==13) o[q++]='\n'; else { u16 one[2]={*s,0}; q+=u8s(one,o+q,8); } } o[q]=0; free(w); free(b); return o; }
/* [mm:ss.xx] at *c: its time and the rest of the line, or -1 */
static int L_tag(char**c){ char*z=*c; while(*z==' ') z++; if(*z++!='['||*z<'0'||*z>'9') return -1; int m=0,s=0,f=0,d=0; while(*z>='0'&&*z<='9') m=m*10+*z++-'0'; if(*z++!=':') return -1; while(*z>='0'&&*z<='9') s=s*10+*z++-'0'; if(*z=='.'||*z==':'){ z++; while(*z>='0'&&*z<='9'){ if(d<3){ f=f*10+*z-'0'; d++; } z++; } } while(d++<3) f*=10; if(*z!=']') return -1; *c=z+1; return (m*60+s)*1000+f; }
static void L_load(const u16*path){ L_free(); L.ok=1; L.timed=0; L.cur=-1; L.s.y=0; L.s.v=0; u16 p[264]; int k=0,d=-1,n=0; while(k<259&&path[k]){ p[k]=path[k]; if(p[k]=='.') d=k; if(p[k]=='\\') d=-1; k++; } p[k]=0; if(d<0) d=k; if(d>255) return; static const char x[2][5]={".lrc",".LRC"}; char*b=0;
    for(int i=0;i<2&&!b;i++){ for(int j=0;j<5;j++) p[d+j]=x[i][j]; b=L_file(p,&n); }
    if(!b){ int F[32]; memset(F,0,sizeof F); pget(4,F); int z=F[28]; if(F[27]&&z>8&&z<200000&&*(u16*)F[27]&&(b=calloc(1,z+4))) memcpy(b,(void*)F[27],n=z); }      /* words inside the music file */
    if(!b||!(b=L_u8(b,n))) return; L.b=b; int cap=2,off=0; for(char*s=b;*s;s++) cap+=*s=='\n'||*s=='['; if(cap>4000) cap=4000; if(!(L.l=malloc(cap*sizeof(struct ln)))){ L_free(); return; }
    char*s=b; if((u8)s[0]==0xef&&(u8)s[1]==0xbb) s+=3; while(*s&&L.n<cap){ char*e=s; while(*e&&*e!='\n') e++; int more=*e; *e=0; if(e>s&&e[-1]=='\r') e[-1]=0; char*c=s; int ts[24],nt=0,t; while(nt<24&&(t=L_tag(&c))>=0) ts[nt++]=t; while(*c==' '||*c=='\t') c++;
        if(nt){ L.timed=1; for(int i=0;i<nt&&L.n<cap;i++){ L.l[L.n].t=ts[i]; L.l[L.n++].s=c; } } else if(!strncmp(c,"[offset:",8)) off=atoi(c+8); else if(*c!='['||!strchr(c,':')){ L.l[L.n].t=-1; L.l[L.n++].s=c; } if(!more) break; s=e+1; }
    int m=0; if(L.timed) for(int i=0;i<L.n;i++) if(L.l[i].t>=0){ L.l[m]=L.l[i]; L.l[m++].t-=off; } if(L.timed){ L.n=m; qsort(L.l,L.n,sizeof(struct ln),L_cmp); }
    m=0; for(int i=0;i<L.n;i++) if(*L.l[i].s||(m&&*L.l[m-1].s)) L.l[m++]=L.l[i]; while(m&&!*L.l[m-1].s) m--; L.n=m;
    int y=0; for(int i=0;i<L.n;i++){ int c=r_wrap(0,0,LW,LS,27,0,L.l[i].s,4,0); L.l[i].h=MAX(c,1)*27+12; L.l[i].y=y; y+=L.l[i].h; } L.h=y; }

void words_load(void){ if(!L.ok) L_load(N.path); }
int words_now(void){ int c=-1; if(!L.timed) return -1; int p=N.pos+250; for(int i=0;i<L.n&&L.l[i].t<=p;i++) c=i; while(c>0&&L.l[c-1].t==L.l[c].t) c--; return c; }
/* ---- cover ---- */
static u32*cv,*th_; static struct image cim={0,CV,CV,CV,0,IM_RGB},tim={0,TH,TH,TH,0,IM_RGB}; static void*ch; static int*img; static volatile int got; static int try_; static u32 again_; static int ud[942];
static void shrink(void){ if(!th_) th_=malloc(TH*TH*4); if(!th_) return; for(int y=0;y<TH;y++) for(int x=0;x<TH;x++){ int a=x*CV/TH,b=(x+1)*CV/TH,c=y*CV/TH,d=(y+1)*CV/TH,s0=0,s1=0,s2=0,n=0; for(int j=c;j<d;j++) for(int i=a;i<b;i++){ u32 q=cv[j*CV+i]; s0+=q&255; s1+=q>>8&255; s2+=q>>16&255; n++; } th_[y*TH+x]=0xff000000|s0/n|(s1/n)<<8|(s2/n)<<16; } tim.px=th_; tim.gen=r_gen(); cim.px=cv; cim.gen=r_gen(); }
static void newpic(int ok){ N.pic=ok; if(ok) shrink(); bg_make(ok?cv:0); N.ver++; ui_dirty(); }
static void got_cb(void*u,const u16*path,int ok,int dark){ if(u16eq(path,N.path,260)) got=ok?1:2; }
static void cover_ask(void){ if(N.bt) return; if(!ch) ch=CALL(0x431960,void*,void)(); if(!ch) return; if(!img){ img=CALL(0x43f260,int*,int,int,int)(CV,CV,0); if(!img) return; } got=0; CALL(0x431820,int,void*,void*,const u16*,int*,void*,void*)(ch,0,N.path,img,got_cb,ud); CALL(0x4317e0,int,void*,int)(ch,0); }
void im_copy(u32*d,const int*im,int n){ if(im[4]<2){ const u32*q=(const u32*)im[0]; for(int i=0;i<n;i++) d[i]=q[i]|0xff000000; } else { const u16*q=(const u16*)im[0]; for(int i=0;i<n;i++){ u32 v=q[i]; d[i]=0xff000000|(v>>11)*255/31<<16|((v>>5&63)*255/63)<<8|(v&31)*255/31; } } }
static void cover_drop(void){ if(img) CALL(0x43f340,int,void*)(img); img=0; }
static void cover_take(void){ int g=got; if(!g||N.bt){ got=0; return; } got=0; if(g==2&&try_<3){ try_++; again_=msnow()+500; return; } int ok=g==1&&img&&img[2]==CV&&img[3]==CV; if(ok&&!cv) cv=malloc(CV*CV*4); ok=ok&&cv; if(ok) im_copy(cv,img,CV*CV); cover_drop(); pset(3,(int)N.path); newpic(ok); }
const struct image*song_pic(void){ return N.pic&&cv?&cim:0; } const struct image*song_thumb(void){ return N.pic&&th_?&tim:0; }
/* ---- the player's own song ---- */
static void set(char*o,const char*s){ if(strcmp(o,s)){ snprintf(o,200,"%s",s); N.tver++; ui_dirty(); } }
void bare(const u16*p,char*o,int z){ u16 w[132]; int k=0,b=0; for(int i=0;i<260&&p[i];i++) if(p[i]=='\\') b=i+1; for(int i=b;i<260&&p[i]&&k<130;i++) w[k++]=p[i]; w[k]=0; while(k>0&&w[k]!='.') k--; if(k) w[k]=0; u8s(w,o,z); }
static void info(void){ int F[32],*t=own_t; memset(F,0,sizeof F); memset(t,0,2480); pget(4,F); pget(24,t); CALL(0x42c600,int,void*,void*)(t,F); char q[200]; u8s((u16*)((char*)t+524),q,200); if(!*q) bare(N.path,q,200); set(N.t,q); u8s((u16*)((char*)t+1324),q,200); set(N.a,q); u8s((u16*)((char*)t+1068),q,200); set(N.al,q);
    char f[12]; memset(f,0,12); const char*nm=(const char*)F[6]; if((u32)nm>0x400000&&(u32)nm<0x80000000) for(int i=0;i<11&&nm[i]>32&&nm[i]<127;i++) f[i]=nm[i]; if(*f){ strcpy(N.fmt,f); N.rate=F[3]; N.bits=*(u8*)(F+4); } N.start=pgi(13); N.dur=pgi(14)-N.start; int v=is_fav(t); if(v!=N.fav){ N.fav=v; ui_dirty(); } }
int is_fav(void*r){ return CALL(0x6d0d80,int,const char*,void*)((const char*)0x922d94,r)==1; }
void fav_set(void*r,int on){ int*t=r; if(!on) CALL(0x6d84a0,int,const u16*,void*)((const u16*)0x924dac,r); else { *((u8*)r+2404)|=t[602]<<4; CALL(0x6d8100,int,int,int,void*,int)(11,0,r,0); } if(N.has&&!N.bt&&u16eq((u16*)(t+1),N.path,260)) N.fav=on; ui_dirty(); }
void song_fav(void){ if(!N.has||N.bt) return; info(); if(N.path[0]=='c'&&N.path[1]==':') return; fav_set(own_t,!N.fav); }
void song_refresh(void){ if(N.has&&!N.bt) info(); }
static u32 seekt;
void song_seek(int ms){ if(N.bt||!CALL(0x42c080,int,void)()||N.dur<=0) return; if(ms>N.dur-600) ms=N.dur-600; if(ms<0) ms=0; N.pos=ms; seekt=msnow()|1; CALL(0x42c340,int,int)(N.start+ms); ui_dirty(); }
static void own_poll(void){ static int nag; static u32 ag; int*t=own_t; static u16 p_[262]; static int tb[620]; tb[1]=0; pget(24,tb); u16*now=(u16*)(tb+1); (void)p_; int s=pgi(13),i=pgi(22); N.cnt=pgi(8); int has=now[0]&&N.cnt>0; if(has!=N.has){ N.has=has; N.ver++; ui_dirty(); } if(!has) return; int np=!u16eq(now,N.path,260);
    if(np||s!=N.start||i!=N.idx){ if(np){ memcpy(N.path,now,520); *N.fmt=0; } N.idx=i; info(); nag=2; ag=msnow()+350; L.ok=0; N.ver++; ui_dirty(); if(np){ try_=0; again_=0; if(!cv) newpic(0); cover_ask(); } }
    else if(nag&&(int)(msnow()-ag)>=0){ nag--; ag=msnow()+1200; info(); }
    int st=CALL(0x42bec0,int,void)(),pl=st==0; if(pl!=N.play){ N.play=pl; ui_dirty(); if(pl&&!nag){ nag=1; ag=msnow()+500; } }
    int p=pgi(6)-N.start; if(p<0) p=0; if(seekt&&msnow()-seekt<900) p=MAX(N.pos,p); else seekt=0; if(p/1000!=N.pos/1000) N.tick++; N.pos=p; (void)t; }
/* ---- the phone's ---- */
static struct{ int seq,conn; u32 t,mt,mtn,stamp,pos,sent; u64 ino; } BN;
static void bt_send(const char*c){ struct{ u16 f; char p[14]; }a={1,"/tmp/bt_ctl"}; int f=S3(4183,1,1|0x80080,0); if(f<0) return; long r=rsc(4180,f,(long)c,strlen(c),0,(long)&a,14); (void)r; k_close(f); }
static u32 mono(void){ long t[2]={0,0}; S2(4263,1,t); return (u32)t[0]*1000u+(u32)(t[1]/1000000); }
static int bt_cover(void){ int f=k_open("/tmp/bt_cover.raw",0,0),ok=0; if(f<0) return 0; if(!cv) cv=malloc(CV*CV*4); if(cv){ int n=0,r; while(n<CV*CV*4&&(r=k_read(f,(u8*)cv+n,CV*CV*4-n))>0) n+=r; ok=n==CV*CV*4; } k_close(f); return ok; }
static void bt_enter(void){ memset(&BN,0,sizeof BN); N.bt=1; seekt=0; *N.fmt=0; N.fav=0; N.idx=-1; N.start=N.dur=N.pos=N.play=0; N.al[0]=0; set(N.t,T("蓝牙音频","Bluetooth audio")); set(N.a,""); N.path[0]=0; N.has=1; L.ok=0; newpic(0); }
static void bt_leave(void){ N.bt=0; N.has=N.play=0; N.path[0]=0; N.idx=-1; N.t[0]=N.a[0]=0; N.start=N.dur=N.pos=0; newpic(0); }
static void cut(char*o,const char*s){ snprintf(o,197,"%s",s); int z=strlen(o); if(z>190){ while(z&&((u8)o[z-1]&0xc0)==0x80) z--; if(z&&(u8)o[z-1]>=0xc0) z--; o[z]=0; } }
static void bt_poll(void){ u32 n=msnow(); if(!N.bt) bt_enter(); struct kst s; if(k_stat("/tmp/bt_np",&s)<0){ if(BN.ino) bt_enter(); } else if(s.ino!=BN.ino||s.mt!=BN.mt||s.mtn!=BN.mtn){ static char b[1100]; int f=k_open("/tmp/bt_np",0,0),r=f<0?-1:k_read(f,b,sizeof b-1); if(f>=0) k_close(f); if(r>0){ b[r]=0; BN.ino=s.ino; BN.mt=s.mt; BN.mtn=s.mtn;
            int c=0,st_=0,cs=0; u32 p=0,d=0,sp=0; if(sscanf(b,"%d %d %u %u %u %d",&c,&st_,&p,&d,&sp,&cs)==6){ char*q=strchr(b,'\n'),*x[3]={"","",""}; for(int i=0;i<3&&q;i++){ x[i]=++q; q=strchr(q,'\n'); if(q) *q=0; } char o[200]; cut(o,c&&*x[0]?x[0]:T("蓝牙音频","Bluetooth audio")); set(N.t,o); cut(o,c?x[1]:""); set(N.a,o);
                int pl=c&&(st_==1||st_==3||st_==4); if(n-BN.sent>900||pl==N.play||!BN.sent){ if(pl!=N.play){ N.play=pl; ui_dirty(); } BN.pos=p+(pl?mono()-sp:0); BN.stamp=n; } N.dur=d>86400000?0:d; if(!c) cs=0; if(cs!=BN.seq){ BN.seq=cs; newpic(cs&&bt_cover()); } } } }
    int p=BN.pos+(N.play?(int)(n-BN.stamp):0); if(N.dur&&p>N.dur) p=N.dur; if(p<0) p=0; if(p/1000!=N.pos/1000) N.tick++; N.pos=p; }
void bt_toggle(void){ int on=!N.play; bt_send(on?"play":"pause"); if(N.bt){ u32 n=msnow(); N.play=on; BN.pos=N.pos; BN.stamp=n; BN.sent=n; ui_dirty(); } } void bt_skip(int d){ bt_send(d>0?"next":"prev"); }
/* ---- for everybody ---- */
static void cmd(int c,int a){ CALL(0x42b0e0,int,int,int)(c,a); }
void song_cmd(int c){ if(N.bt){ if(c) bt_skip(c); else bt_toggle(); return; } if(!N.has) return; if(c) cmd(c>0?2:1,0x10002); else if(CALL(0x42bec0,int,void)()==0) cmd(6,1); else cmd(5,0); poll_soon=1; }
void song_now(struct song*s){ s->has=N.has; s->play=N.has&&N.play; s->pos=N.pos; s->dur=N.dur; s->bt=N.bt; s->t=N.t; s->a=N.a; s->cover=N.has?song_thumb():0; }
void song_pass(void){ static u32 t; u32 n=msnow(); cover_take(); if(again_&&(int)(n-again_)>=0){ again_=0; cover_ask(); } if(!home_ctx||(!poll_soon&&n-t<(s_screen()?(N.play?160u:240u):900u))) return; t=n; poll_soon=0; int bt=con_bt(); if(bt) bt_poll(); else { if(N.bt) bt_leave(); own_poll(); } static int k,tv; int tick=N.tick; if(tick!=tv){ tv=tick; if(N.watch&&s_screen()) ui_dirty(); } static int wasbt=-1; if(bt!=wasbt){ if(wasbt>=0) player_mode(bt); wasbt=bt; } (void)k; }
int play_list(const u16*path,int i,int n){ if(n<=0) return -1; pset(23,0); pset(21,(int)path); pset(8,n); poll_soon=1; return CALL(0x432800,int,int,int,int)(i,-1,0x10002); }
void play_mode(int m){ CALL(0x42aae0,int,int,int,int)(10,m,0); sset(26,m); ui_dirty(); }
