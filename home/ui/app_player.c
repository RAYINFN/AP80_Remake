/* Music: the library, playlists, and the page of the present song. */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "apps.h"
#include "song.h"
#include "ime.h"
static const char*vname(int v){ static const char*const z[7]={"歌曲","歌手","专辑","流派","收藏","最近播放","歌单"},*const e[7]={"Songs","Artists","Albums","Genres","Favourites","Recent","Playlists"}; return v<7?zh?z[v]:e[v]:""; }
static struct list_*lib_new(int v,const char*name){ struct list_*b=calloc(1,sizeof *b); if(b) list_make(b,v,name); return b; } static void lib_del(struct list_*b){ if(b){ list_free(b); free(b); } }
static int songs_(const struct list_*b){ return b->v==V_ALL||b->v==V_FAV||b->v==V_HIS||b->v>=V_SUB; }
/* small covers of the rows: a helper of low priority (wallconv -t) takes them out of the music files, one for each album */
#define NT 40
#define TZ 44
static struct{ u32 k,used; int st; u16*px; struct image im; } tc[NT]; static int tcur=-1,fi=-1,fo=-1,tn_; static u32 tat; static u8 tbuf[8+TZ*TZ*2]; static int budget;
static void t_open(void){ S3(4014,"/tmp/.ci",0010600,0); S3(4014,"/tmp/.co",0010600,0); fi=k_open("/tmp/.ci",2|0x80,0); fo=k_open("/tmp/.co",2|0x80,0); tn_=0; if(fi>=0&&fo>=0) s_cmd("/usr/bin/wallconv -t 44 </tmp/.ci >/tmp/.co 2>/dev/null &"); }
static void t_shut(void){ if(fi>=0) k_close(fi); if(fo>=0) k_close(fo); if(fi>=0||fo>=0){ k_unlink("/tmp/.ci"); k_unlink("/tmp/.co"); } fi=fo=-1; tcur=-1; tn_=0; }
static const struct image*thumb(const char*path,u32 k,int slow){ if(!*path) return 0; int o=0; for(int i=0;i<NT;i++){ if(tc[i].k==k){ tc[i].used=ui_now; return tc[i].st==2?&tc[i].im:0; } if(tc[i].used<tc[o].used) o=i; } if(tcur>=0||!slow) return 0; if(fi<0) t_open(); if(fi<0||fo<0) return 0; char u[1120]; int n=snprintf(u,1120,"%d %.1090s\n",o,path); if(k_write(fi,u,n)!=n) return 0; tc[o].k=k; tc[o].st=1; tc[o].used=ui_now; tcur=o; tn_=0; tat=ui_now; ui_after(30); return 0; }
void player_shut(void){ t_shut(); }
static void thumbs_pass(void){ static int g; if(g!=sd_gen+scan_gen){ g=sd_gen+scan_gen; for(int i=0;i<NT;i++) if(tc[i].st==3) tc[i].k=0,tc[i].used=0,tc[i].st=0; ui_dirty(); } if(tcur<0) return; int r; while(tn_<(int)sizeof tbuf&&(r=k_read(fo,tbuf+tn_,sizeof tbuf-tn_))>0) tn_+=r; if(tn_<(int)sizeof tbuf){ if((int)(ui_now-tat)>6000){ tc[tcur].st=3; t_shut(); } else ui_after(30); return; } int*h=(int*)tbuf,i=tcur; tcur=-1; tn_=0; if(h[0]!=i){ tc[i].st=3; t_shut(); return; } tc[i].st=3; if(h[1]){ if(!tc[i].px) tc[i].px=malloc(TZ*TZ*2); if(tc[i].px){ memcpy(tc[i].px,tbuf+8,TZ*TZ*2); tc[i].im=(struct image){tc[i].px,TZ,TZ,TZ,r_gen(),IM_565}; tc[i].st=2; } } ui_dirty(); }
static void thumbs_free(void){ t_shut(); for(int i=0;i<NT;i++){ free(tc[i].px); memset(tc+i,0,sizeof tc[i]); } }
/* ---- pages ---- */
static const struct pclass lib_page,sub_page,play_page,bt_page; static int lastv; enum{ ID_ROW=0x10000,ID_ARR=0x20000 }; enum{ I_ALL=1,I_SHUF,I_NEW,I_MINI,I_MPLAY,I_MNEXT,I_WORDS,I_QUEUE,I_MODE,I_MORE,I_FAV,I_SEEK,I_PREV,I_PLAY,I_NEXT,I_NAME,I_INFO };
void player_open(void){ nav_open(&lib_page,V_ALL,NAV_PUSH); }
void song_open(void){
 const struct pclass*c=con_bt()||N.bt?&bt_page:&play_page;
 if(!nav_has(c)) nav_open(c,0,NAV_SHEET);
}
void player_mode(int bt){
 struct page*p=nav_has(bt?&play_page:&bt_page);
 if(p==nav_top()&&p) nav_replace(bt?&bt_page:&play_page,0);
 else if(p) nav_drop(p);
}
/* one row of a list; y0: where it begins */
static void bars(int x,int y,u32 c){ for(int k=0;k<3;k++){ int h=N.play?5+(int)(((ui_now/110+k*5)*7%11)):k==1?13:8; r_rrect(x+k*6,y+8-h,4,h,2,ALLC,c); } if(N.play) ui_after(110); }
static void d_row(struct list_*b,int i,int y,int slow){ int song=songs_(b); if(i) r_rect(76,y,256,1,th->line); int id=ID_ROW+i; ui_press(id,15,y+2,330,56,15); hit(id,12,y,336,60,H_LONG); char nb[200]; const char*t,*a=""; struct sref s={-1,"",0,0}; int cnt=0; const char*cp=0; u32 ck=0; if(song){ if(!list_song(b,i,&s)) return; t=sref_t(&s,nb,200); a=sref_a(&s); cp=s.path; const struct librec*r=lib_rec(s.r); ck=r&&*lib_s(r->album)?dhash(lib_s(r->album)):dhash(s.path); } else { t=list_group(b,i,&cnt); if(b->v==V_ALBUM&&*t&&list_first(b,i,&s)){ cp=s.path; ck=dhash(t); } }
    int F=fs()-1,kind=b->v; const struct image*im=cp?thumb(cp,ck,slow):0; if(kind==V_ARTIST){ r_rrect(24,y+8,TZ,TZ,TZ/2,ALLC,th->btn); r_icon(IC_PERSON,34,y+18,24,th->dim); } else if(im) r_image(im,24,y+8,TZ,TZ,10,255,0); else { r_rrect(24,y+8,TZ,TZ,10,ALLC,th->btn); r_icon(kind==V_GENRE?IC_TAG:kind==V_ALBUM?IC_ALBUM:kind==V_M3U?IC_LIST:IC_NOTE,34,y+18,24,th->dim); }
    int on=song&&song_is(s.path,s.a); u32 c=on?th->accent:th->text; if(!*t) t=T("未知","Unknown"); if(!song){ char n[12]=""; if(cnt>0){ snprintf(n,12,"%d",cnt); r_rtext(312,y+35,14,th->dim,n,50); } r_text(80,y+30+F*3/8,F,c,t,cnt>0?190:232); r_icon(IC_CHEV,317,y+20,20,th->faint); return; } int w=on?196:216; if(*a){ r_text(80,y+27,F,c,t,w); r_text(80,y+47,13,th->dim,a,w); } else r_text(80,y+30+F*3/8,F,c,t,w); if(on) bars(284,y+31,th->accent); if(b->v==V_ALL&&b->rx){ r_icon(IC_CHEV,310,y+20,20,th->dim); return; } id=ID_ARR+i; if(hot(id)) r_rrect(302,y+11,38,38,19,ALLC,th->press); r_icon(IC_MORE,309,y+18,24,th->dim); hit(id,298,y,50,60,0); }
