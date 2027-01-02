/* Keyboard and text field of the dialogs: QWERTY, Chinese by pinyin or plain letters, digits and signs. */
#include "ui.h"
#include "sys.h"
#include "ime.h"
#include "ime_words.c"
#define KH 232
#define KY0 42
#define KRH 47
static int on_; static struct spring ks;
/* ---- field ---- */
static struct{ char s[260],hint[80]; int n,cur,max,off; u32 t; } ED;
static struct{ int cn,sh,page,exp,off,top,nt; short tops[64]; u32 t0,rep; int off0,bs; } KB={.cn=-1};
static int searching;
const char*ime_query(void){ return ED.s; }
void ime_reset(void){
    on_=0;
    ks=(struct spring){0};
    pd_close();
    IM.np=0;
    IM.py[0]=0;
    IM.rk[0]=IM.rw[0]=0;
}
void ime_search(int on){
    searching=on;
    if(on) ime_show(1);
    else ime_reset();
}
static void flush(int raw);
void ime_text(const char*h,const char*t,int c,int max){ memset(&ED,0,sizeof ED); snprintf(ED.hint,80,"%s",h); ED.max=MIN(max,255); snprintf(ED.s,ED.max+1,"%s",t); ED.n=strlen(ED.s); ED.cur=c<0||c>ED.n?ED.n:c; ED.t=msnow(); IM.np=0; IM.py[0]=0; IM.nc=0; }
int ime_get(char*o,int z){ flush(1); const char*s=ED.s; while(*s==' ') s++; snprintf(o,z,"%s",s); int n=strlen(o); while(n&&o[n-1]==' ') o[--n]=0; return n; }
static int ins(const char*t){ int k=strlen(t); if(ED.n+k>ED.max){ toast(T("已达到长度上限","No more room")); return 0; } memmove(ED.s+ED.cur+k,ED.s+ED.cur,ED.n-ED.cur+1); memcpy(ED.s+ED.cur,t,k); ED.cur+=k; ED.n+=k; ED.t=msnow(); return 1; }
static void del(void){ if(!ED.cur) return; int k=ED.cur-1; while(k>0&&((u8)ED.s[k]&0xc0)==0x80) k--; memmove(ED.s+k,ED.s+ED.cur,ED.n-ED.cur+1); ED.n-=ED.cur-k; ED.cur=k; ED.t=msnow(); }
#define EZ 19
void ime_field(int x,int y,int w,int h){ char b[264]; memcpy(b,ED.s,ED.cur); b[ED.cur]=0; int w0=tw(b,EZ),wp=IM.np?tw(IM.py,EZ):0,w1=tw(ED.s+ED.cur,EZ),vis=w-24,cx=w0+wp; if(cx-ED.off>vis-2) ED.off=cx-vis+2; if(cx<ED.off) ED.off=cx; if(cx+w1<vis) ED.off=0; else ED.off=CLAMP(ED.off,0,cx+w1-vis+4);
    r_rrect(x,y,w,h,14,ALLC,th->field); r_clip(x+10,y,w-20,h,0); int X=x+12-ED.off,Y=y+30; if(!ED.n&&!IM.np) r_text(X,Y,EZ-1,th->faint,ED.hint,vis); r_text(X,Y,EZ,th->text,b,4000); if(wp){ r_text(X+w0,Y,EZ,th->accent,IM.py,4000); r_rect(X+w0,Y+6,wp,1,th->accent); } r_text(X+cx,Y,EZ,th->text,ED.s+ED.cur,4000);
    int d=(int)(ui_now-ED.t)%1060; if(d<530) r_rect(X+cx,y+11,2,24,th->accent); ui_after(d<530?531-d:1061-d); r_pop(); }
