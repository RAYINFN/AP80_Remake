/* Settings: one page for each group, described row by row while it is drawn. */
#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "apps.h"
#include "song.h"
enum{ S_ROOT,S_CONN,S_BT,S_SOUND,S_DISP,S_WALL,S_KEYS,S_BATT,S_TIME,S_CLOCK,S_LANG,S_STOR,S_SYS,S_ABOUT,S_PLAY };
static const struct pclass set_page; static struct page*go(int s){ return nav_open(&set_page,s,NAV_PUSH); }
void settings_open(void){ nav_open(&set_page,S_ROOT,NAV_ZOOM); } void settings_play(void){ go(S_PLAY); } void settings_bt(void){ go(S_BT); }
const char*const lang_z[2]={"简体中文","English"};

/* ---- choices: a list in a dialog, the answer goes into a setting ---- */
struct opt{ int id; const char*z,*e; int n; struct{ int v; const char*z,*e; } o[9]; };
static const struct opt op_font={71,"字体大小","Text size",3,{{0,"小","Small"},{1,"中","Medium"},{2,"大","Large"}}},
 op_mode={26,"播放模式","Play mode",4,{{0,"顺序播放","In order"},{3,"列表循环","Repeat all"},{1,"单曲循环","Repeat one"},{2,"随机播放","Shuffle"}}},

 op_break={30,"断点续播","Resume",3,{{0,"关闭","Off"},{1,"曲目","Track"},{2,"位置","Position"}}},
 op_rg={48,"播放增益","ReplayGain",3,{{0,"关闭","Off"},{1,"按曲目","By track"},{2,"按专辑","By album"}}},
 op_filt={33,"数字滤波器","Digital filter",8,{{0,"线性陡降","Linear, fast"},{1,"线性缓降","Linear, slow"},{2,"最小相位陡降","Minimum, fast"},{3,"最小相位缓降","Minimum, slow"},{4,"切趾陡降","Apodizing, fast"},{5,"切趾缓降","Apodizing, slow"},{6,"合适最小相位陡降","Corrected minimum"},{7,"矩形","Brick wall"}}};