#define RH 60
static int mini(void); static void d_list(struct page*p,struct list_*b,int songs){ if(b->gen!=lib_gen) list_make(b,b->v,0); int n=b->n,hd=songs&&n?58:b->v==V_M3U?58:4,foot=12; struct scroll*s=&p->s; scroll_begin(s,TOP,N.has&&!N.bt?362:NAV_Y); int slow=s->v<900&&s->v>-900; int at=(int)s->y; if(at<0) at=0; int base=hd?0:0; (void)base;
    if(at<hd+4){ if(songs&&n){ char t[60]; ui_button(I_ALL,12,4,162,44,"",0); snprintf(t,60,T("播放 · %d 首","Play · %d"),n); int w=tw(t,16)+26,x=93-w/2; r_icon(IC_PLAY,x,14,22,th->accent); r_text(x+26,32,16,th->text,t,130); ui_button(I_SHUF,186,4,162,44,"",0); w=tw(T("随机播放","Shuffle"),16)+26; x=267-w/2; r_icon(IC_SHUFFLE,x,14,22,th->accent); r_text(x+26,32,16,th->text,T("随机播放","Shuffle"),120); } else if(b->v==V_M3U){ ui_button(I_NEW,12,4,336,44,"",0); int w=tw(T("新建歌单","New playlist"),16)+26,x=180-w/2; r_icon(IC_PLUS,x,14,22,th->accent); r_text(x+26,32,16,th->text,T("新建歌单","New playlist"),200); } }
    if(n){ int f=MAX((at-hd)/RH,0),y=hd+f*RH; r_push(0,y,255); int end=(n-f)*RH,top=f?-40:0; int h=MIN(end,560)-top+(end>560?40:0); r_rrect(12,top,336,h,18,ALLC,th->card); for(int i=f;i<n&&(i-f)*RH<at-y+390;i++){ int Y=(i-f)*RH; d_row(b,i,Y,slow); } r_pop(); }
    scroll_end(s,hd+n*RH+foot); if(!n) ui_empty(b->v==V_M3U?T("还没有歌单","No playlists yet"):scan_run()?T("正在扫描…","Searching…"):T("无歌曲","No songs")); thumbs_pass(); }