void ime_tap(int x){ flush(1); int X=20+12-ED.off; const char*s=ED.s; while(*s){ const char*q=s; utf(&q); char b[8]; memcpy(b,s,q-s); b[q-s]=0; int a=tw(b,EZ); if(x<X+a/2) break; X+=a; s=q; } ED.cur=s-ED.s; ED.t=msnow(); }
/* ---- keys ---- */
enum{ K_SHIFT=100,K_BS,K_PAGE,K_LANG,K_COMMA,K_SPACE,K_DOT,K_OK,K_MORE,K_UP,K_DOWN,K_STRIP,K_CAND=200 };
static const char*const kl[3]={"qwertyuiop","asdfghjkl","zxcvbnm"};
static const char*const ks_[2][2][3]={{{"1234567890","-/:;()$&@\"",".,?!'_~"},{"[]{}#%^*+=","_\\|~<>€£¥•",".,?!'`+"}},{{"1234567890","-/：；（）¥&@“","。，、？！”…"},{"【】{}#%^*+=","_—|～《》$·‘’","。，、？！…."}}};
static const char*kch(const char*s,int i,char*o){ while(i-->0&&*s) utf(&s); if(!*s) return 0; const char*q=s; utf(&q); memcpy(o,s,q-s); o[q-s]=0; return o; }
static int kn(const char*s){ int n=0; while(*s){ utf(&s); n++; } return n; }
static const char*krow(int r){ return KB.page?ks_[KB.cn][KB.page-1][r]:kl[r]; }
static void cstr(int i,char*o){ w8(IM.c[i].w,IM.c[i].n,o); } static int cw(int i){ char b[64]; cstr(i,b); return MAX(tw(b,20)+24,44); }
static void renew(void){ look(); KB.off=0; KB.top=0; KB.nt=0; if(!IM.np) KB.exp=0; ui_dirty(); }
static void flush(int raw){ if(!IM.np) return; char b[PYN+4]; int n=0; if(raw) for(int i=0;i<IM.np;i++) if(IM.py[i]!='\'') b[n++]=IM.py[i]; b[n]=0; IM.np=0; IM.py[0]=0; IM.rk[0]=IM.rw[0]=0; if(n) ins(b); renew(); }
static void pick(int i){ if(i<0||i>=IM.nc) return; struct cand c=IM.c[i]; char b[64]; w8(c.w,c.n,b); if(!ins(b)) return; int k=0,l=c.len,m=0; char o[PYN+4]; while(k<IM.np&&(l||IM.py[k]=='\'')){ if(IM.py[k]!='\''){ o[m++]=IM.py[k]; l--; } k++; } o[m]=0; if(strlen(IM.rk)+m<PYN&&strlen(IM.rw)+strlen(b)<60){ strcat(IM.rk,o); strcat(IM.rw,b); } memmove(IM.py,IM.py+k,IM.np-k+1); IM.np-=k; KB.exp=0; if(!IM.np){ if(gset(5)!=1) learn(); IM.rk[0]=IM.rw[0]=0; } renew(); }
static void back(void){ if(IM.np){ IM.py[--IM.np]=0; while(IM.np&&IM.py[IM.np-1]=='\'') IM.py[--IM.np]=0; if(!IM.np) IM.rk[0]=IM.rw[0]=0; renew(); } else del(); }
static void plain(const char*b){ if(IM.np){ if(IM.nc) pick(0); flush(1); } ins(b); }
static int fill(int from,int draw);
static void press(int k){ char b[8]; if(k>=K_CAND){ pick(k-K_CAND); return; }
    if(k<48){ if(!kch(krow(k>>4),k&15,b)) return; if(!KB.page){ if(KB.cn&&!KB.sh){ if(IM.np<PYN-1){ if(!IM.np&&(b[0]=='i'||b[0]=='u'||b[0]=='v')){ ins(b); return; } IM.py[IM.np++]=b[0]; IM.py[IM.np]=0; renew(); } return; } if(KB.sh) b[0]-=32; } if(IM.np&&KB.page&&!strcmp(b,"'")){ if(IM.py[IM.np-1]!='\''&&IM.np<PYN-1){ IM.py[IM.np++]='\''; IM.py[IM.np]=0; renew(); } return; } plain(b); if(KB.sh==1) KB.sh=0; return; }
    switch(k){ case K_SHIFT: if(KB.page) KB.page=3-KB.page; else { u32 n=msnow(); KB.sh=KB.sh==2?0:KB.sh==1?n-KB.t0<450?2:0:1; KB.t0=n; } break; case K_PAGE: KB.page=!KB.page; break; case K_LANG: flush(1); KB.cn^=1; KB.sh=0; break; case K_COMMA: plain(KB.cn?"，":","); break; case K_DOT: plain(KB.cn?"。":"."); break; case K_SPACE: if(IM.np){ if(IM.nc) pick(0); else flush(1); } else ins(" "); break; case K_OK: if(IM.np) flush(1); else if(searching) ime_show(0); else dlg_ok(); break;
        case K_MORE: KB.exp^=1; KB.top=0; KB.nt=0; break; case K_UP: if(KB.nt) KB.top=KB.tops[--KB.nt]; break; case K_DOWN:{ int e=fill(KB.top,0); if(e<IM.nc&&KB.nt<64){ KB.tops[KB.nt++]=KB.top; KB.top=e; } } } }
