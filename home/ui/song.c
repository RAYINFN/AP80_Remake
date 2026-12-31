/* The song that is playing: a file that the service apd plays, or the one a phone plays over Bluetooth. Names, times, cover, words; and the commands for it. */
#include "ui.h"
#include "sys.h"
#include "apps.h"
#include "song.h"
#include "back.h"
#include <stdarg.h>
int poll_soon; struct now N; struct words L;
/* ---- the service ---- */
struct aps AP; static u32 ap_seen; void apd(const char*f,...){ static char b[600]; va_list v; va_start(v,f); int n=vsnprintf(b,sizeof b,f,v); va_end(v); struct{ u16 f; char p[15]; }a={1,"/tmp/apd.sock"}; int s=S3(4183,1,1|0x80080,0); if(s<0) return; for(int i=0;i<20;i++){ long r=rsc(4180,s,(long)b,MIN(n,599),0,(long)&a,16); if(r!=-11) break; nap(3); } k_close(s); poll_soon=1; }
int apd_up(void){ return ap_seen!=0; }
static int num(const char**p){ const char*q=*p; int v=atoi(q); while(*q&&*q!=' '&&*q!='\n') q++; while(*q==' ') q++; *p=q; return v; } static const char*nl(const char*p){ p=strchr(p,'\n'); return p?p+1:""; }
/* 1: something new */
static int ap_read(void){ static u64 ino; static u32 mt,mn; struct kst s; if(k_stat("/tmp/apd.st",&s)<0){ if(ap_seen){ ap_seen=0; memset(&AP,0,sizeof AP); ino=0; return 1; } return 0; } if(s.ino==ino&&s.mt==mt&&s.mtn==mn) return 0; static char b[2600]; int n=slurp("/tmp/apd.st",b,sizeof b); if(n<=0) return 0; ino=s.ino; mt=s.mt; mn=s.mtn; int was=ap_seen!=0; ap_seen=1; const char*p=b; AP.pos=num(&p); AP.t=strtoul(p,0,10); p=nl(p); AP.st=num(&p); AP.idx=num(&p); AP.n=num(&p); AP.ended=num(&p); AP.bad=num(&p); AP.ser=num(&p); AP.src=num(&p); AP.bt=num(&p); p=nl(p); AP.rate=num(&p); AP.src_rate=num(&p); AP.bits=num(&p); AP.br=num(&p); AP.lrc=num(&p); AP.len=num(&p); AP.dry=num(&p); p=nl(p); snprintf(AP.kind,16,"%.*s",(int)strcspn(p,"\n"),p); p=nl(p); snprintf(AP.path,sizeof AP.path,"%.*s",(int)strcspn(p,"\n"),p); p=nl(p); AP.fm=num(&p); AP.rssi=num(&p); AP.snr=num(&p); AP.busy=num(&p); AP.at=num(&p); AP.ok=num(&p); AP.nst=num(&p); AP.nst=CLAMP(AP.nst,0,60); for(int i=0;i<AP.nst;i++) AP.sta[i]=num(&p); p=nl(p); AP.ur=num(&p); AP.ub=num(&p); if(!was) snd_all(); return 1; }
/* ---- volume ---- the chip knows steps of half a dB, 0 is the loudest. One table for each gain */
static const u8 vt[2][101]={{255,188,178,168,158,154,150,146,142,138,136,134,132,130,128,126,124,122,120,118,116,114,112,110,108,106,104,102,100,98,96,94,92,90,88,86,84,82,80,78,76,74,72,70,68,67,66,65,64,63,62,61,60,59,58,57,56,55,54,53,52,51,50,49,48,47,46,45,44,43,42,41,40,39,38,37,36,35,34,33,32,31,30,29,28,27,26,25,24,23,22,21,20,19,18,17,16,15,14,13,12},
 {255,176,166,156,146,142,138,134,130,126,124,122,120,118,116,114,112,110,108,106,104,102,100,98,96,94,92,90,88,86,84,82,80,78,76,74,72,70,68,66,64,62,60,58,56,55,54,53,52,51,50,49,48,47,46,45,44,43,42,41,40,39,38,37,36,35,34,33,32,31,30,29,28,27,26,25,24,23,22,21,20,19,18,17,16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0}};