/* the bar with the present song at the lower edge */
static struct spring ms; static int mini(void){ int on=N.has&&!N.bt; ms.to=on; spring(&ms,15); if(ms.v<.01f) return 0; int y=364+(int)(64*(1-ms.v)); if(hot(I_MINI)) r_rrect(10,y,340,60,22,ALLC,th->press); const struct image*im=song_thumb(); if(im) r_image(im,17,y+7,46,46,15,255,0); else { r_rrect(17,y+7,46,46,15,ALLC,th->btn2); r_icon(IC_NOTE,28,y+18,24,th->dim); } r_text(74,y+(*N.a_?27:36),16,th->text,N.t,164); if(*N.a_) r_text(74,y+46,13,th->dim,N.a_,164); hit(I_MINI,10,y-4,236,74,0); static const s16 xs[2]={268,316}; for(int i=0;i<2;i++){ int id=I_MPLAY+i; if(hot(id)) r_rrect(xs[i]-22,y+8,44,44,22,ALLC,th->press); r_icon(i?IC_NEXT:N.play?IC_PAUSE:IC_PLAY,xs[i]-14,y+16,28,th->text); hit(id,xs[i]-24,y-4,48,74,0); }
    if(N.dur>0){ int w=(int)(296*(float)N.pos/N.dur); r_clip(32,y+56,296,2,0); r_rect(32,y+56,w,2,A(th->accent,0xc0)); r_pop(); } return 1; }
static struct list_*L_(struct page*p){ return p->d; }
static void lib_open(struct page*p){ p->d=lib_new(p->a,0); N.watch++; if(!p->d) p->a=0; } static void sub_open(struct page*p){ N.watch++; } static void lib_close(struct page*p){ lib_del(p->d); if(--N.watch<=0) N.watch=0; if(p->c==&lib_page){ thumbs_free(); } }
static void go_sub(int v,const char*name){ struct page*p=nav_open(&sub_page,v,NAV_PUSH); if(p) p->d=lib_new(v,name); }
/* ---- menu of a song ---- */
static struct sref R; static char rpath[1100]; static struct{ struct list_*b; int i; } M; static char who[2][200];
static void keep_ref(const struct sref*s){ R=*s; snprintf(rpath,1100,"%s",s->path); R.path=rpath; } static const char*r_name(void){ static char b[200]; return sref_t(&R,b,200); }
static void reload(void){ struct page*p; if((p=nav_find(&sub_page))&&p->d) list_make(p->d,((struct list_*)p->d)->v,0); if((p=nav_find(&lib_page))&&p->d) list_make(p->d,((struct list_*)p->d)->v,0); ui_dirty(); }
static void info_cb(int id,struct dlg*d){ dlg_close(); }
static void rate_s(char*o,int r){ if(r>=1000000) snprintf(o,40,"%d.%d MHz",r/1000000,r/100000%10); else if(r%1000) snprintf(o,40,"%d.%d kHz",r/1000,r%1000/100); else snprintf(o,40,"%d kHz",r/1000); }
static void cut_(char*o,const char*s){ char b[200]; snprintf(b,200,"%s",s); if(strlen(b)>46){ int n=43; while(n&&((u8)b[n]&0xc0)==0x80) n--; strcpy(b+n,"…"); } snprintf(o,48,"%s",b); }
static void song_info(void){ char b[40]; dlg_new(r_name(),0); struct ditem*i; const struct librec*r=lib_rec(R.r); if(r){ const char*const v[3]={lib_s(r->artist),lib_s(r->album),lib_s(r->genre)}; static const char*const z[3]={"歌手","专辑","流派"},*const e[3]={"Artist","Album","Genre"}; for(int k=0;k<3;k++) if(*v[k]){ i=dlg_add(D_INFO,0,T(z[k],e[k])); cut_(i->r,v[k]); } if(r->year){ i=dlg_add(D_INFO,0,T("年份","Year")); snprintf(i->r,40,"%d",r->year); } }
    struct kst s; if(!k_stat(R.path,&s)&&s.size>0){ i=dlg_add(D_INFO,0,T("大小","Size")); fsize(i->r,s.size); } { const char*d=strrchr(pbase(R.path),'.'); if(d&&strlen(d)<8){ snprintf(b,16,"%s",d+1); for(char*q=b;*q;q++) if(*q>='a'&&*q<='z') *q-=32; i=dlg_add(D_INFO,0,T("格式","Format")); strcpy(i->r,b); } }
    if(r&&r->rate){ i=dlg_add(D_INFO,0,T("采样率","Sample rate")); rate_s(b,r->rate); snprintf(i->r,40,r->bits>1?"%s / %d bit":"%s",b,r->bits); } if(r&&r->br){ i=dlg_add(D_INFO,0,T("比特率","Bit rate")); snprintf(i->r,40,"%d kbps",r->br/1000); } dlg_btn(1,1,T("确定","OK")); dlg_show(info_cb); }
static char ren[200]; static int newk;      /* why a name is asked for: 0 new list, 1 new list for the song in R, 2 rename */
static void name_cb(int id,struct dlg*d){ if(id!=1){ dlg_close(); return; } char b[130],p[300]; if(!dlg_text(b,120)){ toast(T("请输入名称","Enter a name")); return; } if(strpbrk(b,"\\/:*?\"<>|")||*b=='.'){ toast(T("名称不能包含 \\ / : * ? \" < > |","\\ / : * ? \" < > | are not allowed")); return; } int r=newk==2?ul_ren(ren,b):ul_new(b); if(r==2){ toast(T("已有同名歌单","The name is already used")); return; } if(r<0){ toast(T("保存失败","Could not be saved")); return; }
    dlg_close(); if(newk==1){ ul_path(p,b); toast(ul_add(p,&R,0,0)<0?T("添加失败","Could not be added"):T("已添加","Added")); } reload(); }
