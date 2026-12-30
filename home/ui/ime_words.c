/* The words behind the keyboard: pinyin letters -> characters. Whole syllables, their beginnings, first letters; sentences are put together from words.
 * Dictionary: /usr/resource/ime/pinyin.dat (ime/mk.py), read where it lies; what was chosen before comes first: /data/ime_user. Included by ime.c. */
#define PYN 40
#define CDN 180
#define CGR 160
struct cand{ u16 w[14]; u8 n,len; short sc; };            /* a word, how many letters it takes */
static struct{ int nc; struct cand*c; char py[PYN+4]; int np; char rk[PYN+4],rw[64]; } IM;
/* ---------------- dictionary ---------------- */
static struct{ const u8*m; u32 z; int ns,np,nt; const char(*sy)[8]; const u32*ix; const u16(*pr)[2],(*tr)[2]; const u16*b; } PD;
#define UDN 96
static struct ud{ char k[24]; char w[36]; u16 n,t; } *UD; static int ud_n,ud_dirty; static u16 ud_t;
static void pd_open(void){ if(!PD.m){ static const char fn[]="/usr/resource/ime/pinyin.dat"; struct kst s; int f=k_open(fn,0,0); if(f>=0){ if(!k_stat(fn,&s)&&s.size>1000){ long p=rsc(4210,0,s.size,1,2,f,0); if(p>0||p<-4096){ const u8*m=(const u8*)p; const u32*h=(const u32*)m; u32 z=(u32)s.size; if(!memcmp(m,"PY01",4)&&h[1]<=420&&h[2]<20000&&h[4]<9000&&24+h[1]*8+(h[1]+1)*4+h[2]*4+h[4]*4+h[3]*2<=z){ PD.m=m; PD.z=z; PD.ns=h[1]; PD.np=h[2]; PD.nt=h[4]; m+=24; PD.sy=(void*)m; m+=PD.ns*8; PD.ix=(void*)m; m+=(PD.ns+1)*4; PD.pr=(void*)m; m+=PD.np*4; PD.tr=(void*)m; m+=PD.nt*4; PD.b=(void*)m; } else S2(4091,p,s.size); } } k_close(f); } }
    if(!UD&&(UD=calloc(UDN,sizeof*UD))){ int f=k_open("/data/ime_user",0,0); ud_n=0; if(f>=0){ int r=(int)S3(4003,f,UD,UDN*sizeof*UD); k_close(f); if(r>0) ud_n=r/sizeof*UD; for(int i=0;i<ud_n;i++){ UD[i].k[23]=0; UD[i].w[35]=0; if(UD[i].t>ud_t) ud_t=UD[i].t; } } } }
static void pd_close(void){ if(UD&&ud_dirty){ int f=k_open("/data/ime_user.new",0x301,0644); if(f>=0){ int z=ud_n*sizeof*UD,ok=S3(4004,f,UD,z)==z; k_close(f); if(ok) S2(4038,"/data/ime_user.new","/data/ime_user"); } } ud_dirty=0; free(UD); UD=0; ud_n=0; if(PD.m) S2(4091,PD.m,PD.z); memset(&PD,0,sizeof PD); free(IM.c); IM.c=0; IM.nc=0; }
/* what a syllable makes of the letters from p on: low 3 bits letters of a whole one, 8: the letters end inside it, 16: its first letter is there, 32: zh ch sh are */
static u8 mt[PYN][420]; static char q_[PYN+4]; static int qn; static u8 qb[PYN+1];      /* letters without the marks between syllables; qb: a mark lies before this one */
static void mt_make(void){ qn=0; memset(qb,0,sizeof qb); for(int i=0;i<IM.np;i++) if(IM.py[i]=='\'') qb[qn]=1; else q_[qn++]=IM.py[i]; q_[qn]=0;
    for(int p=0;p<qn;p++) for(int s=0;s<PD.ns;s++){ const char*y=PD.sy[s]; int k=0,f=0; while(y[k]&&p+k<qn&&y[k]==q_[p+k]&&!(k&&qb[p+k])) k++; if(!k){ mt[p][s]=0; continue; } if(!y[k]) f=k; else if(p+k==qn) f=8; f|=16; if(k>1&&y[1]=='h') f|=32; mt[p][s]=f; } }