/* the line output has a fixed volume. Balance: the other side becomes quieter, 1 dB a step */
void snd_volume(void){ int v=vol_get(),lo=lineout(),g=gset(21)!=0,l,r; if(lo) l=r=vt[1][95]; else { l=r=vt[g][CLAMP(v,0,100)]; int b=CLAMP(gset(20),-10,10); if(v){ if(b>0) l=MIN(l+2*b,254); else r=MIN(r-2*b,254); } } int port=lo?1:2; static int o[4]={-1,-1,-1,-1}; int q[4]={l,r,port,v}; (void)o; apd("vol %d %d %d",l,r,port); char c[60]; snprintf(c,60,"vol %d %d %d %d",q[0],q[1],q[2],q[3]); bt_cmd(c); }
void snd_eq(void){ char b[200]; int n=0,k=CLAMP(gset(24),0,8); for(int i=0;i<10;i++) n+=snprintf(b+n,200-n," %d.%d",eq_at(k,i)/2,0); n=0; for(int i=0;i<10;i++){ int v=eq_at(k,i); n+=snprintf(b+n,200-n," %s%d.%d",v<0?"-":"",(v<0?-v:v)/2,(v&1)*5); } apd("eq %d %d%s",gset(57)!=0,eq_pre(k),b); }
void snd_filter(void){
    char cmd[24];
    snprintf(cmd,sizeof cmd,"filter %d",gset(33));
    apd("%s",cmd);
    bt_cmd(cmd);
}
void snd_all(void){ snd_volume(); snd_eq(); snd_filter(); apd("mode %d",gset(26)&3); apd("soft %d",gset(50)!=0); apd("rg %d",gset(48)); apd("rsens %d",gset(76)!=0); apd(bt_out()?"out bt":"out card"); snd_source(); }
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
static void L_free(void){ free(L.l); free(L.b); L.l=0; L.b=0; L.n=0; L.h=0; }
static char*L_file(const char*p,int*n){ struct kst s; if(k_stat(p,&s)<0||s.size<1||s.size>262143) return 0; char*b=calloc(1,s.size+4); if(b) *n=slurp(p,b,s.size+1); return b; }
/* [mm:ss.xx] at *c: its time and the rest of the line, or -1 */
static int L_tag(char**c){ char*z=*c; while(*z==' ') z++; if(*z++!='['||*z<'0'||*z>'9') return -1; int m=0,s=0,f=0,d=0; while(*z>='0'&&*z<='9') m=m*10+*z++-'0'; if(*z++!=':') return -1; while(*z>='0'&&*z<='9') s=s*10+*z++-'0'; if(*z=='.'||*z==':'){ z++; while(*z>='0'&&*z<='9'){ if(d<3){ f=f*10+*z-'0'; d++; } z++; } } while(d++<3) f*=10; if(*z!=']') return -1; *c=z+1; return (m*60+s)*1000+f; }
static int L_cmp(const void*a,const void*b){ const struct ln*x=a,*y=b; return x->t!=y->t?(x->t<y->t?-1:1):x<y?-1:x>y; }
static void L_load(const char*path){ L_free(); L.ok=1; L.timed=0; L.cur=-1; L.s.y=0; L.s.v=0; char p[1110]; int n=0; snprintf(p,1100,"%s",path); char*d=strrchr(p,'.'); if(!d||strchr(d,'/')) d=p+strlen(p); char*b=0; static const char*const x[3]={".lrc",".LRC",".Lrc"}; for(int i=0;i<3&&!b;i++){ strcpy(d,x[i]); b=L_file(p,&n); }
    if(!b&&AP.lrc&&AP.st&&!strcmp(AP.path,path)){ snprintf(p,60,"/tmp/apd.lrc.%d",AP.lrc&3); b=L_file(p,&n); }      /* words inside the music file */
    if(!b||!(b=to_u8(b,n))) return; for(char*q=b;*q;q++) if(*q=='\r') *q='\n'; L.b=b; int cap=2,off=0; for(char*s=b;*s;s++) cap+=*s=='\n'||*s=='['; if(cap>4000) cap=4000; if(!(L.l=malloc(cap*sizeof(struct ln)))){ L_free(); return; }
    char*s=b; if((u8)s[0]==0xef&&(u8)s[1]==0xbb) s+=3; while(*s&&L.n<cap){ char*e=s; while(*e&&*e!='\n') e++; int more=*e; *e=0; if(e>s&&e[-1]=='\r') e[-1]=0; char*c=s; int ts[24],nt=0,t; while(nt<24&&(t=L_tag(&c))>=0) ts[nt++]=t; while(*c==' '||*c=='\t') c++;
        if(nt){ L.timed=1; for(int i=0;i<nt&&L.n<cap;i++){ L.l[L.n].t=ts[i]; L.l[L.n++].s=c; } } else if(!strncmp(c,"[offset:",8)) off=atoi(c+8); else if(*c!='['||!strchr(c,':')){ L.l[L.n].t=-1; L.l[L.n++].s=c; } if(!more) break; s=e+1; }
    int m=0; if(L.timed) for(int i=0;i<L.n;i++) if(L.l[i].t>=0){ L.l[m]=L.l[i]; L.l[m++].t-=off; } if(L.timed){ L.n=m; qsort(L.l,L.n,sizeof(struct ln),L_cmp); }
    m=0; for(int i=0;i<L.n;i++) if(*L.l[i].s||(m&&*L.l[m-1].s)) L.l[m++]=L.l[i]; while(m&&!*L.l[m-1].s) m--; L.n=m;
    int y=0; for(int i=0;i<L.n;i++){ int c=r_wrap(0,0,LW,LS,27,0,L.l[i].s,4,0); L.l[i].h=MAX(c,1)*27+12; L.l[i].y=y; y+=L.l[i].h; } L.h=y; }

