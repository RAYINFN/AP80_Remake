/* Bluetooth: apbt does the work (a program of its own). Its state is read from /tmp/bt_state, it is told what to do through /tmp/bt_cmd. When a phone plays, the sound card is given
 * to it; when headphones are there, apd sends its music to it instead of the card. Included by sys.c. */
#define BTF_ON "/data/ap80_bt"
static void bt_ev(const char*f,int a,int b){ static volatile int sz; char s[120]; if(sz>16000) return; u32 t=msnow(); int n=snprintf(s,40,"%u.%03u ",t/1000,t%1000); n+=snprintf(s+n,70,f,a,b); s[n++]='\n'; int h=k_open("/tmp/bt_ev.txt",1|8|0x100,0644); if(h<0) return; S3(4004,h,s,n); k_close(h); sz+=n; }
struct bts BT; static int bt_on_=-1; static u32 bt_t; static int bo_on;
int bt_get(void){ if(bt_on_<0){ struct kst s; bt_on_=k_lstat(BTF_ON,&s)>=0; } return bt_on_; }
void bt_cmd(const char*c){ struct{ u16 f; char p[14]; }a={1,"/tmp/bt_cmd"}; int f=S3(4183,1,1|0x80080,0); if(f<0) return; long r=rsc(4180,f,(long)c,strlen(c),0,(long)&a,14); (void)r; k_close(f); }
static void btctl(const char*w){ const char*const v[]={"/usr/bin/btctl",w,0}; run_go(v); }
static void bt_phone(int on){ if(cn.bt==on) return; if(on){ song_pause(); radio_leave(); s_awake(); } cn.bt=on; snd_source(); ui_dirty(); }
void bt_set(int on){ on=!!on; if(bt_get()==on) return; bt_on_=on; bt_t=msnow()|1; if(on){ int f=k_open(BTF_ON,1|0x100,0644); if(f>=0) k_close(f); btctl("start"); } else { k_unlink(BTF_ON); bt_phone(0); btctl("stop"); } bt_ev("switch %d",on,0); ui_dirty(); }
int bt_starting(void){ return bt_get()&&!BT.up&&bt_t&&(int)(msnow()-bt_t)<25000; }
int bt_out(void){ return bo_on; }
/* ---- what apbt tells ---- */
static int bt_i(const char**p){ int v=atoi(*p); const char*q=*p; while(*q&&*q!=' '&&*q!='\n') q++; while(*q==' ') q++; *p=q; return v; } static const char*bt_w(const char*p,char*o,int z){ int n=0; while(*p&&*p!=' '&&*p!='\n'){ if(n<z-1) o[n++]=*p=='_'?' ':*p; p++; } o[n]=0; while(*p==' ') p++; return p; }
static void bt_read(void){ static char b[8300]; static u64 ino; static u32 mt,mn; struct kst s; if(k_stat("/tmp/bt_state",&s)<0){ if(BT.up){ memset(&BT,0,sizeof BT); ino=0; ui_dirty(); } return; } if(s.ino==ino&&s.mt==mt&&s.mtn==mn) return; int f=k_open("/tmp/bt_state",0,0),n=f<0?-1:k_read(f,b,sizeof b-1); if(f>=0) k_close(f); if(n<=0) return; ino=s.ino; mt=s.mt; mn=s.mtn; b[n]=0; static struct bts t; memset(&t,0,sizeof t); const char*p=b; t.up=1; t.st=bt_i(&p); t.role=bt_i(&p); p=bt_w(p,t.codec,16); t.rate=bt_i(&p); t.scan=bt_i(&p);
    if(!(p=strchr(b,'\n'))) return; p=bt_w(p+1,t.ba,18); while((p=strchr(p,'\n'))&&p[1]&&t.n<BT_ND){ p++; struct btd*d=t.d+t.n; p=bt_w(p,d->ba,18); d->fl=bt_i(&p); d->busy=bt_i(&p); d->cls=strtoul(p,0,16); while(*p&&*p!=' '&&*p!='\n') p++; if(*p==' ') p++; int k=0; while(*p&&*p!='\n'){ if(k<79) d->name[k++]=*p; p++; } while(k&&((u8)d->name[k]&0xc0)==0x80) k--; if((d->fl&2)) snprintf(t.name,80,"%s",d->name); t.n++; } memcpy(&BT,&t,sizeof BT); ui_dirty(); }
static void bt_off(int drop){ if(drop&&BT.role==1){ char c[40]; snprintf(c,40,"disconnect %s",BT.ba); bt_cmd(c); } bt_phone(0); }
static void bt_pass(u32 n){ static u32 t; if((int)(n-t)<(bt_get()?200:1000)) return; t=n; bt_read(); int on=bt_get(),ph=on&&BT.up&&BT.role==1&&BT.st>=1,hp_=on&&BT.up&&BT.role==2&&BT.st>=2;
    { static u32 t0; static int k; if(!on||BT.up){ t0=n; if(BT.up) k=0; } else if((int)(n-t0)>60000&&k<3){ t0=n; k++; bt_ev("service not there, start %d",k,0); btctl("start"); } }      /* the module did not answer, or the service has ended */
    int entering=ph&&!cn.bt;
    if(ph!=(cn.bt!=0)){ bt_ev("phone %d",ph,0); if(ph&&cn.usb==C_DAC) bt_off(1); else bt_phone(ph); }
    if(hp_!=bo_on){ bo_on=hp_; bt_ev("headphones %d, codec rate %d",hp_,BT.rate); if(!hp_&&!cn.bt) song_pause(); apd(hp_?"out bt":"out card"); ui_dirty(); }      /* headphones gone: the music stops, it must not come out of the socket all at once */
    /* Re-send on phone handoff even if a quick service restart was missed. */
    static int up;
    if(BT.up&&(!up||entering)){ snd_volume(); snd_filter(); }
    up=BT.up;
}
static void bt_line(char*b){ char k[24]; *b=0; if(!*BT.codec||BT.codec[0]=='-') return; b+=sprintf(b,"%s",BT.codec); if(BT.rate>=8000){ khz(k,BT.rate); sprintf(b," · %s",k); } }
