/* apd -m: looks through the card for music and writes the library (libfmt.h). Files that are already known with the same size and date are not opened again. */
#include "ap80play.h"
#include "../../ui/libfmt.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <libavformat/avformat.h>
#include <libavutil/dict.h>
typedef uint16_t u16;
/* ---- Chinese ---- */
#define TAB "/usr/resource/zh.tab"
static const u16*gbk,*zi; static void tab(void){ int f=open(TAB,O_RDONLY|O_CLOEXEC); if(f<0) return; void*p=mmap(0,48132+41856,PROT_READ,MAP_SHARED,f,0); close(f); if(p!=MAP_FAILED){ gbk=p; zi=gbk+24066; } }
static char*put8(char*o,u32 u){ if(u<0x80) *o++=u; else if(u<0x800){ *o++=0xc0|u>>6; *o++=0x80|(u&63); } else if(u<0x10000){ *o++=0xe0|u>>12; *o++=0x80|(u>>6&63); *o++=0x80|(u&63); } else { *o++=0xf0|u>>18; *o++=0x80|(u>>12&63); *o++=0x80|(u>>6&63); *o++=0x80|(u&63); } return o; }
static u32 get8(const char**s){ const u8*p=(const u8*)*s; u32 c=*p; int n=c<0x80?0:c>=0xf0?3:c>=0xe0?2:c>=0xc0?1:0; if(n){ c&=0x3f>>n; for(int i=1;i<=n;i++){ if((p[i]&0xc0)!=0x80){ n=i-1; c=0xfffd; break; } c=c<<6|(p[i]&63); } } *s+=n+1; return c; }
int is_u8(const char*s){ const u8*p=(const u8*)s; while(*p){ int n=*p<0x80?0:*p>=0xc2&&*p<0xe0?1:*p>=0xe0&&*p<0xf0?2:*p>=0xf0&&*p<0xf5?3:-1; if(n<0) return 0; p++; while(n--) if((*p++&0xc0)!=0x80) return 0; } return 1; }
/* bytes in the Chinese encoding; 0 when they are not */
static int from_gbk(const u8*b,int n,char*o,int z){ char*e=o+z-4,*q=o; int hi=0; for(int i=0;i<n&&q<e;){ if(b[i]<0x80){ *q++=b[i++]; continue; } if(!gbk||i+1>=n||b[i]<0x81||b[i]==0xff||b[i+1]<0x40||b[i+1]==0xff) return 0; u32 u=gbk[(b[i]-0x81)*191+b[i+1]-0x40]; if(!u) return 0; hi++; q=put8(q,u); i+=2; } *q=0; return hi; }
/* a tag as it should be read: old MP3 tags are often Chinese in disguise of Latin letters */
static void clean(const char*s,char*o,int z){ *o=0; if(!s) return; while(*s&&(u8)*s<=32) s++; if(is_u8(s)){ static u8 b[1024]; int n=0,odd=0,run=0,bad=0; for(const char*q=s;*q&&n<1000&&!bad;){ u32 u=get8(&q); if(u>255) bad=1; else { b[n++]=u; if(u>=0x80){ run++; if(run==2){ if(b[n-2]<0xb0||b[n-2]>0xf7||u<0xa1) odd=1; run=0; } } else if(run) odd=1; } } if(run) odd=1; if(!bad&&!odd&&from_gbk(b,n,o,z)) goto end; snprintf(o,z,"%s",s); } else if(!from_gbk((const u8*)s,strlen(s),o,z)){ char*q=o; for(;*s&&q<o+z-3;s++) q=put8(q,(u8)*s); *q=0; }
end:; int k=strlen(o); if(k>=z-1){ while(k&&((u8)o[k-1]&0xc0)==0x80) k--; if(k) k--; o[k]=0; } while(k&&(u8)o[k-1]<=32) o[--k]=0; for(char*q=o;*q;q++) if((u8)*q<32) *q=' '; }
/* order: signs, digits, then letters and Chinese characters together by their sound */
static u32 wt(u32 c){ if(c>='A'&&c<='Z') c+=32; if(c>='a'&&c<='z') return (c-'a'+1)<<16; if(zi&&c>=0x4e00&&c<0x9fa6){ u32 r=zi[26+c-0x4e00]; int i=25; while(i&&zi[i]>r) i--; return ((u32)(i+1)<<16)+1+r; } if(c<0x80) return isdigit((int)c)?0x100+c:c; return (27u<<16)+(c&0xffff); }
static int cmps(const char*a,const char*b){ for(;;){ if(!*a||!*b) return !!*a-!!*b; if(isdigit((u8)*a)&&isdigit((u8)*b)){ while(*a=='0'&&isdigit((u8)a[1])) a++; while(*b=='0'&&isdigit((u8)b[1])) b++; int i=0,j=0; while(isdigit((u8)a[i])) i++; while(isdigit((u8)b[j])) j++; if(i!=j) return i-j; int r=memcmp(a,b,i); if(r) return r; a+=i; b+=j; continue; } u32 x=wt(get8(&a)),y=wt(get8(&b)); if(x!=y) return x<y?-1:1; } }
/* ---- strings, each one kept once ---- */
static char*S; static u32 sn,sc; static u32*hs; static u32 hn,hc;
static u32 str(const char*s){ if(!*s) return 0; u32 h=lib_hash(s); if((hn+1)*2>hc){ u32 c=hc?hc*2:4096,*n=calloc(c,4); for(u32 i=0;i<hc;i++) if(hs[i]){ u32 k=lib_hash(S+hs[i])&(c-1); while(n[k]) k=(k+1)&(c-1); n[k]=hs[i]; } free(hs); hs=n; hc=c; } u32 k=h&(hc-1); while(hs[k]){ if(!strcmp(S+hs[k],s)) return hs[k]; k=(k+1)&(hc-1); } u32 l=strlen(s)+1; if(sn+l>sc){ sc=(sn+l)*3/2+65536; S=realloc(S,sc); } memcpy(S+sn,s,l); hs[k]=sn; hn++; sn+=l; return hs[k]; }
/* ---- files ---- */
struct fe{ char*p; u32 size,mt; }; struct fl{ struct fe*v; int n,c; }; static struct fl M,C; static volatile int stop_;
static void add(struct fl*l,const char*p,const struct stat*s){ if(l->n==l->c) l->v=realloc(l->v,(l->c=l->c?l->c*2:256)*sizeof*l->v); l->v[l->n++]=(struct fe){strdup(p),s->st_size>0xffffffffLL?0xffffffffu:(u32)s->st_size,(u32)s->st_mtime}; }
static int kind_of(const char*n){ const char*x=strrchr(n,'.'); static const char*const e[]={"flac","mp3","wav","w64","aif","aiff","aac","m4a","mp4","m4b","alac","ape","ogg","oga","opus","wv","wma","dsf","dff","tta","tak","caf","mka","mpc"}; if(!x) return 0; x++; for(u32 i=0;i<sizeof e/sizeof*e;i++) if(!strcasecmp(x,e[i])) return 1; return !strcasecmp(x,"cue")?2:0; }
static void walk(char*p,int n,int depth){ if(depth>16||stop_) return; DIR*d=opendir(p); if(!d) return; struct dirent*e; while((e=readdir(d))&&!stop_){ const char*m=e->d_name; if(m[0]=='.'||m[0]=='$'||!strcmp(m,"System Volume Information")||!strcmp(m,"LOST.DIR")||(!depth&&!strcmp(m,"Android"))) continue; int l=strlen(m),k; if(n+l>1000) continue; p[n]='/'; memcpy(p+n+1,m,l+1); int dir=e->d_type==DT_DIR; if(e->d_type==DT_UNKNOWN){ struct stat s; dir=!stat(p,&s)&&S_ISDIR(s.st_mode); } if(dir) walk(p,n+1+l,depth+1); else if((k=kind_of(m))){ struct stat s; if(stat(p,&s)||!S_ISREG(s.st_mode)||!s.st_size) continue; add(k==1?&M:&C,p,&s); } p[n]=0; } p[n]=0; closedir(d); }
/* ---- tags ---- */
static struct librec*R; static int rn,rc; static struct librec*rec(void){ if(rn==rc) R=realloc(R,(rc=rc?rc*2:512)*sizeof*R); memset(R+rn,0,sizeof*R); return R+rn++; }
static AVDictionary*D1,*D2; static const char*tag(const char*k){ AVDictionaryEntry*e=av_dict_get(D1,k,0,0); if(!e) e=av_dict_get(D2,k,0,0); return e?e->value:0; }
static u32 tstr(const char*k){ char b[400]; clean(tag(k),b,sizeof b); return str(b); }
/* MOV and CAF demuxers expose a 12-byte atom header followed by the
 * ALACSpecificConfig. CAF can report a zero container sample size. */
