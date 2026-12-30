/* Dialogs and notices that the player opens by itself (questions about headphones, the card, Bluetooth, resets ...). Its window stays unseen: its views are read into a
 * description, a dialog of ours shows that, and what is chosen goes to the player's own views. Included by sys.c. */
enum{ K_TEXT=1,K_CHECK,K_SLIDE,K_OPT,K_ROW,K_PROG,K_RING,K_CARDS,K_SEG,K_COL,K_BIG,K_INFO,K_EDIT };
#define SDN 14
struct sc{ u8 k,on,red,dis; short id,y,h; float v; char s[80],r[40]; };
struct sb{ short id; u8 st; char s[40]; };
struct sm{ int kind,nc,nb,w,h,by,y1,pop,px,py; char t[240],b[600]; struct sc c[SDN]; struct sb n[4]; };
struct sd{ int*d,*l,*v; char nm[80]; int st,hold,far,ok,ch; u32 t; struct sm m; int*vc[SDN],*vi[SDN],*vt[SDN],*vb[4],*vs[3]; u8 on0[SDN]; float v0[SDN]; };
static struct sd D_; static int d_wait;
static int sd_parts(const char*s){ int n=1; while(*s) n+=*s++=='|'; return n; }
/* ---- a dialog of the player ---- */
static int kid(int*l,int i){ int**p=((int**(*)(void*,int))l[11])(l,i); return p?(int)*p:0; }
static int kids(int*l){ return l?((int(*)(void*))l[12])(l):0; }
static int v_tv(const int*v){ return v[100]==0x45b620; } static int v_iv(const int*v){ return v[96]==0x458f60; } static int v_pb(const int*v){ return v[126]==0x45adc0; }
static void v_txt(const int*v,char*o,int z){ const unsigned short*s=(void*)v[115]; int n=v[117],k=0; for(int i=0;s&&i<n&&s[i]&&k<z-4;i++){ u32 u=s[i]; if(u<0x80) o[k++]=u; else if(u<0x800){ o[k++]=0xc0|u>>6; o[k++]=0x80|(u&63); } else { o[k++]=0xe0|u>>12; o[k++]=0x80|(u>>6&63); o[k++]=0x80|(u&63); } } while(k&&(o[k-1]==' '||o[k-1]=='\n')) k--; o[k]=0; }
static const char*v_suf(const int*v){ const char*n=(const char*)v+32,*r=n; for(const char*p=n;*p;p++) if((!strncmp(p,"vg_",3)||!strncmp(p,"tv_",3)||!strncmp(p,"iv_",3))&&(p==n||p[-1]=='_')){ r=p+3; break; } return r; }
static int is1(const char*s,const char*l){ int n=strlen(s); const char*p=l; while((p=strstr(p,s))){ if((p==l||p[-1]==' ')&&(p[n]==' '||!p[n])) return 1; p+=n; } return 0; }
/* all=1: also what is hidden now (for the room it may need later) */
static void na_read(struct sd*s,struct sm*m,int all){ memset(m,0,sizeof *m); m->kind=1; int*L=(int*)s->v[63],n=kids(L); struct{ int*v,y; } tx[10]; int nt=0,bx[4],ncf=0,val=0; int*rem=0,*vv=0; struct{ int y,i; } od[SDN]; const char*nm=s->nm; int bk=!strcmp(nm,"book_setting"); int seg=-1,col=-1;
#define ADD(K,Y,V,I) struct sc*c=m->c+m->nc; if(m->nc>=SDN) continue; c->k=K; s->vc[m->nc]=V; s->vi[m->nc]=I; s->vt[m->nc]=0; od[m->nc].y=Y; od[m->nc].i=m->nc; c->id=0; m->nc++
    for(int i=0;i<n;i++){ int*v=(int*)kid(L,i); if(!v||(v[68]&&!all)) continue; const char*sf=v_suf(v);
        if(v_pb(v)){ ADD(K_SLIDE,v[33],v,0); float a=((float*)v)[99],b=((float*)v)[100]; c->v=a>0?b/a:0; if(c->v<0||c->v!=c->v) c->v=0; if(c->v>1) c->v=1; c->dis=!v[104]; val=1; }
        else if(v_iv(v)){ if(is1(sf,"select type key")){ ADD(K_CHECK,v[33]+v[35]/2-1000,v,v); od[m->nc-1].y=v[33]; c->on=v[100]==1; } else if(is1(sf,"loading")||!strcmp((char*)v+32,"iv_update_icon")){ if(!strcmp(nm,"music_update")){ ADD(K_RING,v[33],v,0); (void)c; } } else if(!strcmp(sf,"warning")) snprintf(m->b,600,"%s",T("请确认耳机与输出接口匹配，否则可能损坏设备。","Make sure that the headphones match this output, otherwise something may be damaged.")); }
        else if(v_tv(v)){ if(!strcmp(sf,"title")){ v_txt(v,m->t,240); continue; } if(!strcmp(sf,"val")){ vv=v; continue; } if(!strcmp(sf,"remain_time")){ rem=v; continue; }
            if(bk&&sf[1]==0&&sf[0]>='0'&&sf[0]<='3'){ if(col<0){ ADD(K_COL,v[33],v,0); (void)c; col=m->nc-1; } struct sc*c=m->c+col; ((u32*)c->r)[c->red++]=v[60]?v[60]&0xffffff:v[59]&0xffffff; continue; }
            if(m->nb<4&&(is1(sf,"yes no back exit cancel cover ignore reserve")||(v[78]&&!is1(sf,"type key rm_data ask_more warning"))||(!strcmp(sf,"sure")&&strstr(nm,"_timer")))){ struct sb*b=m->n+m->nb; v_txt(v,b->s,40); s->vb[m->nb]=v; bx[m->nb]=v[32]; b->st=is1(sf,"yes sure cover")?1:0; b->id=100+m->nb; m->nb++; continue; }
            if(bk&&!strcmp(sf,"fontzise_title")){ ADD(K_TEXT,v[33],v,0); v_txt(v,c->s,80); continue; }
            if(!strcmp(sf,"time")){ ADD(K_BIG,v[33],v,0); v_txt(v,c->s,40); continue; }
            if(nt<10){ tx[nt].v=v; tx[nt++].y=v[33]+v[35]/2; } }
        else { int*G=(int*)v[63],k=kids(G),*t=0,*im=0; for(int j=0;j<k;j++){ int*q=(int*)kid(G,j); if(!q||(q[68]&&!all)) continue; if(v_tv(q)&&!t) t=q; else if(v_iv(q)&&(!im||strstr((char*)q+32,"_select"))) im=q; } if(!t) continue;
            if(!strcmp(sf,"title")){ v_txt(t,m->t,240); continue; } if(is1(sf,"back yes no sure cancel save load update_cancel")){ if(m->nb>=4) continue; struct sb*b=m->n+m->nb; v_txt(t,b->s,40); s->vb[m->nb]=t&&t[78]&&t[78]!=0x458160&&(!v[78]||v[78]==0x458160)?t:v; bx[m->nb]=v[32]; b->st=is1(sf,"yes sure")?1:!strcmp(sf,"back")?3:0; b->id=100+m->nb; m->nb++; continue; }
            if(!strcmp(sf,"range_title")){ ADD(K_TEXT,v[33],v,0); v_txt(t,c->s,80); c->id=1; continue; }
            if(bk){ if(seg<0){ ADD(K_SEG,v[33],v,0); (void)c; seg=m->nc-1; } struct sc*c=m->c+seg; char b[40]; v_txt(t,b,40); int q=sd_parts(c->s)-(*c->s==0); if(q<3) s->vs[q]=v; snprintf(c->s+strlen(c->s),80-strlen(c->s),"%s%s",*c->s?"|":"",b); continue; }
            if(!all){ char b[12]; v_txt(t,b,12); if(!*b) continue; }
            ADD(im&&strcmp(sf,"default")?K_OPT:K_ROW,v[33],v,im); v_txt(t,c->s,80); if(c->k==K_OPT){ c->on=im[100]==1; val=1; ncf=1; } } }
#undef ADD
    /* name of a tick box: the text on the same line */
    for(int i=0;i<m->nc;i++) if(m->c[i].k==K_CHECK){ int*v=s->vc[i],Y=v[33]+(v[35]>4&&v[35]<40?v[35]/2:8),b=-1,bd=18; for(int j=0;j<nt;j++){ int d=tx[j].y-Y; if(d<0) d=-d; if(tx[j].v&&d<bd&&tx[j].v[32]>v[32]){ bd=d; b=j; } } if(b>=0){ v_txt(tx[b].v,m->c[i].s,80); s->vt[i]=tx[b].v; tx[b].v=0; } if(rem) v_txt(rem,m->c[i].r,40); }
    for(int i=0;i<m->nc;i++) if(m->c[i].k==K_SLIDE&&vv) v_txt(vv,m->c[i].r,40);
    for(;;){ int b=-1; for(int j=0;j<nt;j++) if(tx[j].v&&(b<0||tx[j].y<tx[b].y)) b=j; if(b<0) break; char q[300]; v_txt(tx[b].v,q,300); if(*q&&!(all&&strstr(m->b,q))){ int k=strlen(m->b); snprintf(m->b+k,600-k,"%s%s",k?"\n":"",q); } tx[b].v=0; }
    for(int i=1;i<m->nc;i++) for(int j=i;j>0&&od[j].y<od[j-1].y;j--){ struct sc t=m->c[j]; m->c[j]=m->c[j-1]; m->c[j-1]=t; int*a=s->vc[j]; s->vc[j]=s->vc[j-1]; s->vc[j-1]=a; a=s->vi[j]; s->vi[j]=s->vi[j-1]; s->vi[j-1]=a; int y=od[j].y; od[j].y=od[j-1].y; od[j-1].y=y; }
    for(int i=0;i<m->nc;i++) if(m->c[i].k==K_CHECK) val|=bk;
    if(m->nb>1&&!all) for(int i=1;i<m->nb;i++) for(int j=i;j>0&&bx[j]<bx[j-1];j--){ struct sb t=m->n[j]; m->n[j]=m->n[j-1]; m->n[j-1]=t; int*a=s->vb[j]; s->vb[j]=s->vb[j-1]; s->vb[j-1]=a; int x=bx[j]; bx[j]=bx[j-1]; bx[j-1]=x; }
    int cf=0; for(int i=0;i<m->nb;i++){ if(m->n[i].st==3){ m->n[i].st=val?1:0; if(val) snprintf(m->n[i].s,40,"%s",T("确定","OK")); } if(m->n[i].st==1){ cf++; if(strstr(nm,"remove")||!strcmp(nm,"restore")) m->n[i].st=2; } }
    if(!m->nb&&val&&(m->nc!=1||m->c[0].k==K_SLIDE)){ m->nb=2; m->n[0].id=-1; m->n[1].id=-2; m->n[1].st=1; s->vb[0]=s->vb[1]=0; snprintf(m->n[0].s,40,"%s",T("取消","Cancel")); snprintf(m->n[1].s,40,"%s",T("确定","OK")); cf=1; }
    if(cf==1&&m->nb==1&&val){ m->n[1]=m->n[0]; s->vb[1]=s->vb[0]; m->n[0].id=-1; m->n[0].st=0; s->vb[0]=0; snprintf(m->n[0].s,40,"%s",T("取消","Cancel")); m->nb=2; }
    if(bk) for(int i=0;i<m->nc;i++){ struct sc*c=m->c+i; if(c->k==K_COL){ int v=gset(82); c->on=0; for(int k=0;k<4;k++) if(CALL(0x422380,int,int)(k+2)==v) c->on=k; } if(c->k==K_SEG){ int v=(gset(84)-20)/2; c->on=v<0||v>2?0:v; } }
    if(!strcmp(nm,"book_percent")) snprintf(m->t,240,"%s",T("阅读进度","Reading progress"));
    s->far=!strcmp(nm,"settings_max_vol");      /* would turn the volume down while the finger is on the slider */
    s->hold=ncf&&cf;          /* the options are only told to the player when the dialog is confirmed */
    if((m->nb||m->nc)&&!*m->t&&*m->b&&strlen(m->b)<=60&&!strchr(m->b,'\n')){ strcpy(m->t,m->b); *m->b=0; }
    if(!m->nb&&!m->nc){ if(*m->t){ char q[600]; snprintf(q,600,"%s%s%s",m->t,*m->b?"\n":"",m->b); strcpy(m->b,q); *m->t=0; } m->kind=2; } }
