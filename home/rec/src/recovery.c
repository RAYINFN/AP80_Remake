/* AP80 recovery: menu, update, factory settings. Runs as /init of the recovery kernel (and forks, the parent looks after the child). */
#include "sys.h"
#include "assets.h"
#include "../../ui/boot-logo.h"
#include "store.c"
#include "update.c"
#include <poll.h>
#include <sys/wait.h>
#define W 360
#define H 480
#define C_BG 0x000000
#define C_CARD 0x111111
#define C_GOLD 0xebd399
#define C_RED 0xff795e
#define C_LINE 0x555555
#define C_TXT 0xffffff
#define C_DIM 0xaaaaaa
/* ---- picture: portrait canvas, the panel takes rows of 480 from the right edge on ---- */
static u32 cv[H][W],old[H][W]; static u8*fbm; static u32 fbhalf=480*360*4; static int fbf=-1; static u8 fbvar[160];
static void st_init(void);
static void fb_init(void){ if(node("/sys/class/graphics/fb0/dev","/dev/fb0",CHR)&&!getenv("REC_FB")) say("no fb0"); const char*p=getenv("REC_FB"); fbf=xopen(p?p:"/dev/fb0",RW,0); if(fbf<0){ say("fb0: %d",errno); return; } u8 fix[80]; memset(fix,0,80); if(!ioctl(fbf,0x4600,fbvar)) say("screen %ux%u %u bit",*(u32*)fbvar,*(u32*)(fbvar+4),*(u32*)(fbvar+24)); if(!ioctl(fbf,0x4602,fix)) { u32 L=*(u32*)(fix+20); say("line %u memory %u",*(u32*)(fix+44),L); if(L>=480*360*8&&L<480*360*12) fbhalf=L/2&~3u; }      /* the kernel rounds the memory of both pictures up to pages and cuts it in two: the second starts 1 KB later than 480 x 360 x 4 */
    st_init(); fbm=mmap(0,fbhalf*2,PROT_READ|PROT_WRITE,MAP_SHARED,fbf,0); if(fbm==MAP_FAILED){ fbm=0; say("mmap: %d",errno); } }
/* two pictures in turn: one is sent to the panel while the next is drawn. The kernel's queue takes the lower number first, so there is never more than one waiting. */
static volatile u32*bst; static struct{ int x0,y0,x1,y1; } dmg[2];
static void st_init(void){ xunlink("/dev/mem"); xmknod("/dev/mem",CHR|0600,1<<8|1); int m=xopen("/dev/mem",RD,0); if(m<0) return; char*q=mmap(0,4096,PROT_READ,MAP_SHARED,m,0x669000); if(q!=MAP_FAILED) bst=(volatile u32*)(q+0x4c4); close(m); }
static void wait_queue(void){ for(int i=0;bst&&i<80;i++){ u32 a=bst[0],b=bst[1]; if(a>3||b>3){ bst=0; return; } if(a!=2&&b!=2) return; usleep(400); } }
static void show(int x,int y,int w,int h){ if(x<0){ w+=x; x=0; } if(y<0){ h+=y; y=0; } if(x+w>W) w=W-x; if(y+h>H) h=H-y; if(w<=0||h<=0||!fbm) return;
    for(int i=0;i<2;i++){ if(dmg[i].x1<=dmg[i].x0){ dmg[i].x0=x; dmg[i].y0=y; dmg[i].x1=x+w; dmg[i].y1=y+h; continue; } if(x<dmg[i].x0) dmg[i].x0=x; if(y<dmg[i].y0) dmg[i].y0=y; if(x+w>dmg[i].x1) dmg[i].x1=x+w; if(y+h>dmg[i].y1) dmg[i].y1=y+h; }
    int g=0,two=ioctl(fbf,0x80044660u,&g)>=0&&g>=0&&g<2; if(!two) g=0; u8*o=fbm+(long)g*fbhalf; int Y0=dmg[g].y0,n=dmg[g].y1-Y0; static u32 row[8][H];
    for(int X=dmg[g].x0;X<dmg[g].x1;X+=8){ int c=dmg[g].x1-X<8?dmg[g].x1-X:8; for(int Y=0;Y<n;Y++){ const u32*s=&cv[Y0+Y][X]; for(int k=0;k<c;k++) row[k][Y]=s[k]|0xff000000u; } for(int k=0;k<c;k++) memcpy(o+((long)(W-1-X-k)*480+Y0)*4,row[k],n*4); }
    dmg[g].x0=dmg[g].x1=0; if(two){ wait_queue(); ioctl(fbf,0x80044661u,0); } else { dmg[1]=dmg[0]; if(ioctl(fbf,0x4606,fbvar)<0){} } }