static int audio_bits(const AVCodecParameters *a){
    if(a->codec_id==AV_CODEC_ID_ALAC && a->extradata_size>=36 &&
       a->extradata && !memcmp(a->extradata+4,"alac",4)){
        int bits=a->extradata[12+5];
        if(bits==16 || bits==20 || bits==24 || bits==32) return bits;
    }
    return a->bits_per_raw_sample?a->bits_per_raw_sample:a->bits_per_coded_sample;
}

static char*sheet; static int tags(const char*p,struct librec*r){ char u[1200]; AVFormatContext*f=0; AVDictionary*o=0; free(sheet); sheet=0; snprintf(u,sizeof u,"file:%s",p); av_dict_set(&o,"probesize","300000",0); int e=avformat_open_input(&f,u,0,&o); av_dict_free(&o); if(e<0) return -1; f->max_analyze_duration=AV_TIME_BASE/2; int s=-1; for(u32 i=0;i<f->nb_streams;i++){ if(f->streams[i]->codecpar->codec_type==AVMEDIA_TYPE_AUDIO&&s<0) s=i; else f->streams[i]->discard=AVDISCARD_ALL; }
    AVCodecParameters*a=s<0?0:f->streams[s]->codecpar; int dsd=a&&a->codec_id>=AV_CODEC_ID_DSD_LSBF&&a->codec_id<=AV_CODEC_ID_DSD_MSBF_PLANAR; if(!a||a->sample_rate<1||a->ch_layout.nb_channels<1||(f->streams[s]->duration<=0&&f->duration<=0)){ if(avformat_find_stream_info(f,0)<0||(s=av_find_best_stream(f,AVMEDIA_TYPE_AUDIO,-1,-1,0,0))<0){ avformat_close_input(&f); return -1; } a=f->streams[s]->codecpar; }
    AVStream*t=f->streams[s]; double d=t->duration>0?t->duration*av_q2d(t->time_base):f->duration>0?f->duration/(double)AV_TIME_BASE:0; r->dur=(u32)(d*1000+.5); r->rate=dsd?a->sample_rate*8:a->sample_rate; r->ch=a->ch_layout.nb_channels;
    r->kind=a->codec_id==AV_CODEC_ID_ALAC?LIB_ALAC:a->codec_id==AV_CODEC_ID_AAC?LIB_AAC:LIB_OTHER;
    int b=audio_bits(a);
    r->bits=dsd?1:b<8||b>64?16:b; r->br=d>1?(u32)(r->size*8./d):a->bit_rate>0?a->bit_rate:0;
    D1=f->metadata; D2=t->metadata; r->title=tstr("title"); r->artist=tstr("artist"); if(!r->artist) r->artist=tstr("album_artist"); r->album=tstr("album"); r->genre=tstr("genre"); const char*q=tag("track"); r->track=q?atoi(q):0; q=tag("disc"); r->disc=q?atoi(q):0; q=tag("date"); if(!q) q=tag("year"); r->year=q?atoi(q):0; if((q=tag("cuesheet"))&&strstr(q,"INDEX")) sheet=strdup(q); avformat_close_input(&f); return 0; }