static int pb_say(int*v,float r,int end){ ((float*)v)[100]=r*((float*)v)[99]; int f=v[end?132:133]; if(!f) f=v[132]; if(!f) return 0; union{ float f; u32 u; }x={r}; return ((int(*)(void*,u32))f)(v,x.u); }
static void sd_tell(struct sd*s,int*v){ int e[8]={7,(int)msnow(),v[32]+20,v[33]+10}; int f=v[78]; if(f) ((int(*)(void*,void*,void*))f)(s->l,v,e); }
static int*sd_child(int*v,const char*n){ int*L=v?(int*)v[63]:0; int k=kids(L); for(int i=0;i<k;i++){ int*q=(int*)kid(L,i); if(q&&!strcmp((char*)q+32,n)) return q; } return 0; }
static void sd_color(struct sd*s,int k){ char q[40]; snprintf(q,40,"book_setting_tv_%d",k); int*t=sd_child(s->v,q); if(t) sd_tell(s,t); }
static void sd_shut(struct sd*s){ if(s->st&&!s->d[1]) CALL(0x4789a0,int,int*,int,int)(s->d,1,1); }
/* description -> dialog */
static void d_fill(struct dlg*g,const struct sm*m){ static const u8 kk[]={0,D_TEXT,D_CHECK,D_SLIDE,D_OPT,D_ROW,D_PROG,D_SPIN,D_TEXT,D_SEG,D_COL,D_BIG,D_INFO,0}; g->n=0; for(int i=0;i<m->nc&&g->n<COUNT(g->it);i++){ struct ditem*t=g->it+g->n++; const struct sc*c=m->c+i; memset(t,0,sizeof *t); t->k=kk[c->k]; t->id=i; t->on=c->on; t->red=c->red; t->dis=c->dis; t->v=c->v; snprintf(t->s,sizeof t->s,"%s",c->s); if(c->k==K_COL) memcpy(t->r,c->r,40); else snprintf(t->r,sizeof t->r,"%s",c->r); } }
static void d_answer(int id,struct dlg*g){ struct sd*s=&D_; if(!s->st) return; struct sm*m=&s->m;
    if(!id){ if(!s->ok&&m->kind==1){ int sl=0,bk=!strcmp(s->nm,"book_setting"); for(int i=0;i<m->nc;i++) sl|=m->c[i].k==K_SLIDE; for(int i=0;i<m->nc;i++){ struct sc*q=m->c+i; if(q->on==s->on0[i]) continue; if(q->k==K_CHECK&&(sl||bk)) sd_tell(s,s->vc[i]); if(q->k==K_SEG&&s->vs[s->on0[i]]) sd_tell(s,s->vs[s->on0[i]]); if(q->k==K_COL) sd_color(s,s->on0[i]); } for(int i=0;i<m->nc;i++) if(m->c[i].k==K_SLIDE&&(s->ch>>i&1)&&!s->far) pb_say(s->vc[i],s->v0[i],1); } sd_shut(s); return; }
    if(id>=1000){ int i=id-1000,b=m->n[i].id; dlg_close(); if(b==-1){ d_answer(0,g); return; } int*v=s->vb[i],*d=s->d; if(b==-2||m->n[i].st){ s->ok=1; if(s->far) for(int k=0;k<m->nc;k++) if(m->c[k].k==K_SLIDE&&(s->ch>>k&1)) pb_say(s->vc[k],m->c[k].v,1); if(s->hold) for(int k=0;k<m->nc;k++) if(m->c[k].k==K_OPT&&m->c[k].on&&!s->on0[k]){ sd_tell(s,s->vc[k]); if(s->d!=d||!s->st) return; } } if(b==-2||!v) sd_shut(s); else sd_tell(s,v); return; }
    if(id<=100){ dlg_close(); sd_tell(s,s->vc[id-1]); } }