static const struct opt*OP;
static const char*lk_name(int v){ return v==3?T("壁纸","Wallpaper"):v==1?T("专辑封面","Album cover"):v==2?T("SD 卡图片","Card pictures"):T("不显示","Off"); }
static void lk_cb(int id,struct dlg*d){ dlg_close(); if(!id) return; lockbg_set(id-1); if(id==3) toast(T("图片放在 SD 卡的 screensavers 文件夹","Pictures go into the folder screensavers of the card")); }
static void lk_ask(void){ static const u8 o[4]={3,1,2,0}; dlg_new(T("锁屏背景","Lock screen"),0); for(int i=0;i<4;i++) dlg_add(D_ROW,o[i]+1,lk_name(o[i]))->on=lockbg()==o[i]; dlg_show(lk_cb); }
static const char*op_val(const struct opt*o){ int v=gset(o->id); for(int i=0;i<o->n;i++) if(o->o[i].v==v) return T(o->o[i].z,o->o[i].e); return ""; }
static void op_cb(int id,struct dlg*d){ dlg_close(); if(!id||!OP) return; int v=OP->o[id-1].v; if(OP==&op_mode) play_mode(v); else sset(OP->id,v); if(OP==&op_font) ui_look(); }
static void choose(const struct opt*o){ OP=o; dlg_new(T(o->z,o->e),o==&op_filt&&bt_out()?T("仅作用于本机模拟输出，蓝牙耳机使用自身的滤波器。","Applies to the AP80 analog output only. Bluetooth headphones use their own DAC."):0); int v=gset(o->id); for(int i=0;i<o->n;i++) dlg_add(D_ROW,i+1,T(o->o[i].z,o->o[i].e))->on=o->o[i].v==v; dlg_show(op_cb); }
static void al_cb(int id,struct dlg*d){ dlg_close(); if(id) al_set(id-1); } static void ao_cb(int id,struct dlg*d){ dlg_close(); if(id) ao_set(id-1); }
static void pick_al(int off){ dlg_new(off?T("自动关机","Power off by itself"):T("自动锁屏","Lock by itself"),0); int n=off?6:7,c=off?ao_get():al_get(); for(int i=0;i<n;i++) dlg_add(D_ROW,i+1,off?ao_name(i):al_name(i))->on=i==c; dlg_show(off?ao_cb:al_cb); }
/* a slider in a dialog */
static int sl_id,sl_lo,sl_hi; static void sl_txt(struct ditem*t){ int v=sl_lo+(int)(t->v*(sl_hi-sl_lo)+.5f); if(sl_id==20&&v) snprintf(t->r,40,"%c%d",v<0?'L':'R',v<0?-v:v); else snprintf(t->r,40,"%d",v); }
static void sl_chg(int i,int end,struct dlg*d){ sl_txt(d->it+i); if(sl_id==20) sset(20,sl_lo+(int)(d->it[i].v*(sl_hi-sl_lo)+.5f)); }
static int sl_old; static void sl_cb(int id,struct dlg*d){ int v=sl_lo+(int)(d->it[0].v*(sl_hi-sl_lo)+.5f); if(id==1){ dlg_close(); sset(sl_id,v); if(sl_id==16&&vol_get()>v) vol_set(v); } else { if(id) dlg_close(); if(sl_id==20) sset(20,sl_old); } }
static void slide(int id,const char*t,const char*b,int lo,int hi){ sl_id=id; sl_lo=lo; sl_hi=hi; sl_old=gset(id); struct dlg*d=dlg_new(t,b); struct ditem*i=dlg_add(D_SLIDE,0,""); i->v=(CLAMP(sl_old,lo,hi)-lo)/(float)(hi-lo); sl_txt(i); d->chg=sl_chg; dlg_btn(2,0,T("取消","Cancel")); dlg_btn(1,1,T("确定","OK")); dlg_show(sl_cb); }
/* ---- update, reset ---- */
static void up_cb(int id,struct dlg*d){ dlg_close(); if(id==1) upd_go(); if(id==2){ upd_skip(); toast(T("请再点一次“系统升级”","Tap the update row again")); } } static void ok_cb(int id,struct dlg*d){ dlg_close(); }
static void update(void){ char v[24],a[32],b[32],s[300]; struct batt B; batt(&B); if(B.pc>=0&&B.pc<30&&B.st!=1&&!con_usb()){ dlg_new(T("电量过低","Battery low"),T("请充电到 30% 以上，或接上充电器再升级。","Charge to 30 % or connect a charger first.")); dlg_btn(9,1,T("知道了","OK")); dlg_show(ok_cb); return; }
    if(!upd_room(a,b)){ snprintf(s,300,T("更新前要把内部存储备份到 SD 卡，需要 %s，SD 卡只剩 %s。","A copy of the internal storage needs %s on the SD card, only %s are free."),a,b); dlg_new(T("SD 卡空间不够","SD card is full"),s); dlg_btn(2,0,T("不备份文件","Skip files")); dlg_btn(9,1,T("知道了","OK")); dlg_show(up_cb); return; }
    int k=upd_look(v,24); if(!k){ dlg_new(T("没有找到更新包","No update found"),sd_there()?T("请把 update.upt 放到 SD 卡根目录。","Put update.upt in the top folder of the SD card."):T("请插入存有 update.upt 的 SD 卡。","Insert an SD card with update.upt.")); dlg_btn(9,1,T("知道了","OK")); dlg_show(ok_cb); return; }
    dlg_new(T("系统升级","System update"),T("内部存储中的文件会保留。更新时请勿断电。","Files in the internal storage are kept. Do not switch off meanwhile.")); struct ditem*t=dlg_add(D_INFO,0,T("当前版本","Installed")); strcpy(t->r,VERSION); t=dlg_add(D_INFO,0,T("更新到","Update to")); strcpy(t->r,k==2?v:T("未注明","not named")); dlg_btn(9,0,T("取消","Cancel")); dlg_btn(1,1,T("升级","Update")); dlg_show(up_cb); }