/* ---- cue sheets ---- */
static int find(const char*p){ int a=0,b=M.n-1; while(a<=b){ int m=(a+b)/2,c=strcasecmp(M.v[m].p,p); if(!c) return m; if(c<0) a=m+1; else b=m-1; } return -1; }
static int byp(const void*a,const void*b){ return strcasecmp(((const struct fe*)a)->p,((const struct fe*)b)->p); }
/* the file a sheet means: by its name, else with another ending, else the one that is called like the sheet */
static int target(const char*cue,const char*name){ char b[1300]; const char*s=strrchr(cue,'/'); int n=s?s-cue+1:0; const char*q=strrchr(name,'/'); if(!q) q=strrchr(name,'\\'); if(q) name=q+1; snprintf(b,sizeof b,"%.*s%s",n,cue,name); int i=find(b); if(i>=0) return i; for(int k=0;k<2;k++){ snprintf(b,sizeof b-8,"%.*s%s",n,cue,k?s+1:name); char*d=strrchr(b,'.'); if(!d||d<b+n) d=b+strlen(b); static const char*const e[]={".flac",".ape",".wav",".wv",".tta",".tak",".m4a",".mp3",".dsf",".dff",".alac",".caf",".m4b",".mp4",".mka"}; for(u32 j=0;j<sizeof e/sizeof*e;j++){ strcpy(d,e[j]); if((i=find(b))>=0) return i; } } return -1; }
static void arg(char*l,char*o,int z){ while(*l==' '||*l=='\t') l++; char*e; if(*l=='"'){ l++; e=strrchr(l,'"'); if(e) *e=0; } clean(l,o,z); }
static int*ofm; static void cue(const char*path,char*t,int own){ char hp[400]="",ha[400]="",hg[200]="",tt[400]="",tp[400]="",x[1100]; int fi=own,tr=0,last=-1,lf=-1,year=0; for(char*l=t;l&&*l;){ char*e=strpbrk(l,"\r\n"); if(e) *e++=0; while(*l==' '||*l=='\t') l++; 
        if(!strncasecmp(l,"FILE ",5)&&own<0){ char*q=strrchr(l,' '); if(q&&strrchr(l,'"')<q) *q=0; arg(l+5,x,sizeof x); fi=target(path,x); if(fi>=0&&ofm[fi]<0) fi=-1; if(fi>=0&&R[ofm[fi]].flags&1&&fi!=lf) fi=-1; lf=fi; last=-1; } else if(!strncasecmp(l,"TRACK ",6)){ tr=atoi(l+6); *tt=0; *tp=0; } else if(!strncasecmp(l,"TITLE ",6)) arg(l+6,tr?tt:ha,400); else if(!strncasecmp(l,"PERFORMER ",10)) arg(l+10,tr?tp:hp,400); else if(!strncasecmp(l,"REM GENRE ",10)) arg(l+10,hg,200); else if(!strncasecmp(l,"REM DATE ",9)) year=atoi(l+9);
        else if(!strncasecmp(l,"INDEX 01 ",9)&&fi>=0&&tr){ int m,s,f; if(sscanf(l+9,"%d:%d:%d",&m,&s,&f)==3){ u32 at=(m*60+s)*1000+f*1000/75; struct librec w=R[ofm[fi]]; R[ofm[fi]].flags|=1; if(last>=0&&at>R[last].start){ R[last].end=at; R[last].dur=at-R[last].start; } if(w.dur&&at>=w.dur) goto next; struct librec*r=rec(); *r=w; r->flags=0; r->start=at; r->end=w.dur; r->dur=w.dur>at?w.dur-at:0; r->track=tr; if(!*tt) snprintf(tt,400,"%02d",tr); r->title=str(tt); if(*tp||*hp) r->artist=str(*tp?tp:hp); if(*ha) r->album=str(ha); if(*hg) r->genre=str(hg); if(year) r->year=year; last=r-R; } }
next:   l=e; } if(own>=0||!*t) return; }
/* ---- the old library ---- */
/* Re-probe only possible ALAC containers when upgrading a cached index.
 * The record layout, user lists and all other cached tracks stay intact. */