static u32 mix(u32 a,u32 b,int k){ return ((((a&0xff00ff)*(256-k)+(b&0xff00ff)*k)>>8)&0xff00ff)|((((a&0xff00)*(256-k)+(b&0xff00)*k)>>8)&0xff00); }
static void box(int x,int y,int w,int h,u32 c){ for(int j=y;j<y+h;j++) if(j>=0&&j<H) for(int i=x;i<x+w;i++) if(i>=0&&i<W) cv[j][i]=c; }
static void img(const struct img*m,int x,int y,u32 c,int a){ for(int j=0;j<m->h;j++) if(y+j>=0&&y+j<H) for(int i=0;i<m->w;i++){ int k=m->a[j*m->w+i]; if(k&&x+i>=0&&x+i<W) cv[y+j][x+i]=mix(cv[y+j][x+i],c,(k+(k>>7))*a>>8); } }
static void mid(const struct img*m,int cx,int cy,u32 c){ img(m,cx-m->w/2,cy-m->h/2,c,256); }
/* ---- pages ---- */
enum{ P_MENU,P_ASK,P_CARD,P_WORK,P_MSG }; enum{ A_OFF,A_BOOT,A_UP,A_RESET,A_LOGO,A_STOCK };
static int logo_action(int action){ return action==A_LOGO || action==A_STOCK; }
static int page=-1,sel,ask,msg,btn,press=-1,job;
enum { LEFT=12, TEXT_X=28, ROW_W=W-2*LEFT, RH=72, MENU_Y=68, ASK_Y=H-2*RH };
#define C_SEL 0x363636
#define C_PRESS 0x505050
static const struct img *const labels[]={ &m_off,&m_boot,&m_up,&m_reset };
/* below: the version of the system; red when something of the system is damaged */
#define VERY 453
static void d_ver(void){ char v[24]; memcpy(v,ck_ver,24); v[23]=0; int bad=ck_bad; if(!*v&&!bad) return; const struct img*a=bad?&v_bad:&v_sys; u32 c=bad?0xff5f5c:C_DIM; int w=a->w; if(*v) w+=8; const char*q; for(char*s=v;*s;s++) if((q=strchr(gl_set,*s))) w+=gl[q-gl_set]->w; int x=(W-w)/2,y=VERY-a->h/2; img(a,x,y,c,256); x+=a->w+8; for(char*s=v;*s;s++) if((q=strchr(gl_set,*s))){ const struct img*g=gl[q-gl_set]; img(g,x,y,c,256); x+=g->w; } }
static void heading(const struct img *label){
    box(0,0,W,H,C_BG);
    img(label,TEXT_X,38-label->h/2,C_TXT,256);
    box(LEFT,MENU_Y,ROW_W,1,C_LINE);
}
static void option(int y,int i,int selected,const struct img *label){
    box(LEFT,y+1,ROW_W,RH-1,press==i?C_PRESS:selected==i?C_SEL:C_BG);
    img(label,TEXT_X,y+(RH-label->h)/2,C_TXT,256);
    if(y+RH<H) box(LEFT,y+RH,ROW_W,1,C_LINE);
}
static void d_menu(void){
    heading(&title);
    for(int i=0;i<4;i++) option(MENU_Y+i*RH,i,sel,labels[i]);
    d_ver();
}
enum { MSG_Y=312 };
static void d_btn(void){
    if(page==P_ASK){
        option(ASK_Y,0,btn,&b_no);
        const struct img *action=ask==A_RESET?&b_wipe:ask==A_LOGO?&b_logo:ask==A_STOCK?&b_stock:&b_yes;
        option(ASK_Y+RH,1,btn,action);
    }else{
        box(40,MSG_Y,280,1,C_LINE);
        for(int i=0;i<2;i++){
            box(40+140*i,MSG_Y+1,140,51,press==i?C_PRESS:btn==i?C_SEL:C_CARD);
            mid(i?&b_retry:&b_back,i?250:110,MSG_Y+26,C_TXT);
        }
        box(W/2,MSG_Y+10,1,32,C_LINE);
    }
}
static void d_ask(void){
    if(logo_action(ask)){
        heading(ask==A_LOGO?&q_logo:&q_stock);
        int y=100;
        if(ask==A_STOCK){
            img(&q_stock1,TEXT_X,y,C_TXT,256);
            y+=34;
        }
        img(&q_logo2,TEXT_X,y,C_TXT,256);
        img(&q_logo3,TEXT_X,y+58,C_RED,256);
        box(LEFT,ASK_Y,ROW_W,1,C_LINE);
        d_btn();
        return;
    }
    int reset=ask==A_RESET;
    heading(reset?&q_rs:&q_up);
    img(reset?&q_rs1:&q_up1,TEXT_X,100,C_TXT,256);
    img(reset?&q_rs2:&q_up2,TEXT_X,134,C_TXT,256);
    img(reset?&q_rs3:&q_up3,TEXT_X,192,reset?C_RED:C_DIM,256);
    box(LEFT,ASK_Y,ROW_W,1,C_LINE);
    d_btn();
}
static void d_msg(void){
    static const struct img*const T[]={0,&e_file,&e_bad,&e_card,&e_flash,&e_reset};
    box(0,0,W,H,C_BG);
    box(24,96,312,288,C_CARD);
    mid(&i_warn,W/2,170,C_GOLD);
    mid(logo_action(job) && msg==E_FLASH ? &e_logo : T[msg],W/2,250,C_TXT);
    d_btn();
}