static void rs_cb(int id,struct dlg*d){ dlg_close(); if(id==1||id==3) s_reset(id==3); }
static void reset_ask(void){ dlg_new(T("恢复出厂设置？","Factory reset?"),T("设置、歌单、收藏、蓝牙配对和内部存储中的文件都会被清除。SD 卡不受影响。","Settings, playlists, favourites, Bluetooth pairings and the files in the internal storage will be erased. The SD card is not touched.")); dlg_btn(2,0,T("取消","Cancel")); dlg_btn(3,2,T("清除并重启","Erase, restart")); dlg_show(rs_cb); }
/* ---- wheels for the clock ---- */
static struct{ float p[5],v[5]; int hold,on,set; float p0; u32 t; } W; static const struct{ s16 x,w; } wg[5]={{24,116},{144,88},{240,96},{52,136},{196,112}};
static int days(int y,int m){ static const u8 d[12]={31,28,31,30,31,30,31,31,30,31,30,31}; return m==1&&y%4==0?29:d[m]; } static int md(int a,int n){ a%=n; return a<0?a+n:a; } static int rnd(float f){ int i=(int)f; if(i>f) i--; return f-i>=.5f?i+1:i; }
static int wn(int k){ return k==0?18:k==1?12:k==3?24:k==4?60:days(2020+CLAMP(rnd(W.p[0]),0,17),md(rnd(W.p[1]),12)); }
static void w_now(int*v){ time_t t=time(0); struct tm m; localtime_r(&t,&m); v[0]=CLAMP(m.tm_year-120,0,17); v[1]=m.tm_mon; v[2]=m.tm_mday-1; v[3]=m.tm_hour; v[4]=m.tm_min; }
static void w_txt(int k,int i,char*b){ static const char*const mn[12]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"}; if(k==0) sprintf(b,zh?"%d年":"%d",2020+i); else if(k==1){ if(zh) sprintf(b,"%d月",i+1); else strcpy(b,mn[i]); } else if(k==2) sprintf(b,zh?"%d日":"%d",i+1); else if(k==4) sprintf(b,zh?"%02d分":"%02d",i); else if(gset(41)) sprintf(b,zh?"%02d时":"%02d",i); else sprintf(b,zh?"%s %d":"%2$d %1$s",i<12?T("上午","AM"):T("下午","PM"),i%12?i%12:12); }
static void w_step(void){ int mv=0; for(int k=0;k<5;k++){ if(W.hold==k+1) continue; if(W.v[k]!=0){ W.p[k]+=W.v[k]*ui_dt; W.v[k]*=1-MIN(ui_dt*4.5f,.6f); if(k==0) W.p[0]=CLAMP(W.p[0],0,17); if(W.v[k]<1.2f&&W.v[k]>-1.2f) W.v[k]=0; mv=1; } else { int to=rnd(W.p[k]); if(k==0) to=CLAMP(to,0,17); if(k==2){ int n=wn(2); if(md(to,31)>=n&&W.p[2]>=n) to=n-1; } float d=to-W.p[k]; if(d<.01f&&d>-.01f) W.p[k]=to; else { W.p[k]+=d*MIN(ui_dt*14,.7f); mv=1; } } } if(mv){ ui_dirty(); return; } if(W.hold) return;
    if(W.set){ W.set=0; int v[5]; v[0]=2020+rnd(W.p[0]); v[1]=md(rnd(W.p[1]),12); v[2]=MIN(md(rnd(W.p[2]),wn(2)),wn(2)-1); v[3]=md(rnd(W.p[3]),24); v[4]=md(rnd(W.p[4]),60); clock_put(v); W.on=0; ui_dirty(); } else { int v[5]; w_now(v); for(int k=0;k<5;k++) W.p[k]=v[k]; ui_after(1000); } }
static void w_card(int k0,int k1,const char*l,const char*r){ int y=row_box(0,156,0); if(y<0) return; r_text(28,y+28,fs(),th->text,l,150); r_rtext(332,y+28,16,th->dim,r,170); r_rrect(24,y+78,312,38,13,ALLC,th->btn); for(int k=k0;k<=k1;k++){ int x=wg[k].x,w=wg[k].w,n=wn(k),c=rnd(W.p[k]); r_clip(x,y+38,w,116,0); for(int i=c-2;i<=c+2;i++){ if(k==0&&(i<0||i>=n)) continue; float f=i-W.p[k],u=f<0?-f:f; if(u>1.9f) continue; char b[32]; w_txt(k,md(i,n),b); int z=u<.4f?21:u<1?19:17,Y=y+97+(int)(f*38)+z*3/8; u32 col=A(th->text,255-(int)(u*105)); if(u<.4f) r_cbtext(x,w,Y,z,col,b); else r_ctext(x,w,Y,z,col,b); } r_pop(); hit(200+k,x,y+38,w,116,H_DRAG); } if(k0==3) r_ctext(184,16,y+104,21,th->text,":"); }
static int w_ev(struct ev*e){ int k=e->id-200; if(e->t==EV_DOWN){ W.hold=k+1; W.p0=W.p[k]; W.v[k]=0; W.on=1; } else if(e->t==EV_DRAG){ W.p[k]=W.p0-e->dy/38.f; if(k==0) W.p[0]=CLAMP(W.p[0],-.4f,17.4f); } else if(e->t==EV_UP){ W.hold=0; if(e->dy*e->dy<16) W.p[k]=W.p[k]; else W.v[k]=CLAMP(-e->vy/38,-40,40); W.set=1; } return 1; }
/* ---- Bluetooth ---- */
#define BTCF "/data/ap80_btcodec"      /* "codec quality": which one headphones get if they have it; -1: the best */
static const struct{ signed char c,q; const char*z,*e; } cdn[]={{-1,-1,"自动","Automatic"},{4,0,"LDAC 音质优先（990 kbps）","LDAC, best sound (990 kbps)"},{4,1,"LDAC 标准（660 kbps）","LDAC, standard (660 kbps)"},{4,2,"LDAC 连接优先（330 kbps）","LDAC, best connection (330 kbps)"},{3,-1,"aptX HD","aptX HD"},{2,-1,"aptX","aptX"},{1,-1,"AAC","AAC"},{0,-1,"SBC","SBC"}};
static int cd_=-1; static int cd_get(void){ if(cd_<0){ char b[24]; int c,q; cd_=0; memset(b,0,24); if(slurp(BTCF,b,20)>0&&sscanf(b,"%d %d",&c,&q)==2) for(int i=0;i<COUNT(cdn);i++) if(cdn[i].c==c&&cdn[i].q==q) cd_=i; } return cd_; }
static const char*cd_name(int i){ return T(cdn[i].z,cdn[i].e); }
static void cd_cb(int id,struct dlg*d){ dlg_close(); if(id<1||id>COUNT(cdn)) return; char b[40]; cd_=id-1; int f=k_open(BTCF,1|0x100|0x200,0644),n=sprintf(b,"%d %d\n",cdn[cd_].c,cdn[cd_].q); if(f>=0){ k_write(f,b,n); k_close(f); } sprintf(b,"codec %d %d",cdn[cd_].c,cdn[cd_].q); bt_cmd(b); }
static char dv_ba[18]; static void dv_cb(int id,struct dlg*d){ static const char*const c[4]={"","connect","disconnect","unpair"}; char b[40]; dlg_close(); if(id<1||id>3) return; snprintf(b,40,"%s %s",c[id],dv_ba); bt_cmd(b); }
static void dv_tap(int i){ if(i<0||i>=BT.n) return; struct btd*d=BT.d+i; if(d->busy==2) return; strcpy(dv_ba,d->ba); if(!(d->fl&1)&&!(d->fl&2)){ if(!d->busy) dv_cb(1,0); return; } int use=(d->fl&2)&&BT.st>=2,up=d->fl&6; dlg_new(d->name,up&&!use&&!d->busy?T("链路已建立，音频未连接。","Linked, but without sound."):0); if(!use&&!d->busy) dlg_add(D_ROW,1,up?T("连接音频","Connect the sound"):T("连接","Connect")); if(up||d->busy) dlg_add(D_ROW,2,d->busy?T("取消连接","Stop connecting"):T("断开连接","Disconnect")); dlg_add(D_ROW,3,T("取消配对","Forget this device")); dlg_show(dv_cb); }
/* the name that others see: the player's own one with the end of the address, or the one in this file. bt_name.sh tells the Bluetooth service, bt_enable calls it too */
#define BTF "/data/ap80_btname"
static void bt_name(char*o,int own){ if(own){ memset(o,0,140); if(slurp(BTF,o,130)>0){ o[strcspn(o,"\n")]=0; if(*o) return; } } char a[264],m[24]; memset(a,0,264); memset(m,0,24); slurp("/usr/resource/bt_name",a,100); int k=strlen(a); while(k&&(u8)a[k-1]<=32) a[--k]=0; { static int once; struct kst z; if(!once&&k_stat("/tmp/bt_addr",&z)<0) s_cmd("/usr/bin/sa_config bt_addr >/tmp/bt_addr 2>/dev/null"); once=1; char q[40]; m[0]=m[12]=0; if(slurp("/tmp/bt_addr",q,40)>=17&&q[2]==':'){ q[17]=0; for(char*c=q;*c;c++) if(*c>='a'&&*c<='f') *c-=32; snprintf(m,24,"%s",q); } } if(m[12]) snprintf(o,280,"%s (%c%c%c%c)",a,m[12],m[13],m[15],m[16]); else strcpy(o,a); }
static void btn_ask(const char*t); static void btn_set(const char*t){ int ok=1; if(!t) k_unlink(BTF); else { int f=k_open(BTF ".tmp",1|0x100|0x200,0644),n=strlen(t); ok=f>=0&&k_write(f,t,n)==n; if(f>=0) k_close(f); if(ok) ok=k_rename(BTF ".tmp",BTF)>=0; } if(!ok){ toast(T("保存失败","Could not be saved")); return; } { char b[300],o[280]; bt_name(o,1); snprintf(b,300,"name %s",o); bt_cmd(b); } toast(T("已保存","Saved")); }
static void btn_cb(int id,struct dlg*d){ char t[140],o[280]; int n=id==1?dlg_text(t,130):0; if(id==1&&!n){ toast(T("请输入名称","Enter a name")); return; } dlg_close(); if(id==3) btn_set(0); if(id!=1) return; char*q=t; for(char*p=t;*p;p++) if((u8)*p<32||*p==127) *p=' '; while(*q==' '||*q=='-') q++; if(!*q){ toast(T("名称无效","This name cannot be used")); return; } bt_name(o,0); btn_set(strcmp(o,q)?q:0); }
static void btn_ask(const char*t){ dlg_new(T("设备名称","Device name"),0); dlg_edit(T("请输入名称","Enter a name"),t,-1,60); dlg_btn(3,0,T("恢复默认","Default")); dlg_btn(2,0,T("取消","Cancel")); dlg_btn(1,1,T("确定","OK")); dlg_show(btn_cb); }
static void draw_devs(int pair){ int c=0; for(int i=0;i<BT.n;i++){ struct btd*d=BT.d+i; if((d->fl&1)!=pair) continue; int k=d->cls>>8&31; const char*st=d->busy==2?T("正在断开","Disconnecting"):d->busy==1?T("正在连接","Connecting"):(d->fl&2)&&BT.st>=2?T("已连接","Connected"):d->fl&6?T("音频未连接","No sound"):0; row(1000+i,k==4?IC_HEAD:k==2?IC_PHONE:IC_BT,0,d->name,0,st,R_CHEV); c++; } if(!c) row(0,-1,0,T("无","None"),0,0,R_OFF); }
static void draw_bt(void){ static int look; int on=bt_get(); row(500,IC_BT,0xff2f7df0,T("蓝牙","Bluetooth"),0,on&&!BT.up&&bt_starting()?T("正在打开","Starting"):0,R_SW|(on?R_ON:0)); if(on){ char s[280]; bt_name(s,1); row(504,-1,0,T("设备名称","Device name"),0,s,R_CHEV); row(503,-1,0,T("耳机编码","Codec for headphones"),0,cd_get()?cd_name(cd_):T("自动","Automatic"),R_CHEV); } list_card_end(); if(!on||!BT.up){ look=0; return; }
    if(BT.st>=2){ char v[60]; list_gap(0); strcpy(v,"-"); con_line(1,v); row(0,-1,0,BT.role==2?T("正在发送","Sending"):T("正在接收","Receiving"),0,*v?v:"-",0); list_card_end(); }
    list_head(T("已配对","Paired")); draw_devs(1); if(BT.scan) look=1; if(look){ list_head(T("可用设备","Available devices")); draw_devs(0); } list_gap(0); { int b=BT.scan; row(502,IC_SCAN,0,b?T("正在搜索","Searching"):T("搜索设备","Search for devices"),0,0,b?0:R_CHEV); if(b) ui_spin(320,ls.y-27,8,th->dim); } }
/* ---- storage ---- */
static void draw_stor(int w){ struct stor s; stor(w,&s); int y=row_box(0,150,0); if(y<0) return; char a[32],b[32],c[80]; int F=fs(); r_text(28,y+32,F,th->text,w?T("内部存储","Internal storage"):T("SD 卡","SD card"),180); int ok=s.in&&s.ok==1; if(!s.in) strcpy(c,T("未插入","Not inserted")); else if(!ok) strcpy(c,"…"); else { fsize(a,s.free); snprintf(c,80,T("可用 %s","%s free"),a); } r_rtext(332,y+32,15,th->dim,c,170); u64 us=ok?s.total-s.free:0; if(ok&&s.total){ u64 q=0; for(int i=0;i<4;i++) q+=s.k[i]; if(q>us) s.k[3]=s.k[3]>q-us?s.k[3]-(q-us):0; else if(s.st==2) s.k[3]+=us-q; }
    static const u32 col[4]={0xff3e91ff,0xffa974ff,0xffff5c93,0xffffb340}; r_rrect(28,y+47,304,14,7,ALLC,th->btn2); if(ok&&s.total){ r_clip(28,y+47,304,14,7); int w0=(int)(us*304/s.total); r_rect(28,y+47,w0,14,th->faint); int x=28; for(int i=0;i<4;i++){ int k=(int)(s.k[i]*304/s.total); if(s.k[i]&&k<2) k=2; if(!s.st) k=0; r_rect(x,y+47,k,14,col[i]); x+=k; if(k) r_rect(x-1,y+47,1,14,th->card); } r_pop(); fsize(a,us); fsize(b,s.total); snprintf(c,80,T("已用 %s / 共 %s","%s of %s used"),a,b); } else strcpy(c,"-"); r_text(28,y+85,15,th->text,c,300);
    static const char*const z[4]={"音乐","图片","电子书","其他"},*const e[4]={"Music","Images","Books","Other"}; for(int i=0;i<4;i++){ int x=28+i*77; r_rrect(x,y+102,9,9,5,ALLC,col[i]); r_text(x+14,y+112,13,th->text,zh?z[i]:e[i],62); if(ok&&s.st) fsize(a,s.k[i]); else strcpy(a,"-"); r_text(x+14,y+131,12,th->dim,a,62); } }
static void draw_batt(void){ struct batt B; batt(&B); int y=row_box(0,160,0); if(y>=0){ int x=34,Y=y+48; u32 c=B.pc<0?th->faint:B.st==1?0xff3ddc84:B.pc<=10?0xfff0524f:B.pc<=20?0xfff6a81f:0xff34c86f; r_rrect(x,Y,124,64,18,ALLC,th->dim); r_rrect(x+4,Y+4,116,56,14,ALLC,th->card); r_rrect(x+127,Y+21,6,22,3,TR|BR,th->dim); int w=B.pc<0?0:MAX(108*B.pc/100,6); r_clip(x+8,Y+8,w,48,0); r_grad(x+8,Y+8,108,48,10,ALLC,c,c); r_rrect(x+8,Y+8,108,24,10,TL|TR,0x24ffffff); r_pop(); if(B.st==1) r_icon(IC_BOLT,x+44,Y+14,36,WHITE); char b[8]; snprintf(b,8,B.pc<0?"--":"%d%%",B.pc); int z=58; while(btw(b,z)>156) z-=2; r_cbtext(176,164,y+80+z*36/100,z,th->text,b); } list_gap(0); char v[5][64]; const char*l[5]; int n=batt_rows(v,l); for(int i=0;i<n;i++) row(0,-1,0,l[i],0,v[i],0); list_gap(0); row(600,IC_POWER,0,T("自动关机","Power off by itself"),0,ao_name(ao_get()),R_CHEV); row(369,IC_MOON,0,T("休眠","Standby"),0,0,R_SW|(gset(69)?R_ON:0)); list_gap(0); row(640,IC_CHIP,0,T("性能模式","Performance mode"),0,perf_busy()?0:perf_get()?"1200 MHz":"1008 MHz",(perf_busy()?0:R_SW)|(perf_get()?R_ON:0)); if(perf_busy()) ui_spin(320,ls.y-27,8,th->dim); }
static void pf_cb(int id,struct dlg*d){ dlg_close(); if(id==1) perf_set(1); }
/* two fields in the very colours of the two looks */
/* ---- pages ---- */
static const struct{ int id,ic; u32 c; const char*z,*e; int gap; } root[]={{S_CONN,IC_USB,0xff2f7df0,"连接","Connections",1},{S_SOUND,IC_SOUND,0xffff5c7a,"声音","Sound",0},{S_DISP,IC_SUN,0xfff6a01f,"显示","Display",0},{S_WALL,IC_PIC,0xff34b98a,"壁纸与屏保","Wallpaper",1},{S_KEYS,IC_KEYS,0xff7d8794,"按键","Keys",0},{S_BATT,IC_BATT,0xff34c86f,"电池","Battery",1},{S_TIME,IC_CLOCK,0xff5b8def,"时间与语言","Time and language",0},{S_STOR,IC_DISK,0xff9a6bff,"存储","Storage",0},{S_SYS,IC_UPD,0xff20a4b8,"系统升级与重置","Update and reset",0},{S_ABOUT,IC_INFO,0xff7d8794,"关于","About",0}};
static const char*title(int s){ switch(s){ case S_SYS: return T("系统设置","System"); case S_BT: return T("蓝牙","Bluetooth"); case S_CLOCK: return T("日期与时间","Date and time"); case S_LANG: return T("语言","Language"); case S_PLAY: return T("播放设置","Playback"); case S_ROOT: return T("系统设置","Settings"); } for(int i=0;i<COUNT(root);i++) if(root[i].id==s) return T(root[i].z,root[i].e); return ""; }
#define SW_(id,ic,z,e) row(300+(id),ic,0,T(z,e),0,0,R_SW|(gset(id)?R_ON:0))
static void draw(struct page*p){ r_rect(0,0,360,480,th->bg); if(p->a==S_ROOT){
    static const int sections[]={S_BT,S_SOUND,S_PLAY,S_DISP,S_BATT,S_SYS,S_ABOUT};
    static const int icons[]={IC_BT,IC_SOUND,IC_PLAY,IC_SUN,IC_POWER,IC_GEAR,IC_INFO};
    static const char*z[]={"蓝牙","音频设置","播放设置","显示与亮度","电源管理","系统设置","关于本机"};
    static const char*en[]={"Bluetooth","Audio","Playback","Display","Power","System","About"};
    for(int i=0;i<COUNT(sections);i++){
      int y=38+i*53,id=sections[i];
      ui_press(id,10,y,340,53,0);
      r_icon(icons[i],20,y+14,25,WHITE);
      r_text(62,y+27+fs()*3/8,fs(),WHITE,T(z[i],en[i]),212);
      if(i) r_icon(IC_CHEV,318,y+16,21,WHITE);
      else r_rtext(340,y+33,16,bt_get()?th->accent:th->dim,bt_get()?T("开启","On"):T("关闭","Off"),70);
      hit(id,0,y,360,53,0);
    }
    return;
  }
  list_begin(p,NAV_Y); char b[64]; static const char*const um[4][2]={{"USB DAC","USB DAC"},{"U 盘","Mass storage"},{"",""},{"串口调试","Serial console"}};
    switch(p->a){
    case S_CONN: row(S_BT,IC_BT,0,T("蓝牙","Bluetooth"),0,con_bt()||bt_out()?T("已连接","Connected"):bt_get()?T("开启","On"):T("关闭","Off"),R_CHEV); row(601,IC_USB,0,T("USB 模式","USB mode"),0,T(um[usb_mode()][0],um[usb_mode()][1]),R_CHEV); break;
    case S_BT: draw_bt(); break;
    case S_SOUND: snprintf(b,64,"%d",vol_get()); row_slider(620,IC_VOL,vol_get()/(float)vol_max(),b); snprintf(b,64,"%d",gset(16)); row(602,-1,0,T("最大音量限制","Volume limit"),0,b,R_CHEV); list_gap(0); row(630,-1,0,T("均衡器","Equaliser"),0,gset(57)?T("开","On"):T("关","Off"),R_CHEV); list_gap(0); row(321,-1,0,T("增益","Gain"),0,gset(21)?T("高","High"):T("低","Low"),R_SW|(gset(21)?R_ON:0)); { int v=gset(20); if(v) snprintf(b,64,"%c%d",v<0?'L':'R',v<0?-v:v); else strcpy(b,"0"); } row(603,-1,0,T("声道平衡","Balance"),0,b,R_CHEV); row(604,-1,0,T("数字滤波器","Digital filter"),0,bt_out()?T("仅本机","Local only"):op_val(&op_filt),R_CHEV); row(621,-1,0,T("线路输出","Line out"),0,0,R_SW|(lineout()?R_ON:0)); break;
    case S_DISP: snprintf(b,64,"%d%%",gset(13)); row_slider(622,IC_SUN,gset(13)/100.f,b); list_gap(0); row(S_WALL,IC_PIC,0,title(S_WALL),0,0,R_CHEV); row(605,IC_LOCK,0,T("自动锁屏","Lock by itself"),0,al_name(al_get()),R_CHEV); row(606,IC_FONT,0,T("字体大小","Text size"),0,op_val(&op_font),R_CHEV); break;
    case S_WALL: row(607,IC_PIC,0,T("壁纸","Wallpaper"),0,0,R_CHEV); row(611+1,IC_LOCK,0,T("锁屏背景","Lock screen"),0,lk_name(lockbg()),R_CHEV); break;
    case S_KEYS: SW_(91,-1,"锁定音量旋钮","Lock the volume knob"); SW_(6,-1,"息屏时按键可用","Keys work with the screen off"); SW_(39,-1,"线控","Headphone remote"); break;
    case S_BATT: draw_batt(); break;
    case S_TIME: row(S_LANG,IC_LANG,0,T("语言","Language"),0,lang_z[gset(5)!=0],R_CHEV); row(S_CLOCK,IC_CLOCK,0,T("日期与时间","Date and time"),0,0,R_CHEV); break;
    case S_CLOCK:{ w_step(); SW_(41,-1,"24 小时制","24-hour clock"); list_gap(0); int y=2020+CLAMP(rnd(W.p[0]),0,17),m=md(rnd(W.p[1]),12),d=md(rnd(W.p[2]),wn(2))+1; static const u8 s[12]={0,3,2,5,0,3,5,1,4,6,2,4}; int yy=y-(m<2),wd=(yy+yy/4-yy/100+yy/400+s[m]+d)%7; static const char*const wz[7]={"星期日","星期一","星期二","星期三","星期四","星期五","星期六"},*const we[7]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"}; w_card(3,4,T("时间","Time"),""); list_gap(0); w_card(0,2,T("日期","Date"),zh?wz[wd]:we[wd]); break; }
    case S_LANG: for(int i=0,c=gset(5);i<2;i++) row(100+i,-1,0,lang_z[i],0,0,R_CHECK|(i==c?R_ON:0)); break;
    case S_STOR: stor_look(); ui_after(400); draw_stor(0); list_gap(0); draw_stor(1); break;
    case S_SYS:
      row(601,IC_USB,0,T("USB 模式","USB mode"),0,T(um[usb_mode()][0],um[usb_mode()][1]),R_CHEV);
      row(S_KEYS,IC_KEYS,0,title(S_KEYS),0,0,R_CHEV);
      row(S_TIME,IC_CLOCK,0,title(S_TIME),0,0,R_CHEV);
      row(S_STOR,IC_DISK,0,title(S_STOR),0,0,R_CHEV); row(608,IC_UPD,0,T("系统升级","System update"),0,0,R_CHEV); row(609,IC_RESTART,0,T("恢复出厂设置","Factory reset"),0,0,R_CHEV|R_RED); break;
    case S_ABOUT:{ char l[40],v[120]; for(int i=0;about_row(i,l,v);i++) row(0,-1,0,l,0,v,0); break; }
    case S_PLAY: row(632,-1,0,T("播放模式","Play mode"),0,op_val(&op_mode),R_CHEV); row(633,-1,0,T("断点续播","Resume"),0,op_val(&op_break),R_CHEV); SW_(50,-1,"淡入淡出","Fade in and out"); SW_(34,-1,"跨文件夹播放","Play through folders"); SW_(59,-1,"跨专辑播放","Play through albums"); list_gap(0); row(635,-1,0,T("播放增益","ReplayGain"),0,op_val(&op_rg),R_CHEV); break; }
    list_end(p); r_rect(0,0,360,TOP,th->bg); if(p->s.y>0) r_rect(0,TOP-1,360,1,th->line); head(p->a==S_ROOT?HD_HOME:HD_BACK,title(p->a),0); }
static int event(struct page*p,struct ev*e){ int id=e->id; if(id>=200&&id<205) return w_ev(e); if((e->t==EV_DRAG||e->t==EV_UP)&&(id==620||id==622)){ float v=slide_v(e,66,220); if(id==620) vol_set((int)(v*vol_max()+.5f)); else sset(13,MAX((int)(v*100+.5f),1)); return 1; } if(e->t!=EV_TAP) return 1;
    if(id==ID_HEAD){ nav_back(); return 1; } if(id>=1000){ dv_tap(id-1000); return 1; }
    if(id>0&&id<=S_PLAY&&id<100){ if(id==S_CLOCK){ int v[5]; memset(&W,0,sizeof W); w_now(v); for(int k=0;k<5;k++) W.p[k]=v[k]; } if(id==S_STOR) stor_ask(); go(id); return 1; }
    if(id>=100&&id<112){ sset(5,id-100); return 1; } if(id>=300&&id<400){ int k=id-300; sset(k,!gset(k)); return 1; }
    switch(id){ case 500: bt_set(!bt_get()); break; case 503: dlg_new(T("耳机编码","Codec for headphones"),T("手机连接到本机时由手机选择编码。","A phone that plays to this device chooses by itself.")); for(int i=0;i<COUNT(cdn);i++) dlg_add(D_ROW,i+1,cd_name(i))->on=cd_get()==i; dlg_show(cd_cb); break;
    case 504:{ char t[280]; bt_name(t,1); btn_ask(t); break; }
    case 502: bt_cmd(BT.scan?"scan 0":"scan 1"); break;
    case 600: pick_al(1); break; case 601: shell_usb(); break; case 602: slide(16,T("最大音量限制","Volume limit"),0,10,100); break; case 603: slide(20,T("声道平衡","Balance"),0,-10,10); break; case 604: choose(&op_filt); break; case 605: pick_al(0); break; case 606: choose(&op_font); break; case 607: files_pick(); break; case 612: lk_ask(); break; case 608: update(); break; case 609: reset_ask(); break;
    case 621: lineout_set(!lineout()); break;
    case 630: eq_open(); break; case 640: if(perf_busy()) break; if(perf_get()) perf_set(0); else { dlg_new(T("打开性能模式？","Performance mode?"),T("CPU 以 1200 MHz 运行，超出额定频率。耗电和发热会增加，可能出现死机。","The CPU runs at 1200 MHz, above its rating. It uses more power, gets warmer and may freeze.")); dlg_btn(2,0,T("取消","Cancel")); dlg_btn(1,1,T("打开","Switch on")); dlg_show(pf_cb); } break; case 632: choose(&op_mode); break; case 633: choose(&op_break); break; case 635: choose(&op_rg); break; } return 1; }
static void closed(struct page*p){ if(p->a==S_BT&&BT.scan) bt_cmd("scan 0"); }
static void tick(struct page*p){ if(p->a==S_BT) ui_after(400); }
static const struct pclass set_page={"settings",0,0,closed,draw,event,tick};