static int needs_probe(const struct librec *r,const char *path){
    if(r->kind!=LIB_UNPROBED) return 0;
    const char *ext=strrchr(path,'.');
    return ext && (!strcasecmp(ext,".m4a") || !strcasecmp(ext,".m4b") ||
                   !strcasecmp(ext,".mp4") || !strcasecmp(ext,".alac") ||
                   !strcasecmp(ext,".caf") || !strcasecmp(ext,".mka"));
}
static const u8*ol; static const struct libhead*oh; static const struct librec*orec(const char*p,u32 size,u32 mt){ if(!oh) return 0; const struct libhash*h=(void*)(ol+oh->hash); u32 k=lib_hash(p); int a=0,b=oh->n; while(a<b){ int m=(a+b)/2; if(h[m].h<k) a=m+1; else b=m; } for(;a<(int)oh->n&&h[a].h==k;a++){ const struct librec*r=(void*)(ol+oh->rec+h[a].i*sizeof*r); if(!strcmp((char*)ol+r->path,p)&&r->size==size&&r->mtime==mt&&!r->start&&!r->end&&!needs_probe(r,p)) return r; } return 0; }
static const struct librec*V; static int by_t(const void*a,const void*b){ const struct librec*x=V+*(u32*)a,*y=V+*(u32*)b; int r=cmps(S+x->title,S+y->title); if(!r) r=strcmp(S+x->path,S+y->path); return r?r:(int)x->start-(int)y->start; }
static int gk; static u32 gof(const struct librec*r){ return gk==G_ARTIST?r->artist:gk==G_ALBUM?r->album:r->genre; }
static int by_g(const void*a,const void*b){ const struct librec*x=V+*(u32*)a,*y=V+*(u32*)b; u32 p=gof(x),q=gof(y); int r=0; if(p!=q){ if(!p||!q) return p?-1:1; r=cmps(S+p,S+q); if(!r) r=strcmp(S+p,S+q); if(r) return r; } if(gk==G_GENRE) return by_t(a,b); if(gk==G_ARTIST&&x->album!=y->album){ r=cmps(S+x->album,S+y->album); if(r) return r; } if(x->disc!=y->disc) return x->disc-y->disc; if(x->track!=y->track) return x->track-y->track; r=cmps(S+x->path,S+y->path); return r?r:(int)x->start-(int)y->start; }
static int by_h(const void*a,const void*b){ const struct libhash*x=a,*y=b; return x->h!=y->h?x->h<y->h?-1:1:(int)x->i-(int)y->i; }
static void prog(const char*s,int a,int n){ FILE*f=fopen("/tmp/scan.st.new","w"); if(!f) return; fprintf(f,"%s %d %d\n",s,a,n); fclose(f); rename("/tmp/scan.st.new","/tmp/scan.st"); }
static int save(const char*to,int(*w)(FILE*)){ char t[200]; snprintf(t,200,"%s.new",to); FILE*f=fopen(t,"w"); if(!f) return -1; int e=w(f); e|=fflush(f)|ferror(f); if(!e) e=fsync(fileno(f)); fclose(f); if(e||rename(t,to)){ unlink(t); return -1; } return 0; }
static struct libhead H; static struct libgrp*G[G_N]; static u32*O[G_N],*A; static struct libhash*Hh;
static int w_lib(FILE*f){ fwrite(&H,sizeof H,1,f); fwrite(R,sizeof*R,rn,f); fwrite(A,4,H.shown,f); fwrite(Hh,sizeof*Hh,rn,f); for(int g=0;g<G_N;g++){ fwrite(G[g],sizeof(struct libgrp),H.ngrp[g],f); fwrite(O[g],4,H.shown,f); } return fwrite(S,1,sn,f)!=sn; }
static const char*bn(const char*p){ const char*s=strrchr(p,'/'); return s?s+1:p; } static int byn(const void*a,const void*b){ return cmps(bn(((const struct fe*)a)->p),bn(((const struct fe*)b)->p)); }
static void on_term(int s){ stop_=1; }
int scan_main(const char*root){ signal(SIGTERM,on_term); setpriority(PRIO_PROCESS,0,10); syscall(4314,1,0,2<<13|7); av_log_set_level(AV_LOG_QUIET); tab(); S=malloc(sc=65536); S[0]=0; sn=1; prog("look",0,0); char p[1100]; snprintf(p,sizeof p,"%s",root); struct stat rs,ms; if(!stat(root,&rs)&&!stat("/mnt",&ms)&&!strncmp(root,"/mnt/",5)&&rs.st_dev==ms.st_dev){ prog("fail",0,0); return 1; } walk(p,strlen(p),0); if(stop_){ prog("stop",0,0); return 1; }
    { int f=open(LIBF,O_RDONLY|O_CLOEXEC); struct stat s; if(f>=0&&!fstat(f,&s)&&s.st_size>(off_t)sizeof H){ ol=mmap(0,s.st_size,PROT_READ,MAP_PRIVATE,f,0); if(ol==MAP_FAILED) ol=0; else { oh=(void*)ol; if(oh->magic!=LIB_MAGIC||oh->size!=(u32)s.st_size) oh=0; } } if(f>=0) close(f); }
    qsort(M.v,M.n,sizeof*M.v,byp); ofm=malloc((M.n+1)*sizeof*ofm); int fresh=0; for(int i=0;i<M.n&&!stop_;i++){ const struct fe*e=M.v+i; if(!(i&15)) prog("read",i,M.n); const struct librec*q=orec(e->p,e->size,e->mt); struct librec r={0}; free(sheet); sheet=0;
        if(q){ r=*q; r.flags&=2; r.title=str((char*)ol+q->title); r.artist=str((char*)ol+q->artist); r.album=str((char*)ol+q->album); r.genre=str((char*)ol+q->genre); if(r.flags&2) tags(e->p,&r); } else { r.size=e->size; r.mtime=e->mt; fresh++; if(tags(e->p,&r)<0){ ofm[i]=-1; if(access(root,R_OK)){ stop_=1; break; } continue; } }
        r.path=str(e->p); if(!r.title){ char b[400]; snprintf(b,400,"%s",bn(e->p)); char*d=strrchr(b,'.'); if(d&&d>b) *d=0; r.title=str(b); } r.start=r.end=0; if(sheet) r.flags|=2; ofm[i]=rn; *rec()=r; if(sheet){ char*t=sheet; sheet=0; cue(e->p,t,i); free(t); } }
    /* a sheet beside the file comes after one inside it: only files that are still whole */
    for(int i=0;i<C.n&&!stop_;i++){ int f=open(C.v[i].p,O_RDONLY|O_CLOEXEC); if(f<0) continue; static char b[131072],u[196608]; int n=read(f,b,sizeof b-2); close(f); if(n<=0) continue; b[n]=b[n+1]=0; char*t=b; if((u8)b[0]==0xef&&(u8)b[1]==0xbb) t+=3; else if(((u8)b[0]==0xff&&(u8)b[1]==0xfe)||((u8)b[0]==0xfe&&(u8)b[1]==0xff)){ int be=(u8)b[0]==0xfe; char*o=u; for(int k=2;k+1<n&&o<u+sizeof u-4;k+=2) o=put8(o,(u8)b[k+!be]<<8|(u8)b[k+be]); *o=0; t=u; } else if(!is_u8(b)&&from_gbk((u8*)b,n,u,sizeof u)) t=u; cue(C.v[i].p,t,-1); }
    if(stop_){ prog("stop",0,0); return 1; } prog("sort",0,0); V=R; A=malloc(rn*4+4); u32 m=0; for(int i=0;i<rn;i++) if(!(R[i].flags&1)) A[m++]=i; qsort(A,m,4,by_t); H.magic=LIB_MAGIC; H.n=rn; H.shown=m; for(gk=0;gk<G_N;gk++){ u32*o=O[gk]=malloc(m*4+4); memcpy(o,A,m*4); qsort(o,m,4,by_g); G[gk]=malloc((m+1)*sizeof(struct libgrp)); u32 k=0; for(u32 i=0;i<m;i++){ u32 v=gof(R+o[i]); if(!k||G[gk][k-1].name!=v) G[gk][k++]=(struct libgrp){v,i,0}; G[gk][k-1].n++; } H.ngrp[gk]=k; }
    Hh=malloc(rn*sizeof*Hh+8); for(int i=0;i<rn;i++) Hh[i]=(struct libhash){lib_hash(S+R[i].path),i}; qsort(Hh,rn,sizeof*Hh,by_h);
    u32 at=sizeof H; H.rec=at; at+=rn*sizeof*R; H.all=at; at+=m*4; H.hash=at; at+=rn*sizeof*Hh; for(int g=0;g<G_N;g++){ H.grp[g]=at; at+=H.ngrp[g]*sizeof(struct libgrp); H.ord[g]=at; at+=m*4; } H.str=at; H.size=at+sn; for(int i=0;i<rn;i++){ struct librec*r=R+i; r->path+=at; r->title+=at; r->artist+=at; r->album+=at; r->genre+=at; } for(int g=0;g<G_N;g++) for(u32 i=0;i<H.ngrp[g];i++) G[g][i].name+=at;
    int e=save(LIBF,w_lib); prog(e?"fail":"done",m,fresh); return e?1:0; }