static int cbest,ccost;
static void mrec(const u16*e,int n,int k,int p,int c){ if(k==n){ if(p>cbest||(p==cbest&&c<ccost)){ cbest=p; ccost=c; } return; } if(p>=qn) return; u8 f=mt[p][PD.pr[e[k]][0]]; if(!f) return; if(f&7){ mrec(e,n,k+1,p+(f&7),c); if(cbest==qn&&ccost==c) return; } if(f&8) mrec(e,n,k+1,qn,c+8); if(f&32) mrec(e,n,k+1,p+2,c+18); if(f&16&&(f&7)!=1) mrec(e,n,k+1,p+1,c+20); }
static int c_better(const struct cand*a,const struct cand*b){ return a->len!=b->len?a->len>b->len:a->sc>b->sc; }
static void c_put(const struct cand*x){ if(!IM.c) return; int n=IM.nc; for(int i=0;i<n;i++) if(IM.c[i].n==x->n&&!memcmp(IM.c[i].w,x->w,x->n*2)){ if(!c_better(x,IM.c+i)) return; memmove(IM.c+i,IM.c+i+1,(n-i-1)*sizeof*x); n=--IM.nc; break; } if(n==CDN){ if(!c_better(x,IM.c+n-1)) return; n--; } int i=n; while(i>0&&c_better(x,IM.c+i-1)){ IM.c[i]=IM.c[i-1]; i--; } IM.c[i]=*x; IM.nc=n+1; }
static int u8w(const char*s,u16*o,int z){ int n=0; while(*s&&n<z) o[n++]=utf(&s); return n; }
static void w8(const u16*w,int n,char*o){ int k=0; for(int i=0;i<n;i++){ u32 u=w[i]; if(u<0x80) o[k++]=u; else if(u<0x800){ o[k++]=0xc0|u>>6; o[k++]=0x80|(u&63); } else { o[k++]=0xe0|u>>12; o[k++]=0x80|(u>>6&63); o[k++]=0x80|(u&63); } } o[k]=0; }
static u16 trad(u16 c){ int a=0,b=PD.nt; while(a<b){ int m=(a+b)/2; if(PD.tr[m][0]<c) a=m+1; else b=m; } return a<PD.nt&&PD.tr[a][0]==c?PD.tr[a][1]:c; }
/* the cheapest way from every place to the end in whole words */
static void sentence(void){ static int co[PYN+1]; static const u16*wd[PYN+1]; static u8 to[PYN+1]; co[qn]=0; for(int p=qn-1;p>=0;p--){ co[p]=1<<20; for(int s=0;s<PD.ns;s++) if(mt[p][s]&15) for(u32 i=PD.ix[s];i<PD.ix[s+1];){ const u16*e=PD.b+i+1; int h=e[-1],n=h&7,w=h>>3; i+=n+1; int q=p,c=41-w+(n==1?3:0),k=0; for(;k<n&&q<qn;k++){ u8 f=mt[q][PD.pr[e[k]][0]]; if(f&7) q+=f&7; else if(f&8){ q=qn; c+=6; } else break; } if(k==n&&co[q]+c<co[p]){ co[p]=co[q]+c; wd[p]=e; to[p]=q; } } }
    if(co[0]>=1<<20) return; struct cand x; x.n=0; int nw=0; for(int p=0;p<qn;p=to[p],nw++){ int n=wd[p][-1]&7; for(int i=0;i<n;i++) if(x.n<14) x.w[x.n++]=PD.pr[wd[p][i]][1]; else return; } if(nw<2) return; x.len=qn; x.sc=IM.nc&&IM.c[0].len==qn&&IM.c[0].sc>0?IM.c[0].sc-1:400; c_put(&x); }
static void look(void){ IM.nc=0; if(!IM.np) return; if(!IM.c&&!(IM.c=malloc(CDN*sizeof*IM.c))) return; if(!PD.m) return; mt_make(); if(!qn) return; int tw_=gset(5)==1;
    for(int s=0;s<PD.ns;s++) if(mt[0][s]) for(u32 i=PD.ix[s];i<PD.ix[s+1];){ const u16*e=PD.b+i+1; int h=e[-1],n=h&7,w=h>>3; i+=n+1; if(n>qn) continue; cbest=0; ccost=9999; mrec(e,n,0,0,0); if(!cbest) continue; struct cand x; x.n=n; x.len=cbest; x.sc=w*4-ccost; if(IM.nc==CDN&&!c_better(&x,IM.c+CDN-1)) continue; for(int k=0;k<n;k++) x.w[k]=PD.pr[e[k]][1]; c_put(&x); }
    if(!IM.nc||IM.c[0].len<qn||IM.c[0].sc<60) sentence();
    for(int i=0;i<ud_n;i++){ int k=strlen(UD[i].k); if(k&&k<=qn&&!strncmp(UD[i].k,q_,k)){ struct cand x; x.n=u8w(UD[i].w,x.w,14); x.len=k; x.sc=500+(UD[i].n>200?200:UD[i].n); c_put(&x); } }
    if(tw_) for(int i=0;i<IM.nc;i++) for(int k=0;k<IM.c[i].n;k++) IM.c[i].w[k]=trad(IM.c[i].w[k]); }
/* remember a choice; the one that has not been used for the longest time makes room */
static void learn(void){ if(!UD||!IM.rk[0]||!IM.rw[0]||strlen(IM.rk)>23||strlen(IM.rw)>35) return; int o=0; if(++ud_t==0) ud_t=1; for(int i=0;i<ud_n;i++) if(!strcmp(UD[i].k,IM.rk)&&!strcmp(UD[i].w,IM.rw)){ UD[i].n++; UD[i].t=ud_t; ud_dirty=1; return; } if(ud_n<UDN) o=ud_n++; else for(int i=1;i<UDN;i++) if((u16)(ud_t-UD[i].t)>(u16)(ud_t-UD[o].t)) o=i; memset(UD+o,0,sizeof*UD); strcpy(UD[o].k,IM.rk); strcpy(UD[o].w,IM.rw); UD[o].n=1; UD[o].t=ud_t; ud_dirty=1; }