enum { BARW=216, BARH=8, BARY=334, BARX=(W-BARW)/2 };
static int filled,sd_prompt;
static void d_bar(void){
    box(BARX,BARY,BARW,BARH,0x303030);
    if(filled) box(BARX,BARY,filled,BARH,C_GOLD);
}
static u32 pt;
static void draw(void){
    switch(page){
    case P_MENU: d_menu(); break;
    case P_ASK: d_ask(); break;
    case P_MSG: d_msg(); break;
    case P_CARD:
        /* Keep the boot image still during enumeration. A missing card
         * gets a static hint without replacing the logo or stopping polling. */
        boot_logo(&cv[0][0],0);
        if(sd_prompt) mid(&e_card,W/2,BARY,C_TXT);
        break;
    case P_WORK:
        boot_logo(&cv[0][0],0);
        d_bar();
        break;
    }
}
static u32 fa_t; static int fading;
static void go(int p){
    int instant=p==P_CARD || (page==P_CARD && p==P_WORK);
    if(!instant) memcpy(old,cv,sizeof cv);
    page=p;
    press=-1;
    if(p==P_ASK) btn=0;
    if(p==P_MSG) btn=!logo_action(job);
    if(p==P_CARD || p==P_WORK) filled=sd_prompt=0;
    pt=ms();
    draw();
    fading=!instant;
    if(instant) show(0,0,W,H);
    else fa_t=ms();
}
/* ---- the work goes on beside the picture ---- */
/* Only a confirmed, single-use maintenance request can reach this worker.
 * Never send the logo through the generic whole-partition writer. */