void words_load(void){ if(!L.ok) L_load(N.path); }
int words_now(void){ int c=-1; if(!L.timed) return -1; int p=N.pos+250; for(int i=0;i<L.n&&L.l[i].t<=p;i++) c=i; while(c>0&&L.l[c-1].t==L.l[c].t) c--; return c; }
/* ---- cover ---- a helper takes it out of the music file */
static u32*cv,*th_; static struct image cim={0,CV,CV,CV,0,IM_RGB},tim={0,TH,TH,TH,0,IM_RGB};
static void shrink(void){ if(!th_) th_=malloc(TH*TH*4); if(!th_) return; for(int y=0;y<TH;y++) for(int x=0;x<TH;x++){ int a=x*CV/TH,b=(x+1)*CV/TH,c=y*CV/TH,d=(y+1)*CV/TH,s0=0,s1=0,s2=0,n=0; for(int j=c;j<d;j++) for(int i=a;i<b;i++){ u32 q=cv[j*CV+i]; s0+=q&255; s1+=q>>8&255; s2+=q>>16&255; n++; } th_[y*TH+x]=0xff000000|s0/n|(s1/n)<<8|(s2/n)<<16; } tim.px=th_; tim.gen=r_gen(); cim.px=cv; cim.gen=r_gen(); }
static void newpic(int ok){ N.pic=ok; if(ok) shrink(); bg_make(ok?cv:0); N.ver++; ui_dirty(); }
static int cpid,cser; static void cover_ask(void){ static char o[2][40]; if(N.bt) return; if(cpid&&run_alive(cpid)) S2(4037,cpid,15); cser++; int k=cser&1; snprintf(o[k],40,"/tmp/cover.%d",k); k_unlink(o[k]); const char*const v[]={"/usr/bin/wallconv","-m",N.path,o[k],"208",0}; cpid=run_go(v); }
static void cover_take(void){ if(!cpid||run_alive(cpid)) return; cpid=0; if(N.bt) return; char p[40]; snprintf(p,40,"/tmp/cover.%d",cser&1); int f=k_open(p,0,0),ok=0; if(f>=0){ if(!cv) cv=malloc(CV*CV*4); if(cv){ int n=0,r; while(n<CV*CV*4&&(r=k_read(f,(u8*)cv+n,CV*CV*4-n))>0) n+=r; ok=n==CV*CV*4; } k_close(f); k_unlink(p); } newpic(ok); }
const struct image*song_pic(void){ return N.pic&&cv?&cim:0; } const struct image*song_thumb(void){ return N.pic&&th_?&tim:0; }
/* ---- the list that is played ---- it lies in a file that the service reads too; what it was made of is kept, for the next start and for "go on with the next folder" */
#define QF "/tmp/apd.q"
#define LASTF "/data/ap80_last"
static struct{ int v; char name[1000]; } From; int queue_gen; static struct list_ Q; static int q_have=-1;
struct list_*queue(void){ if(q_have!=queue_gen||Q.gen!=lib_gen){ q_have=queue_gen; list_free(&Q); list_make_file(&Q,QF); } return &Q; }
static int q_write(struct list_*l){ int f=k_open(QF ".new",1|0x100|0x200,0644); if(f<0) return -1; static char b[16384]; int n=0,bad=0; struct sref s; for(int i=0;i<l->n&&!bad;i++){ if(!list_song(l,i,&s)) s=(struct sref){-1,"?",0,0}; if(n>16384-1200){ bad=k_write(f,b,n)!=n; n=0; } n+=s.a||s.b?sprintf(b+n,"%.1090s\t%u\t%u\n",s.path,s.a,s.b):sprintf(b+n,"%.1090s\n",s.path); } if(!bad&&n) bad=k_write(f,b,n)!=n; k_close(f); if(bad||k_rename(QF ".new",QF)<0){ k_unlink(QF ".new"); return -1; } queue_gen++; return 0; }
static void take(const struct sref*s); static u32 mine; static void begin(struct list_*l,int i,int pos,int paused){ From.v=l->v; snprintf(From.name,sizeof From.name,"%s",l->name); snd_music(); apd("list " QF " %d %d.%03d %d",i,pos/1000,pos%1000,paused); mine=msnow()|1; struct sref s; if(list_song(l,i,&s)){ N.has=1; N.idx=i; N.cnt=l->n; take(&s); N.pos=pos; N.play=!paused; } poll_soon=1; ui_dirty(); }
int play_list(struct list_*l,int i){ if(l->n<=0||i<0||i>=l->n||q_write(l)<0) return -1; begin(l,i,0,0); return 0; }
/* a file of a folder: the folder is the list */
void play_file(const char*p){ static struct list_ l; char d[1100]; snprintf(d,1100,"%s",p); char*s=strrchr(d,'/'); if(!s) return; *s=0; if(strlen(d)>=sizeof l.name){ toast(T("路径太长","The path is too long")); return; } list_make(&l,V_DIR,d); int i=list_where(&l,p,0); if(i<0||play_list(&l,i)) toast(T("无法播放","Cannot be played")); list_free(&l); }
void play_go(int i){ snd_music(); apd("go %d",i); }
void play_mode(int m){ sset(26,m); apd("mode %d",m&3); ui_dirty(); }
/* kept: where the music was. Written when it pauses, when the device sleeps or is switched off, and at every new song */
void song_keep(int now){ static u32 t; static char l[2400]; if(N.bt||!N.has||(!gset(30)&&now!=2)) return; if(!now&&(int)(msnow()-t)<20000) return; t=msnow(); char b[2400]; int n=snprintf(b,sizeof b,"%d\n%s\n%s\n%u\n%d\n",From.v,From.name,N.path,N.a,now==2||gset(30)==2?N.pos:0); if(!strcmp(b,l)) return; strcpy(l,b); spit(LASTF,b,n); }
static void song_back(void){ static char b[2400]; static int first; if((!gset(30)&&!first)||slurp(LASTF,b,sizeof b)<=0) return; first=1; char*p=b,*w[5]; for(int i=0;i<5;i++){ w[i]=p; p=strchr(p,'\n'); if(!p) return; *p++=0; } struct kst s; if(k_stat(w[2],&s)<0) return; static struct list_ l; list_make(&l,atoi(w[0]),w[1]); u32 a=strtoul(w[3],0,10); int i=list_where(&l,w[2],a); if(i<0){ list_free(&l); return; } if(!q_write(&l)) begin(&l,i,atoi(w[4]),1); list_free(&l); }
/* the list is over: the next folder or album, when that is wanted */
static void song_over(void){ if(gset(26)) return; if(From.v==V_SUB+V_ALBUM&&gset(59)){ static struct list_ g,l; int c=list_make(&g,V_ALBUM,0),i=0; while(i<c&&strcmp(list_group(&g,i,0),From.name)) i++; if(i+1<c){ char n[200]; snprintf(n,200,"%s",list_group(&g,i+1,0)); list_make(&l,V_SUB+V_ALBUM,n); play_list(&l,0); list_free(&l); } list_free(&g); }
    else if(From.v==V_DIR&&gset(34)){ char up[1000],nx[1000]; snprintf(up,1000,"%s",From.name); char*s=strrchr(up,'/'); if(!s||strncmp(up,SD "/",strlen(SD)+1)) return; *s=0; const char*me=s+1; for(int k=0;k<200;k++){ char*o; int c; if(f_list(up,&o,&c)<0) return; const char*n=o,*best=0; for(int i=0;i<c;i++,n+=strlen(n+1)+2) if(*n==4&&n[1]!='.'&&f_cmp(n+1,me)>0&&(!best||f_cmp(n+1,best)<0)) best=n+1; if(!best){ free(o); return; } snprintf(nx,1000,"%s/%s",up,best); free(o); static char keep_[300]; snprintf(keep_,300,"%s",pbase(nx)); me=keep_; if(strlen(nx)>=200) continue; static struct list_ l; list_make(&l,V_DIR,nx); if(l.n){ play_list(&l,0); list_free(&l); return; } list_free(&l); } } }