static void d_change(int i,int end,struct dlg*g){ struct sd*s=&D_; if(!s->st||i>=s->m.nc) return; struct sc*c=s->m.c+i; struct ditem*t=g->it+i; switch(c->k){ case K_SLIDE: c->v=t->v; s->ch|=1<<i; if(s->far) snprintf(t->r,40,"%d",(int)(t->v*100)); else pb_say(s->vc[i],t->v,end); break; case K_OPT: for(int k=0;k<s->m.nc;k++) if(s->m.c[k].k==K_OPT) s->m.c[k].on=k==i; if(!s->hold) sd_tell(s,s->vc[i]); break; case K_CHECK: c->on=t->on; sd_tell(s,s->vc[i]); break; case K_SEG: if(t->on<3&&s->vs[t->on]) sd_tell(s,s->vs[t->on]); c->on=t->on; break; case K_COL: sd_color(s,t->on); c->on=t->on; } }
static void d_show(void){ struct sd*s=&D_; struct sm*m=&s->m; struct dlg*g=dlg_new(m->t,m->b); d_fill(g,m); for(int i=0;i<g->n;i++) if(g->it[i].k==D_ROW) g->it[i].id=i+1; for(int i=0;i<m->nb&&i<3;i++) dlg_btn(1000+i,m->n[i].st,m->n[i].s); g->chg=d_change; dlg_show(d_answer); }
/* the last step of opening a dialog: the player has filled in its texts */
/* its window for the search for Bluetooth devices is not shown: the page has a ring for it. Closing the window ends the search */
static int*volatile bs_d; int bt_scanning(void){ return bs_d!=0; } void bt_scan_stop(void){ int*d=bs_d; if(d&&!d[1]) CALL(0x4789a0,int,int*,int,int)(d,1,1); }
static int d_start(int*d){ int*v=(int*)d[16]; const char*n=v?(char*)v+32:""; int r=CALL(0x478240,int,int*)(d); if(strncmp(n,"vg_dialog_",10)) return r; n+=10; if(!strcmp(n,"volume")){ shell_volume(); return r; } if(!strcmp(n,"power_low")) return r;      /* sys.c has a dialog for it */
    if(!strcmp(n,"bt_scan")){ bs_d=d; ui_dirty(); return r; } if(is1(n,"bookmark_menu equalizer_menu settings_language qrcode url_qrcode")) return r; static struct sd q; memset(&q,0,sizeof q); q.d=d; q.v=v; q.l=(int*)d[15]; snprintf(q.nm,80,"%s",n); na_read(&q,&q.m,0); q.st=1; q.t=msnow();
    if(q.m.kind==2){ toast(q.m.b); return r; } D_=q; for(int i=0;i<q.m.nc;i++){ D_.on0[i]=q.m.c[i].on; D_.v0[i]=q.m.c[i].v; } d_wait=1; d[12]=0; return r; }