static int do_logo(void){
    u32 size=0;
    if(!sd_on || !exists(SD "/mtd1.bin")) return E_FLASH;
    if(mtd_find("logo",&size)!=1 || size!=0x280000 ||
       node("/sys/class/mtd/mtd1/dev","/dev/mtd1",CHR)) return E_FLASH;
    pid_t child=fork();
    if(child<0) return E_FLASH;
    if(!child){
        if(logf_>=0) dup2(logf_,2);
        execl("/bin/logo-writer","logo-writer",job==A_LOGO?"install":"restore",
              SD "/mtd1.bin",(char *)0);
        _exit(127);
    }
    int status=0;
    pid_t r;
    do r=waitpid(child,&status,0); while(r<0 && errno==EINTR);
    if(r!=child || !WIFEXITED(status) || WEXITSTATUS(status)){
        say("logo operation failed, status %d",status);
        return E_FLASH;
    }
    say("logo verified");
    return OK;
}
static volatile int jr,jdone; static void*jmain(void*x){ (void)x; int r=logo_action(job)?do_logo():job==A_UP?do_update():do_reset(); __sync_synchronize(); jr=r; __sync_synchronize(); jdone=1; return 0; }
static void start(int j){ ck_end(); job=j; jdone=0; w_done=0; w_all=1; pthread_t t; go(P_WORK); if(pthread_create(&t,0,jmain,0)) jmain(0); else pthread_detach(t); }
static void leave(int off){ ck_end(); sync(); data_off(); sd_off(); sync(); if(getenv("REC_TEST")){ say(off?"power off":"restart"); exit(off?41:40); } syscall(NRC(88),0xfee1dead,672274793,off?0x4321fedc:0x01234567,0); nap(3000); syscall(NRC(88),0xfee1dead,672274793,0x01234567,0); for(;;) nap(1000); }
static void savelog(void){ if(!sd_on) return; int f=xopen(SD "/recovery_log.txt",WR|CREAT|TRUNC,0644); if(f>=0){ wrall(f,logb,logn); close(f); sync(); } }
static void unmark(void){ if(!touched&&data_mount()){ xunlink(MARK); data_off(); } }
static void act(int a){ switch(a){ case A_OFF: case A_BOOT: leave(a==A_OFF); break; case A_UP: case A_RESET: ask=a; go(P_ASK); } }
static void yes(int a){ if(a==A_RESET) start(a); else { job=a; go(P_CARD); } }
static void choose(int b){ if(page==P_ASK){ if(b) yes(ask); else go(P_MENU); } else if(page==P_MSG){ if(b){
        if(logo_action(job)){ ask=job; go(P_ASK); }
        else yes(job);
    }else { unmark(); go(P_MENU); ck_start(); } } }
static void redraw_options(void){
    if(page==P_MENU){
        for(int i=0;i<4;i++) option(MENU_Y+i*RH,i,sel,labels[i]);
        show(LEFT,MENU_Y,ROW_W,4*RH+1);
    }else{
        d_btn();
        if(page==P_ASK) show(LEFT,ASK_Y,ROW_W,H-ASK_Y);
        else show(40,MSG_Y,280,52);
    }
}
static void step(int d){
    if(page==P_MENU) sel=(sel+d+4)&3;
    else if(page==P_ASK||page==P_MSG) btn^=1;
    else return;
    redraw_options();
}
static void key(int c){ if(fading&&ms()-fa_t<60) return; if(page==P_WORK) return; if(page==P_CARD){ if(c==116||c==164||c==28){ unmark(); go(P_MENU); } return; }
    switch(c){ case 165: case 115: case 103: case 106: step(-1); break; case 163: case 114: case 108: case 105: step(1); break;          /* 106 is the wheel turned up, like louder */ case 116: case 164: case 28: if(page==P_MENU) act(sel); else choose(btn); break; } }