static void ask_name(int k,const char*t){ newk=k; dlg_new(k==2?T("重命名歌单","Rename playlist"):T("新建歌单","New playlist"),0); dlg_edit(T("请输入名称","Enter a name"),t,-1,60); dlg_btn(2,0,T("取消","Cancel")); dlg_btn(1,1,T("确定","OK")); dlg_show(name_cb); }
static struct list_ PL; static void add_cb(int id,struct dlg*d){ if(id==1){ ask_name(1,""); return; } dlg_close(); if(id<10) return; char p[300]; ul_path(p,list_group(&PL,id-10,0)); int r=ul_add(p,&R,0,0); toast(r==2?T("歌单中已有这首歌","Already in this playlist"):r?T("添加失败","Could not be added"):T("已添加到歌单","Added to the playlist")); reload(); }
static void ask_list(void){ dlg_new(T("添加到歌单","Add to playlist"),0); dlg_add(D_ROW,1,T("＋ 新建歌单","+ New playlist")); list_make(&PL,V_M3U,0); for(int i=0;i<PL.n&&i<21;i++) dlg_add(D_ROW,10+i,list_group(&PL,i,0)); dlg_show(add_cb); }
static void del_cb(int id,struct dlg*d){ dlg_close(); if(id!=1) return; if(strncmp(R.path,SD "/",strlen(SD)+1)){ toast(T("无法删除","Cannot be deleted")); return; } if(song_is(R.path,R.a)&&N.play) song_cmd(1); if(k_unlink(R.path)<0){ toast(T("删除失败","Could not be deleted")); return; } ul_del(UL_FAV,&R); ul_del(UL_HIS,&R); if(M.b&&M.b->v==V_SUB+V_M3U){ char p[300]; ul_path(p,M.b->name); ul_del(p,&R); } toast(T("已删除","Deleted")); scan_go(1); reload(); }
static void menu_cb(int id,struct dlg*d){ if(id==2){ ask_list(); return; } if(id==5){ song_info(); return; } if(id==7){ dlg_new(T("删除这首歌？","Delete this song?"),r_name()); dlg_btn(2,0,T("取消","Cancel")); dlg_btn(1,2,T("删除","Delete")); dlg_show(del_cb); return; } dlg_close();
    switch(id){ case 1:{ int f=is_fav(&R); fav_set(&R,!f); toast(f?T("已取消收藏","Removed from favourites"):T("已收藏","Added to favourites")); reload(); break; } case 3: case 4:{ struct page*p=nav_has(&play_page); if(p) nav_drop(p);  go_sub(V_SUB+(id==3?V_ALBUM:V_ARTIST),who[id-3]); break; } case 6: if(M.b){ char p[300]; if(M.b->v==V_HIS) strcpy(p,UL_HIS); else ul_path(p,M.b->name); ul_del(p,&R); reload(); } break;
    case 10: settings_play(); break; } }
static void song_menu(struct list_*b){ char s[260]; M.b=b; dlg_new(r_name(),0); if(b) dlg_add(D_ROW,1,is_fav(&R)?T("取消收藏","Remove from favourites"):T("收藏","Add to favourites")); dlg_add(D_ROW,2,T("添加到歌单…","Add to playlist…")); const struct librec*r=lib_rec(R.r); snprintf(who[0],200,"%s",r?lib_s(r->album):""); snprintf(who[1],200,"%s",r?lib_s(r->artist):""); int v=b?b->v:-1; if(*who[0]&&v!=V_SUB+V_ALBUM){ snprintf(s,260,T("专辑：%s","Album: %s"),who[0]); u8cut(s,97); dlg_add(D_ROW,3,s); } if(*who[1]&&v!=V_SUB+V_ARTIST){ snprintf(s,260,T("歌手：%s","Artist: %s"),who[1]); u8cut(s,97); dlg_add(D_ROW,4,s); } dlg_add(D_ROW,5,T("歌曲信息","Song information")); if(v==V_HIS) dlg_add(D_ROW,6,T("从最近播放移除","Remove from recent")); if(v==V_SUB+V_M3U) dlg_add(D_ROW,6,T("从歌单移除","Remove from playlist")); if(!b) dlg_add(D_ROW,10,T("播放设置","Playback settings")); else if(!R.a&&!R.b) dlg_add(D_ROW,7,T("删除文件","Delete file"))->red=1; dlg_show(menu_cb); }
static void m3_cb(int id,struct dlg*d){ if(id==2){ ask_name(2,ren); return; } if(id==3){ dlg_new(T("删除这个歌单？","Delete this playlist?"),ren); dlg_btn(2,0,T("取消","Cancel")); dlg_btn(9,2,T("删除","Delete")); dlg_show(m3_cb); return; } dlg_close(); if(id==1) go_sub(V_SUB+V_M3U,ren); if(id==9){ ul_drop(ren); reload(); } }
static int row_ev(struct page*p,struct list_*b,struct ev*e){ int id=e->id; if(id>=ID_ROW){ int i=(id&0xffff),arr=id>=ID_ARR,song=songs_(b); struct sref s; if(i>=b->n||(song&&!list_song(b,i,&s))) return 1;
        if(e->t==EV_LONG||arr){ if(e->t!=EV_LONG&&e->t!=EV_TAP) return 1; if(song){ keep_ref(&s); M.i=i; song_menu(b); } else if(b->v==V_M3U){ snprintf(ren,200,"%s",list_group(b,i,0)); dlg_new(ren,0); dlg_add(D_ROW,1,T("打开","Open")); dlg_add(D_ROW,2,T("重命名…","Rename…")); dlg_add(D_ROW,3,T("删除…","Delete…"))->red=1; dlg_show(m3_cb); } return 1; }
        if(e->t!=EV_TAP) return 1; if(!song){ go_sub(V_SUB+b->v,list_group(b,i,0)); return 1; } if(song_is(s.path,s.a)){ song_open(); return 1; } if(play_list(b,i)) toast(T("无法播放","Cannot be played")); return 1; }
    if(e->t!=EV_TAP) return 1; switch(id){ case I_ALL: if(gset(26)==2) play_mode(0); play_list(b,0); break; case I_SHUF: play_mode(2); play_list(b,(int)(usnow()/7%b->n)); toast(T("随机播放","Shuffle")); break; case I_NEW: ask_name(0,""); break; case I_MINI: song_open(); break; case I_MPLAY: song_cmd(0); break; case I_MNEXT: song_cmd(1); break; default: return 0; } return 1; }