static void*d_end(void*p,int c,int n,int*d){ if(bs_d==d){ bs_d=0; ui_dirty(); } if(D_.st&&D_.d==d){ D_.st=0; d_wait=2; } return memset(p,c,n); }
static void notes_pass(void){ static u32 t; static int mine; struct sd*s=&D_; if(d_wait==1&&S0(4222)==S0(4020)){ d_wait=0; mine=1; d_show(); return; } if(d_wait==2){ d_wait=0; if(mine){ struct dlg*g=dlg_cur(); if(g&&g->fn==d_answer) dlg_close(); } mine=0; } if(!s->st) return; if(s->d[12]) s->d[12]=0; u32 n=msnow(); if(n-t<120) return; t=n; struct dlg*g=dlg_cur(); if(!g||g->fn!=d_answer||touching) return;
    static struct sm q; na_read(s,&q,0); if(s->hold) for(int k=0;k<q.nc&&k<s->m.nc;k++) if(q.c[k].k==K_OPT) q.c[k].on=s->m.c[k].on; if(q.nc!=s->m.nc||q.nb!=s->m.nb){ s->m=q; d_show(); return; } if(memcmp(&q,&s->m,sizeof q)){ if(s->far&&s->ch) for(int k=0;k<q.nc;k++) if(q.c[k].k==K_SLIDE){ q.c[k].v=s->m.c[k].v; } s->m=q; if(!s->far||!s->ch) d_fill(g,&q); snprintf(g->title,sizeof g->title,"%s",q.t); for(int i=0;i<g->n;i++) if(g->it[i].k==D_ROW) g->it[i].id=i+1; ui_dirty(); } }
static void notes_init(void){ if(*(u32*)0x47815c!=(0x0c000000|0xa3df90>>2)||*(u32*)0x478150!=0x00808021||poke_open(0x504760,16)||poke_open(0x5048a8,20)||poke_open(0x478000,0x1400)) return; poke_jump(0x504760,d_start); poke_close(0x504760,16); poke(0x5048a8,0x02003821); poke_jump(0x5048ac,d_end); poke_close(0x5048a8,20); for(u32 a=0x478a80;a<0x479300;a+=4) if(*(u32*)a==(0x0c000000|0x478240>>2)) poke(a,0x0c000000|0x504760>>2); poke(0x47815c,0x0c000000|0x5048a8>>2); poke_close(0x478000,0x1400); }