/* ---- the own song ---- */
static void set(char*o,const char*s){ if(strcmp(o,s)){ snprintf(o,200,"%s",s); u8cut(o,196); N.tver++; ui_dirty(); } }
struct sref song_ref(void){ return (struct sref){N.r,N.path,N.a,N.b}; } int song_is(const char*p,u32 a){ return N.has&&!N.bt&&a==N.a&&!strcmp(p,N.path); }
static void names(void){ struct sref s=song_ref(); char b[200]; set(N.t,sref_t(&s,b,200)); set(N.a_,sref_a(&s)); const struct librec*r=lib_rec(N.r); set(N.al,r?lib_s(r->album):""); }
/* another song: s may point into N */
static void take(const struct sref*s){ int same=N.has&&!N.bt&&!strcmp(s->path,N.path); int piece=same&&s->a!=N.a; if(same&&!piece&&*N.t){ N.r=s->r; names(); return; } if(!same) snprintf(N.path,sizeof N.path,"%s",s->path); N.a=s->a; N.b=s->b; N.r=lib_find(N.path,N.a); const struct librec*r=lib_rec(N.r); N.dur=r?(int)r->dur:0; if(!same) *N.fmt=0; names(); struct sref q=song_ref(); N.fav=ul_has(UL_FAV,&q); L.ok=0; N.ver++; ui_dirty(); if(!same){ if(!cv) newpic(0); cover_ask(); } ul_add(UL_HIS,&q,1,100); }
int is_fav(const struct sref*s){ return ul_has(UL_FAV,s); }
void fav_set(const struct sref*s,int on){ if(on) ul_add(UL_FAV,s,0,0); else ul_del(UL_FAV,s); if(song_is(s->path,s->a)) N.fav=on; ui_dirty(); }
void song_fav(void){ if(!N.has||N.bt) return; struct sref s=song_ref(); fav_set(&s,!N.fav); }
static u32 seekt; void song_seek(int ms){ if(N.bt||N.dur<=0) return; ms=CLAMP(ms,0,MAX(N.dur-600,0)); N.pos=ms; seekt=msnow()|1; apd("seek %d.%03d",ms/1000,ms%1000); ui_dirty(); }
static void own_poll(int fresh){ static int gen,ended=-1,bad,ser; u32 n=msnow(); if(gen!=lib_gen){ gen=lib_gen; if(N.has){ N.r=lib_find(N.path,N.a); names(); } } if(!apd_up()) return; if(mine){ if((int)(n-mine)>1500||(AP.n&&!strcmp(AP.path,N.path))) mine=0; else return; }
    int has=AP.n>0; if(has!=N.has){ N.has=has; if(!has){ N.play=0; *N.path=0; *N.t=*N.a_=0; } N.ver++; ui_dirty(); } if(ended<0) ended=AP.ended; if(AP.ended!=ended){ ended=AP.ended; song_over(); } if(AP.bad!=bad){ if(AP.bad>bad&&!AP.st) toast(T("无法播放","Cannot be played")); bad=AP.bad; } if(!has) return; N.idx=AP.idx; N.cnt=AP.n;
    if(fresh&&(AP.ser!=ser||strcmp(AP.path,N.path))){ ser=AP.ser; struct sref s; struct list_*q=queue(); if(list_song(q,AP.idx,&s)&&!strcmp(s.path,AP.path)) take(&s); else { s=(struct sref){-1,AP.path,0,0}; take(&s); } song_keep(0); }
    if(AP.rate){ N.rate=AP.src_rate; N.bits=AP.bits; N.br=AP.br; if(strcmp(N.fmt,AP.kind)){ strcpy(N.fmt,AP.kind); ui_dirty(); } if(AP.len>0) N.dur=AP.len; if(AP.lrc&&L.ok&&!L.n) { static int tried; if(tried!=AP.ser){ tried=AP.ser; L.ok=0; } } }
    int pl=AP.st==1; if(pl!=N.play&&!(seekt&&(int)(n-seekt)<300)){ N.play=pl; ui_dirty(); if(!pl) song_keep(1); } int p=AP.pos+(pl&&AP.rate?(int)(n-AP.t):0); if(seekt&&(int)(n-seekt)<400) p=N.pos; else seekt=0; if(p<0) p=0; if(N.dur&&p>N.dur) p=N.dur; if(p/1000!=N.pos/1000) N.tick++; N.pos=p; }