/* ---- library ---- */
static struct page*lp; static void set_v(struct page*p,int v){ if(!p) return; lib_del(p->d); p->a=lastv=v; p->d=lib_new(v,0); p->s.y=p->s.v=0; ui_dirty(); }
static void bar_cb(int id,struct dlg*d){ dlg_close(); struct page*p=nav_find(&lib_page); if(id>=1&&id<=7) set_v(p,id-1); switch(id){ case 10: if(scan_run()) toast(T("正在扫描","Already searching")); else { scan_go(1); toast(T("在后台扫描音乐","Searching for music in the background")); } break; case 11: settings_play(); break; } }
static int mini_event(void*u,struct ev*e){
 if(e->t==EV_TAP){
   if(e->id==I_MINI) song_open();
   else if(e->id==I_MPLAY) song_cmd(0);
   else if(e->id==I_MNEXT) song_cmd(1);
 }
 return 1;
}
void player_mini(void){
 hit_owner(mini_event,0);
 mini();
}
static void lib_draw(struct page*p){ r_rect(0,0,360,480,th->bg); struct list_*b=p->d; if(!b) return; d_list(p,b,b->v==V_ALL||b->v==V_FAV||b->v==V_HIS); r_rect(0,0,360,TOP,th->bg); if(p->s.y>0) r_rect(0,TOP-1,360,1,th->line); const char*s[3]={p->a<4?vname(p->a):T("分类","Library"),p->a>=4?vname(p->a):T("列表","Lists"),T("更多","More")}; head_bar(HD_HOME,3,s,p->a<4?0:1,1); mini(); }
static int lib_ev(struct page*p,struct ev*e){ int id=e->id; if(id==ID_HEAD&&e->t==EV_TAP){ nav_back(); return 1; } if(id>ID_HEAD&&id<=ID_HEAD+3){ if(e->t!=EV_TAP) return 1; int k=id-ID_HEAD-1; struct dlg*d=dlg_new("",0); d->menu=1; d->my=100; d->mx=12+k*112-(k==2?54:0); if(k<2) for(int i=k?4:0;i<(k?7:4);i++) dlg_add(D_ROW,i+1,vname(i))->on=p->a==i; else { dlg_add(D_ROW,10,T("扫描音乐","Search for music")); dlg_add(D_ROW,11,T("播放设置","Playback settings")); } dlg_show(bar_cb); return 1; } return p->d?row_ev(p,p->d,e):1; }
static const struct pclass lib_page={"music",PF_ROOT,lib_open,lib_close,lib_draw,lib_ev,0};
static void sub_draw(struct page*p){ r_rect(0,0,360,480,th->bg); struct list_*b=p->d; if(!b) return; d_list(p,b,1); r_rect(0,0,360,TOP,th->bg); if(p->s.y>0) r_rect(0,TOP-1,360,1,th->line); head(HD_BACK,*b->name?b->name:T("未知","Unknown"),vname(b->v-V_SUB)); mini(); }
static int sub_ev(struct page*p,struct ev*e){ if(e->id==ID_HEAD){ if(e->t==EV_TAP) nav_back(); return 1; } return p->d?row_ev(p,p->d,e):1; }
static const struct pclass sub_page={"songs",0,sub_open,lib_close,sub_draw,sub_ev,0};
/* Library landing page and incremental search share the same song model. */
enum { FIND=100, CANCEL, CLEAR, LIB_ITEM=200 };
static void search_box(int edit){
 int w=edit?272:336;
 r_rect(12,33,w,46,th->faint);
 r_rect(13,34,w-2,44,th->bg);
 r_icon(IC_SEARCH,22,45,22,WHITE);
 hit(FIND,12,33,w,46,0);
 if(!edit){
   r_text(54,62,16,th->dim,T("搜索歌曲、歌手或专辑","Search songs, artists, albums"),286);
   return;
 }
 ime_field(44,34,192,44);
 r_icon(IC_CLOSE,248,46,20,WHITE);
 hit(CLEAR,236,33,48,46,0);
 r_ctext(286,74,62,17,WHITE,T("取消","Cancel"));
 hit(CANCEL,286,33,74,46,0);
}
struct search {
 struct list_ results;
 char query[260];
 int next;
};
static void search_open(struct page*p){
 p->d=calloc(1,sizeof(struct search));
 if(!p->d) return;
 ime_text(T("搜索","Search"),"",-1,128);
 ime_search(1);
}
static void search_close(struct page*p){
 struct search*s=p->d;
 if(s){ list_free(&s->results); free(s); ime_search(0); }
}
static int contains(const char*s,const char*q){
 size_t n=strlen(q);
 for(;*s;s++) if(!strncasecmp(s,q,n)) return 1;
 return 0;
}
static void search_draw(struct page*p){
 struct search*s=p->d;
 r_rect(0,0,360,480,th->bg);
 if(!s){ ui_empty(T("内存不足","Out of memory")); return; }
 struct list_*b=&s->results;
 const char*q=ime_query();
 if(b->gen!=lib_gen||strcmp(q,s->query)){
   list_free(b);
   b->gen=lib_gen; b->v=V_ALL; b->g0=-1;
   snprintf(s->query,sizeof s->query,"%s",q);
   s->next=0; p->s=(struct scroll){0};
   if(*q&&lib_n()) b->rx=malloc(sizeof(int)*lib_n());
 }
 if(*q&&b->rx){
   struct list_ all={.v=V_ALL,.n=lib_n(),.gen=lib_gen,.g0=-1};
   int end=MIN(s->next+128,all.n);
   for(;s->next<end;s->next++){
     struct sref song;
     if(!list_song(&all,s->next,&song)) continue;
     const struct librec*r=lib_rec(song.r);
     if(contains(lib_s(r->title),q)||contains(lib_s(r->artist),q)||
        contains(lib_s(r->album),q)||contains(pbase(song.path),q))
       b->rx[b->n++]=song.r;
   }
   if(s->next<all.n) ui_dirty();
 }
 search_box(1);
 scroll_begin(&p->s,84,NAV_Y-ime_height());
 for(int i=MAX(0,(int)p->s.y/RH);i<b->n&&i*RH<p->s.y+350;i++)
   d_row(b,i,i*RH,1);
 if(*q&&!b->n) r_ctext(0,360,42,16,th->dim,
   lib_n()&&!b->rx?T("内存不足","Out of memory"):
   s->next<lib_n()?T("正在搜索","Searching"):T("无结果","No results"));
 scroll_end(&p->s,b->n*RH);
 thumbs_pass();
 ime_draw(1);
}
static int search_ev(struct page*p,struct ev*e){
 if(e->t!=EV_TAP) return 1;
 struct search*s=p->d;
 if(!s||e->id==ID_HEAD||e->id==CANCEL){ nav_back(); return 1; }
 if(e->id==CLEAR) ime_text(T("搜索","Search"),"",-1,128);
 if(e->id==FIND||e->id==CLEAR){
   ime_show(1);
   if(e->id==FIND) ime_tap(e->x-24);
 }else if(e->id>=ID_ROW&&s->results.gen==lib_gen){
   int i=e->id&0xffff;
   if(play_list(&s->results,i)) toast(T("无法播放","Cannot play"));
   else { nav_back(); song_open(); }
 }
 return 1;
}
static const struct pclass search_page={"search",0,search_open,search_close,search_draw,search_ev,0};
static const struct {
 int icon,view;
 const char*z,*en;
} entries[]={
 {IC_NOTE,V_ALL,"全部歌曲","All songs"},{IC_ALBUM,V_ALBUM,"专辑","Albums"},
 {IC_PERSON,V_ARTIST,"艺术家","Artists"},{IC_HEART,V_FAV,"我的收藏","Favourites"},
 {IC_LIST,V_M3U,"播放列表","Playlists"},{IC_FOLDER,-1,"文件管理","Files"},
 {IC_RADIO,-2,"收音机","FM radio"}
};
static void library_draw(struct page*p){
 r_rect(0,0,360,480,th->bg);
 search_box(0);
 for(int i=0;i<COUNT(entries);i++){
   int y=82+i*40,id=LIB_ITEM+i;
   ui_press(id,10,y,340,40,0);
   r_icon(entries[i].icon,21,y+8,24,WHITE);
   r_text(64,y+20+fs()*3/8,fs(),WHITE,T(entries[i].z,entries[i].en),240);
   r_icon(IC_CHEV,320,y+10,20,WHITE);
   hit(id,0,y,360,40,0);
 }
 mini();
}
static int library_ev(struct page*p,struct ev*e){
 if(e->t!=EV_TAP) return 1;
 int i=e->id-LIB_ITEM;
 if(i>=0&&i<COUNT(entries)){
   int v=entries[i].view;
   if(v==-1) files_open();
   else if(v==-2) radio_open();
   else nav_open(&lib_page,v,NAV_PUSH);
 }else switch(e->id){
 case FIND: nav_open(&search_page,0,NAV_PUSH); break;
 case I_MINI: song_open(); break;
 case I_MPLAY: song_cmd(0); break;
 case I_MNEXT: song_cmd(1); break;
 }
 return 1;
}
const struct pclass home_page={"library",PF_ROOT,sub_open,lib_close,library_draw,library_ev,0};