static int event(void*u,struct ev*e){ if(e->id<0) return 1; if(e->t==EV_DOWN&&e->id==K_BS){ KB.bs=1; back(); KB.rep=ui_now+420; } else if(e->t==EV_TAP&&e->id!=K_BS&&e->id!=K_STRIP) press(e->id); else if(e->t==EV_PAN0) KB.off0=KB.off; else if(e->t==EV_PAN){ int w=0; for(int i=0;i<IM.nc&&i<40;i++) w+=cw(i); KB.off=CLAMP(KB.off0-e->dx,0,MAX(w-306,0)); } return 1; }
static void key(int k,int x,int y,int w,int kind){ if(hot(k)) r_rrect(x+2,y+1,w-4,KRH-6,9,ALLC,th->light?0x18000000:0x30ffffff); hit(k,x,y-2,w,KRH,0); }
static int koff(const char*b){ return (u8)b[0]<0x80?0:strstr("，。、；：！？）】》”’",b)?5:strstr("（【《“‘",b)?-5:0; }
/* the words spread over the keys, from number i on; gives the first that has no room */
static int fill(int i,int draw){ for(int r=0;r<4&&i<IM.nc;r++){ int x=4,y=KY0+r*KRH; while(i<IM.nc){ int w=MIN(cw(i),300); if(x+w>306&&x>4) break; if(draw){ char b[64]; cstr(i,b); ui_press(K_CAND+i,x+2,y+2,w-4,KRH-6,10); r_ctext(x,w,y+29,20,i?th->text:th->accent,b); hit(K_CAND+i,x,y,w,KRH,0); } x+=w; i++; if(x>=300) break; } } return i; }
void ime_show(int on){ if(on&&!on_){ pd_open(); int cn=KB.cn; memset(&KB,0,sizeof KB); KB.cn=cn<0?zh:cn; } on_=on; ks.to=on; ui_dirty(); }
int ime_height(void){ return on_||ks.v>.01f?KH:0; }
void ime_draw(float v){ int mv=spring(&ks,on_?17:22); if(!on_&&!mv){ if(PD.m||UD) pd_close(); IM.np=0; return; } if(!on_&&ks.v<.01f) return; int Y=(searching?NAV_Y:480)-(int)(KH*CLAMP(ks.v,0,1)+.5f); hit_owner(event,0); r_push(0,Y,(int)(255*v)); r_rrect(0,0,360,KH+30,22,ALLC,th->bg); hit(-1,0,0,360,KH,0);
    if(KB.bs){ if(!hot(K_BS)) KB.bs=0; else { if((int)(ui_now-KB.rep)>=0){ KB.rep=ui_now+65; back(); } ui_after(20); } }
    if(IM.nc){ if(KB.exp) r_text(14,28,17,th->dim,IM.py,290); else { hit(K_STRIP,0,0,316,KY0-2,H_HPAN|H_QUIET); r_clip(4,0,312,KY0,0); int X=4-KB.off; for(int i=0;i<IM.nc&&i<40&&X<316;i++){ int w=cw(i); if(X+w>0){ char b[64]; cstr(i,b); ui_press(K_CAND+i,X+2,4,w-4,34,10); r_ctext(X,w,29,20,i?th->text:th->accent,b); hit(K_CAND+i,X,0,w,KY0-2,H_HPAN); } X+=w; } r_pop(); } ui_press(K_MORE,320,4,34,34,10); r_icon(KB.exp?IC_UP:IC_DOWN,326,10,22,th->dim); hit(K_MORE,316,0,44,KY0-2,0); }
    int x,y; char b[8]; if(KB.exp){ int e=fill(KB.top,1); static const short k[4]={K_UP,K_DOWN,K_BS,K_OK}; for(int r=0;r<4;r++){ y=KY0+r*KRH; key(k[r],310,y,50,r==3?2:1); if(r<2) r_icon(r?IC_DOWN:IC_UP,324,y+10,22,(r?e<IM.nc:KB.top>0)?th->text:th->faint); else if(r==2) r_icon(IC_BACKSP,323,y+9,24,th->text); else r_ctext(310,50,y+27,15,WHITE,T("完成","Done")); } r_pop(); return; }
    int hx=-1,hy=0; char hb[8]; for(int r=0;r<3;r++){ const char*s=krow(r); int n=kn(s); y=KY0+r*KRH; for(int c=0;c<n;c++){ x=(360-36*n)/2+36*c; int id=r*16+c; key(id,x,y,36,0); kch(s,c,b); if(!KB.page&&KB.sh) b[0]-=32; r_ctext(x+koff(b),36,y+28,21,th->text,b); if(hot(id)){ hx=CLAMP(x-5,2,312); hy=MAX(y-46,0); strcpy(hb,b); } } }
    y=KY0+2*KRH; key(K_SHIFT,0,y,50,1); if(KB.page) r_ctext(0,50,y+27,15,th->text,KB.page==1?"#+=":"123"); else { r_icon(IC_SHIFT,13,y+8,24,KB.sh?th->accent:th->text); if(KB.sh==2) r_rect(17,y+34,16,2,th->accent); } key(K_BS,310,y,50,1); r_icon(IC_BACKSP,323,y+9,24,th->text);
    y+=KRH; key(K_PAGE,0,y,50,1); r_ctext(0,50,y+27,15,th->text,KB.page?"ABC":"123"); key(K_LANG,50,y,44,1); { int a=KB.cn?16:12,e=KB.cn?12:16; x=50+(44-tw("中",a)-tw("英",e)-5)/2; int X=r_text(x,y+27,a,KB.cn?th->text:th->dim,"中",30); X=r_text(X,y+27,12,th->dim,"/",20); r_text(X,y+27,e,KB.cn?th->dim:th->text,"英",30); }
    key(K_COMMA,94,y,36,0); r_ctext(94+(KB.cn?5:0),36,y+27,20,th->text,KB.cn?"，":","); key(K_SPACE,130,y,126,0); r_ctext(130,126,y+27,14,th->dim,KB.cn?T("拼音","Pinyin"):T("英文","English")); key(K_DOT,256,y,36,0); r_ctext(256+(KB.cn?5:0),36,y+27,20,th->text,KB.cn?"。":"."); key(K_OK,292,y,68,2); r_ctext(292,68,y+27,16,th->accent,searching?T("搜索","Search"):IM.np?T("确认","Enter"):T("完成","Done"));
    if(hx>=0){ r_rrect(hx-1,hy-1,48,46,13,ALLC,0x40000000); r_rrect(hx,hy,46,44,12,ALLC,th->light?0xffffffff:0xff525c68); r_ctext(hx+koff(hb)*4/3,46,hy+32,28,th->text,hb); } r_pop(); }