/* ---- the phone's ---- */
static struct{ int seq,conn; u32 t,mt,mtn,stamp,pos,sent; u64 ino; } BN;
static void bt_send(const char*c){ struct{ u16 f; char p[14]; }a={1,"/tmp/bt_ctl"}; int f=S3(4183,1,1|0x80080,0); if(f<0) return; long r=rsc(4180,f,(long)c,strlen(c),0,(long)&a,14); (void)r; k_close(f); }
static u32 mono(void){ long t[2]={0,0}; S2(4263,1,t); return (u32)t[0]*1000u+(u32)(t[1]/1000000); }
static int bt_cover(void){ int f=k_open("/tmp/bt_cover.raw",0,0),ok=0; if(f<0) return 0; if(!cv) cv=malloc(CV*CV*4); if(cv){ int n=0,r; while(n<CV*CV*4&&(r=k_read(f,(u8*)cv+n,CV*CV*4-n))>0) n+=r; ok=n==CV*CV*4; } k_close(f); return ok; }
static void bt_enter(void){ memset(&BN,0,sizeof BN); N.bt=1; seekt=0; *N.fmt=0; N.fav=0; N.idx=-1; N.r=-1; N.a=N.b=0; N.dur=N.pos=N.play=0; N.al[0]=0; set(N.t,T("蓝牙音频","Bluetooth audio")); set(N.a_,""); N.path[0]=0; N.has=1; L.ok=0; newpic(0); }
static void bt_leave(void){ N.bt=0; N.has=N.play=0; N.path[0]=0; N.idx=-1; N.t[0]=N.a_[0]=0; N.dur=N.pos=0; newpic(0); }
static void cut(char*o,const char*s){ snprintf(o,197,"%s",s); int z=strlen(o); if(z>190){ while(z&&((u8)o[z-1]&0xc0)==0x80) z--; if(z&&(u8)o[z-1]>=0xc0) z--; o[z]=0; } }
static void bt_poll(void){ u32 n=msnow(); if(!N.bt) bt_enter(); struct kst s; if(k_stat("/tmp/bt_np",&s)<0){ if(BN.ino) bt_enter(); } else if(s.ino!=BN.ino||s.mt!=BN.mt||s.mtn!=BN.mtn){ static char b[1100]; int f=k_open("/tmp/bt_np",0,0),r=f<0?-1:k_read(f,b,sizeof b-1); if(f>=0) k_close(f); if(r>0){ b[r]=0; BN.ino=s.ino; BN.mt=s.mt; BN.mtn=s.mtn;
            int c=0,st_=0,cs=0; u32 p=0,d=0,sp=0; if(sscanf(b,"%d %d %u %u %u %d",&c,&st_,&p,&d,&sp,&cs)==6){ char*q=strchr(b,'\n'),*x[3]={"","",""}; for(int i=0;i<3&&q;i++){ x[i]=++q; q=strchr(q,'\n'); if(q) *q=0; } char o[200]; cut(o,c&&*x[0]?x[0]:T("蓝牙音频","Bluetooth audio")); set(N.t,o); cut(o,c?x[1]:""); set(N.a_,o);
                int pl=c&&(st_==1||st_==3||st_==4); if((int)(n-BN.sent)>900||pl==N.play||!BN.sent){ if(pl!=N.play){ N.play=pl; ui_dirty(); } BN.pos=p+(pl?mono()-sp:0); BN.stamp=n; } N.dur=d>86400000?0:d; if(!c) cs=0; if(cs!=BN.seq){ BN.seq=cs; newpic(cs&&bt_cover()); } } } }
    int p=BN.pos+(N.play?(int)(n-BN.stamp):0); if(N.dur&&p>N.dur) p=N.dur; if(p<0) p=0; if(p/1000!=N.pos/1000) N.tick++; N.pos=p; }