static int hit(int x,int y){
    if(x<LEFT||x>=W-LEFT) return -1;
    if(page==P_MENU && y>=MENU_Y && y<MENU_Y+4*RH) return (y-MENU_Y)/RH;
    if(page==P_ASK && y>=ASK_Y && y<H) return (y-ASK_Y)/RH;
    if(page==P_MSG && x>=40 && x<320 && y>=MSG_Y && y<MSG_Y+52) return x<W/2?0:1;
    return -1;
}
static void repress(int p){
    /* A cancelled drag must not leave a destructive action selected. */
    press=p;
    redraw_options();
}
/* ---- keys and touch ---- */
static int in[8],nin; static struct{ int f,x,y,down,was,swap; } ts={-1};
static void in_open(void){ char*l=names("/sys/class/input"); xmkdir("/dev/input",0755); EACH(n,l) if(!strncmp(n,"event",5)&&nin<8){ char s[80],d[60],nm[80]="?"; snprintf(s,80,"/sys/class/input/%s/dev",n); snprintf(d,60,"/dev/input/%s",n); if(node(s,d,CHR)) continue; int f=xopen(d,RD|NONB,0); if(f<0) continue; struct input_absinfo a,b; u8 bits[8]; memset(bits,0,8); ioctl(f,EVIOCGNAME(79),nm); int abs=ioctl(f,EVIOCGBIT(EV_ABS,8),bits)>=0&&((bits[0]&3)==3||(bits[6]&0x60)==0x60); in[nin++]=f; if(abs&&ts.f<0){ int c=(bits[6]&0x60)==0x60?0x35:0; ts.f=f; if(!ioctl(f,EVIOCGABS(c),&a)&&!ioctl(f,EVIOCGABS(c+1),&b)){ ts.swap=a.maximum>b.maximum&&b.maximum>0; say("touch %s %d x %d",nm,a.maximum,b.maximum); } } else say("keys %s",nm); } free(l); const char*t=getenv("REC_IN"); if(t){ int f=xopen(t,RW|NONB,0); if(f>=0){ in[nin++]=f; ts.f=f; } } }
static void touch(void){ int x=ts.swap?ts.y:ts.x,y=ts.swap?ts.x:ts.y; if(fading&&ms()-fa_t<60) return; if(ts.down&&!ts.was){ int p=hit(x,y); if(page==P_CARD||page==P_WORK) p=-1; if(p>=0) repress(p); } else if(ts.down&&press>=0){ if(hit(x,y)!=press) repress(-1); } else if(!ts.down&&ts.was&&press>=0){ int p=press; repress(-1); if(page==P_MENU){ sel=p; act(p); } else choose(p); } ts.was=ts.down; }
/* The wheel's contacts chatter: one click arrives as a handful of turns, some of them backwards. The first of a group counts, the rest of it (less than 70 ms
 * apart) does not; when the wheel is turned on and on, there is a step every 220 ms. A turn the other way needs a pause before it. 1 = leave it out */