/* ---- the present song ---- */
static struct{ int mode,seek; float sv; struct spring x,big; u32 touch; float tx; u32 trest; int tver; struct scroll*s; } P; static struct scroll qs;
#define RT 32
#define RB 262
#define W_(a) A(0xffffff,a)
static void q_open(void){ struct list_*q=queue(); float m=q->n*50-(RB-RT)+16,y=N.idx*50-90; qs.y=y>m?m:y; if(qs.y<0) qs.y=0; qs.v=0; qs.max=MAX((int)m,0); }
static void mss(char*o,int ms,int neg){ int s=ms/1000; if(s>=3600) snprintf(o,20,"%s%d:%02d:%02d",neg?"-":"",s/3600,s/60%60,s%60); else snprintf(o,20,"%s%d:%02d",neg?"-":"",s/60,s%60); }
static void cover_(float x,float a){
 int X=(360-CV)/2;
 r_push(0,0,(int)(255*a));
 const struct image*im=song_pic();
 if(im) r_image(im,X,42,CV,CV,0,255,0);
 else r_icon(IC_NOTE,132,94,96,th->dim);
 r_pop();
}
static void words_(void){ words_load(); if(!L.n){ r_ctext(30,300,(RT+RB)/2+6,18,W_(150),T("暂无歌词","No lyrics")); return; } int c=words_now(); if(c!=L.cur){ L.cur=c; } if(c>=0&&N.play&&c+1<L.n){ int d=L.l[c+1].t-N.pos-250; ui_after(CLAMP(d,30,1000)); } struct scroll*s=&L.s; if(!s->on&&s->v==0&&c>=0&&(int)(ui_now-P.touch)>3000) scroll_to(s,L.l[c].y-64); if(s->on||s->v!=0) P.touch=ui_now;
    scroll_begin(s,RT,RB); char b[300]; for(int i=0;i<L.n;i++){ struct ln*l=L.l+i; int y=22+l->y; if(!scroll_sees(y,l->h)) continue; int on=c>=0&&l->t==L.l[c].t; u32 k=on||!L.timed?WHITE:W_(120); const char*q=l->s; int Y=y+22; for(int j=0;j<4&&*q;j++){ const char*r=wrap1(b,300,q,306,20); if(on) r_btext(27,Y,20,k,b,330); else r_text(27,Y,20,k,b,330); if(r==q) break; q=r; Y+=27; } if(L.timed) hit(0x3000+i,12,y,336,l->h,H_QUIET); } scroll_end(s,L.h+60); }