void bt_toggle(void){ int on=!N.play; bt_send(on?"play":"pause"); if(N.bt){ u32 n=msnow(); N.play=on; BN.pos=N.pos; BN.stamp=n; BN.sent=n; ui_dirty(); } } void bt_skip(int d){ bt_send(d>0?"next":"prev"); }
/* ---- for everybody ---- */
void song_cmd(int c){ if(N.bt){ if(c) bt_skip(c); else bt_toggle(); return; } if(!N.has) return; snd_music(); if(c>0) apd("next"); else if(c<0) apd("prev"); else { apd(N.play?"pause":"resume"); N.play=!N.play; seekt=msnow()|1; ui_dirty(); } }
void song_pause(void){ if(!N.bt&&N.has&&N.play){ apd("pause"); N.play=0; song_keep(1); } else apd("pause"); }
void song_now(struct song*s){ s->has=N.has; s->play=N.has&&N.play; s->pos=N.pos; s->dur=N.dur; s->bt=N.bt; s->t=N.t; s->a=N.a_; s->cover=N.has?song_thumb():0; }
/* the card has gone, or is given to the computer: nothing of it may stay open. It is there again: the song is back, paused */
static int back_; void song_away(void){ if(strncmp(N.path,SD "/",strlen(SD)+1)||N.bt) return; song_keep(2); apd("stop"); back_=2; } void song_again(void){ if(back_==2) back_=0; }
/* the service is a child of this program; when it ends without being told it is started again */
static void ap_run(u32 n){ static int pid; static u32 t; if(pid&&run_alive(pid)) return; if(shutting||(t&&(int)(n-t)<1500)) return; t=n|1; if(pid) back_=0; k_unlink("/tmp/apd.st"); ap_seen=0; AP.n=AP.st=0; static const char*const v[]={"/usr/bin/apd","-S",0}; pid=run_go(v); if(pid<0) pid=0; }
void song_pass(void){ static u32 t; u32 n=msnow(); ap_run(n); cover_take(); if(!back_&&apd_up()&&(sd_there()||(n>15000&&!sd_wait()))){ back_=1; if(!N.has&&!con_bt()) song_back(); } if(!poll_soon&&(int)(n-t)<(s_screen()?(N.play?100:160):400)) return; t=n; poll_soon=0; int fr=ap_read(),bt=con_bt(); if(bt) bt_poll(); else { if(N.bt){ bt_leave(); if(AP.n) AP.ser--; } own_poll(fr||!*N.path); } static int tv; if(N.tick!=tv){ tv=N.tick; if(N.watch&&s_screen()) ui_dirty(); } static int wasbt=-1; if(bt!=wasbt){ if(wasbt>=0) player_mode(bt); wasbt=bt; } }