static int wheel(int c,const struct input_event*e){ static unsigned last,took; static int dir; if(c!=105&&c!=106) return 0; const unsigned*q=(const unsigned*)e; unsigned t=q[0]||q[1]?q[0]*1000u+q[1]/1000:(unsigned)ms(); unsigned gap=t-last,since=t-took; last=t; if(dir){ if(gap<70&&since<220) return 1; if(c!=dir&&(gap<180&&since<450)) return 1; if(since<110) return 1; } dir=c; took=t; return 0; }
static void input(void){ struct input_event e[32]; for(int i=0;i<nin;i++){ int n; while((n=read(in[i],e,sizeof e))>=16){ static int mt,pos; for(int k=0;k<n/16;k++){ int t=e[k].type,c=e[k].code,v=e[k].value; if(t==EV_KEY){ if(c==BTN_TOUCH){ ts.down=v!=0; if(!v) pos=0; } else if(v==1&&!wheel(c,e+k)) key(c); } else if(in[i]==ts.f&&t==EV_ABS){ if(c==0||c==0x35){ ts.x=v; pos=1; } if(c==1||c==0x36){ ts.y=v; pos=1; } if(c==0x39){ if(v<0) ts.down=0,pos=0; else pos=1; } } else if(in[i]==ts.f&&t==EV_SYN){ if(c==SYN_MT_REPORT){ mt=1; } else if(c==SYN_REPORT){ if(pos) ts.down=1; else if(mt) ts.down=0; mt=pos=0; touch(); } } } } } }
static int ui(void){
    logf_=xopen("/dev/console",WR,0);
    fb_init();
    in_open();
    char m[32]="";
    sel=0;
    job=A_UP;
    if(data_mount()){
        slurp(MARK,m,sizeof m);
        if(!strcmp(m,"logo-install") || !strcmp(m,"logo-restore")){
            if(!xunlink(MARK)){
                sync();
                job=!strcmp(m,"logo-install")?A_LOGO:A_STOCK;
            }
        }
        data_off();
    }else say("internal storage not readable");
    say("start: %s",m[0]?m:"menu");
    if(logo_action(job)){ ask=job; go(P_ASK); }
    else if(!strncmp(m,"update",6)) go(P_CARD);
    else { go(P_MENU); ck_start(); }
    u32 lc=0;
    for(;;){
        struct pollfd pf[8];
        for(int i=0;i<nin;i++) pf[i]=(struct pollfd){in[i],POLLIN,0};
        poll(pf,nin,fading?16:page==P_WORK?50:page==P_CARD?100:200);
        input();
        u32 t=ms();
        if(fading){ int e=(int)(ms()-fa_t); if(e>=100){ fading=0; draw(); show(0,0,W,H); } else { static u32 keep[H][W]; int k=100-e; k=256-(int)((i64)k*k*k*256/(100*100*100)); memcpy(keep,cv,sizeof cv); for(int j=0;j<H;j++) for(int i=0;i<W;i++) if(old[j][i]!=keep[j][i]) cv[j][i]=mix(old[j][i],keep[j][i],k); show(0,0,W,H); memcpy(cv,keep,sizeof cv); } continue; }
        if(page==P_MENU){ static u32 vs; u32 k=1; for(char*s=ck_ver;*s;s++) k=k*31+(u8)*s; k=k*2+ck_bad; if(k!=vs){ vs=k; d_menu(); show(0,VERY-14,W,30); } }
        if(page==P_CARD && t-lc>300){
            lc=t;
            int r=sd_poll();
            if(r>0){ start(job); continue; }
            if(r<0 && t-pt>4000){ msg=E_CARD; go(P_MSG); continue; }
            if(!r && !sd_prompt && t-pt>4000){
                sd_prompt=1;
                draw();
                show(0,0,W,H);
            }
        }
        if(page==P_WORK){
            int done=jdone;
            if(done) __sync_synchronize();
            u32 total=w_all, count=w_done;
            int width=total?(int)((u64)count*BARW/total):0;
            /* Only signal completion after the updater has returned success. */
            if(width>=BARW) width=BARW-1;
            if(done&&!jr) width=BARW;
            if(width>filled){
                filled=width;
                d_bar();
                show(BARX,BARY,BARW,BARH);
            }
            if(done){
                if(jr){
                    msg=jr; savelog(); data_off(); say("error %d",jr);
                    if(jr==E_CARD) sd_off();
                    go(P_MSG);
                }else{
                    nap(250); leave(0);
                }
            }
        }
    }
    return 0;
}
int main(int c,char**v){ (void)c; (void)v; if(getpid()!=1&&!getenv("REC_TEST")) return 1; xmkdir("/proc",0755); xmkdir("/sys",0755); xmkdir("/dev",0755); xmkdir(SD,0755); xmkdir(DATA,0755); xmkdir(ROOTFS,0700); if(getenv("REC_TEST")) return ui(); mount("proc","/proc","proc",0,0); mount("sysfs","/sys","sysfs",0,0); int f=xopen("/proc/sys/kernel/printk",WR,0); if(f>=0){ if(write(f,"4",1)<0){} close(f); }
    for(int n=0;;n++){ int p=fork(); if(!p){ setsid(); _exit(ui()); } int s; for(;;){ int r=(int)waitpid(-1,&s,0); if(r==p||(r<0&&errno!=EINTR)) break; } if(n>=4) syscall(NRC(88),0xfee1dead,672274793,0x01234567,0); nap(700); } }