static void queue_(void){ struct list_*Q=queue(); int n=Q->n; if(!n||!N.has){ r_ctext(30,300,(RT+RB)/2+6,18,W_(150),T("列表为空","Empty")); return; } scroll_begin(&qs,RT,RB); int f=MAX((int)(qs.y-8)/50,0); r_push(0,8+f*50,255); for(int i=f;i<n&&i<f+7;i++){ int y=(i-f)*50,on=i==N.idx,id=ID_ROW+i; if(on) r_rrect(16,y+1,328,48,14,ALLC,W_(38)); else if(hot(id)) r_rrect(16,y+1,328,48,14,ALLC,W_(22)); hit(id,12,y,336,50,0); struct sref s; if(!list_song(Q,i,&s)) continue; char b[200]; const char*t=sref_t(&s,b,200),*a=sref_a(&s); int Y=*a?22:31; if(on) r_btext(28,y+Y,17,WHITE,t,266); else r_text(28,y+Y,17,WHITE,t,296); if(*a) r_text(28,y+41,13,W_(150),a,266); if(on) bars(312,y+31,WHITE); } r_pop(); scroll_end(&qs,n*50+16); }
/* a name that is too long runs to the left and comes in again from the right; its ends fade into the ground */
static void title_(int x1){ const char*t=N.has?N.t:T("无媒体","No media"); int z=22,w=btw(t,z),R_=x1-26; if(P.tver!=N.tver){ P.tver=N.tver; P.tx=0; P.trest=ui_now+1500; } if(w<=R_){ r_btext(26,286,z,WHITE,t,R_+4); return; } int wait=(int)(P.trest-ui_now); if(wait>0) ui_after(wait); else { P.tx+=ui_dt*34; if(P.tx>=w+54){ P.tx=0; P.trest=ui_now+2200; } ui_after(28); } int o=(int)P.tx; r_clip(18,262,x1-14,32,0); r_push(-o,0,255); r_btext(26,286,z,WHITE,t,4000); r_btext(26+w+54,286,z,WHITE,t,4000); r_pop(); r_pop(); for(int k=0;k<6;k++){ if(o) ground(18+k*2,262,2,32,255-k*42); ground(x1+2-k*2,262,2,32,255-k*42); } }
static void rbtn(int id,int ic,int x,int y,int r,int z,u32 c){ if(hot(id)) r_rrect(x-r,y-r,2*r,2*r,r,ALLC,W_(46)); r_icon(ic,x-z/2,y-z/2,z,c); hit(id,x-r-8,y-r-6,2*r+16,2*r+12,0); }
static void now_draw(struct page*p){ int bt=p->c==&bt_page; ground(0,0,360,480,255);  if(L.ok==0&&P.mode==1) words_load(); P.x.to=P.mode!=0&&!bt; spring(&P.x,16); float q=CLAMP(P.x.v,0,1); if(q<.995f) cover_(0,1-q); static int shown; if(P.mode) shown=P.mode; if(q>.005f&&!bt){ r_push(0,(int)(24*(1-q)),(int)(255*q)); if(shown==1) words_(); else queue_(); r_pop(); for(int k=0;k<8;k++){ ground(0,RT+k*3,346,3,(int)((250-k*32)*q)); ground(0,RB-3-k*3,346,3,(int)((250-k*32)*q)); } }
    int x1=bt?334:296; title_(x1); if(hot(I_NAME)) r_rrect(20,292,MIN(tw(N.a_,16)+12,276),26,8,ALLC,W_(30)); r_text(26,311,16,W_(168),N.a_,x1-28); if(!bt){ if(*N.a_||*N.al) hit(I_NAME,18,266,270,46,0); rbtn(I_FAV,N.fav?IC_HEARTF:IC_HEART,322,288,21,28,N.fav?th->accent:WHITE); }
    float v=P.seek?P.sv:N.dur>0?N.pos/(float)N.dur:0; v=CLAMP(v,0,1); int h=P.seek?8:3; r_rrect(26,330-h/2,308,h,h/2,ALLC,W_(70)); int k=(int)(v*308+.5f); if(k>0){ r_clip(26,330-h/2,k,h,0); r_rrect(26,330-h/2,308,h,h/2,ALLC,th->accent); r_pop(); } if(!bt) hit(I_SEEK,14,316,332,28,H_DRAG); char b[60]; int ps=P.seek?(int)(P.sv*N.dur):N.pos; if(!bt||N.dur>0){ mss(b,ps,0); r_text(26,353,13,W_(160),b,80); mss(b,N.dur-ps,1); r_rtext(334,353,13,W_(160),b,80); }
    if(!bt&&*N.fmt){ char r[40]; rate_s(r,N.rate); char*sp=strchr(r,' '); if(sp) *sp=0; snprintf(b,60,"%s %s/%d",N.fmt,r,N.bits); int w=tw(b,12)+18; r_ctext(180-w/2,w,354,12,th->accent,b); hit(I_INFO,104,340,152,26,0); }
    rbtn(I_PREV,IC_PREV,84,392,26,38,WHITE); rbtn(I_PLAY,N.play?IC_PAUSE:IC_PLAY,180,392,31,50,WHITE); rbtn(I_NEXT,IC_NEXT,276,392,26,38,WHITE);
    if(bt){ r_icon(IC_BT,16,46,24,th->accent); return; }
    static const u8 mi[4]={IC_ORDER,IC_ONE,IC_SHUFFLE,IC_REPEAT};
    if(!P.mode){
      rbtn(I_WORDS,IC_WORDS,36,68,21,22,th->dim);
      rbtn(I_QUEUE,IC_LIST,324,68,21,22,th->dim);
      rbtn(I_MODE,mi[gset(26)&3],36,224,21,22,th->dim);
      rbtn(I_MORE,IC_MORE,324,224,21,22,th->dim);
    }else rbtn(P.mode==1?I_WORDS:I_QUEUE,IC_CLOSE,327,53,18,20,th->accent);
}
static void now_menu(void){ struct sref s=song_ref(); keep_ref(&s); song_menu(0); }
static int now_ev(struct page*p,struct ev*e){ int id=e->id,bt=p->c==&bt_page; if(id==I_SEEK){ if(e->t==EV_DRAG){ P.seek=1; P.sv=CLAMP((e->x-26)/308.f,0,1); } else if(e->t==EV_UP){ P.seek=0; song_seek((int)(P.sv*N.dur)); } return 1; } if(e->t!=EV_TAP) return 1;
    if(id>=ID_ROW){ play_go(id-ID_ROW); return 1; } if(id>=0x3000&&id<0x3000+L.n){ song_seek(L.l[id-0x3000].t+10); P.touch=ui_now-9000; return 1; }
    if(!N.has&&!N.bt&&(id==I_FAV||id==I_NAME||id==I_INFO||id==I_MORE)) return 1;
    switch(id){ case I_PREV: song_cmd(-1); break; case I_PLAY: song_cmd(0); break; case I_NEXT: song_cmd(1); break; case I_FAV: song_fav(); toast(N.fav?T("已收藏","Added to favourites"):T("已取消收藏","Removed from favourites")); break; case I_WORDS: P.mode=P.mode==1?0:1; P.touch=ui_now-9000; break; case I_QUEUE: P.mode=P.mode==2?0:2; if(P.mode==2) q_open(); break; case I_NAME: case I_MORE: now_menu(); break; case I_INFO:{ struct sref s=song_ref(); keep_ref(&s); song_info(); break; }
    case I_MODE:{ static const u8 nx[4]={3,2,0,1}; static const char*const z[4]={"顺序播放","单曲循环","随机播放","列表循环"},*const x[4]={"In order","Repeat one","Shuffle","Repeat all"}; int m=nx[gset(26)&3]; play_mode(m); toast(zh?z[m]:x[m]); break; } } return 1; }
static void now_open(struct page*p){ N.watch++; P.seek=0; P.big=(struct spring){N.play?1:.88f,N.play,0}; P.x.v=P.x.to=P.mode!=0&&p->c==&play_page; P.x.vel=0; P.tver=-1; P.touch=0; if(P.mode==2) q_open(); } static void now_close(struct page*p){ if(--N.watch<0) N.watch=0; }
static const struct pclass play_page={"song",PF_ROOT|PF_PIC|PF_SHEET,now_open,now_close,now_draw,now_ev,0},bt_page={"btsong",PF_ROOT|PF_PIC|PF_SHEET,now_open,now_close,now_draw,now_ev,0};
